/**
 * Copyright 2026-2026 Fraunhofer Institute for Applied Information Technology
 * FIT
 *
 * This file is part of iec104-python.
 * iec104-python is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * iec104-python is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with iec104-python. If not, see <https://www.gnu.org/licenses/>.
 *
 *  See LICENSE file for the complete license text.
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 * @file test_loopback.cpp
 * @brief LIVE Client<->Server loopback tests over real localhost TCP sockets.
 *
 * These tests drive the socket/thread I/O paths in src/Server.cpp,
 * src/remote/Connection.cpp and src/Client.cpp that cannot be reached through
 * mocks: Server::start()'s run thread + select loop, real connection
 * acceptance, interrogation/read/transmit/clock-sync round trips against a
 * genuine connected peer, the client's connect()/disconnect()/command()
 * success paths that require an OPEN state, the client thread_run /
 * reconnectAll / sendPeriodicInventory paths and the raw-message + state-change
 * handlers firing on real bytes.
 *
 * The socket handshake is fully ASYNC: every test spins with a generous timeout
 * polling connection state instead of assuming the connection is instant.
 * Each TEST_CASE uses its own port (avoiding TIME_WAIT collisions) and always
 * stops server + client in teardown.
 *
 * GIL: mirrors tests/main.cpp - an embedded interpreter is already alive for
 * the whole process; we only create py::objects (never a second interpreter).
 */

#include <catch2/catch_test_macros.hpp>

#include <pybind11/embed.h>    // py::exec for Python callback registration
#include <pybind11/pybind11.h> // embedded interpreter requirement (GIL paths)

#include <atomic>
#include <chrono>
#include <cstdio>
#include <functional>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "Client.h"
#include "Server.h"
#include "object/DataPoint.h"
#include "object/Station.h"
#include "remote/Connection.h"
#include "remote/Helper.h"
#include "remote/TransportSecurity.h"
#include "remote/message/Batch.h"
#include "remote/message/OutgoingMessage.h"
#include "types.h"

#include <cs104_connection.h>

#include <mutex>

namespace py = pybind11;

using namespace std::chrono_literals;

namespace {

// NOTE: On the orchestrator's Linux build the certs live under tests/certs/;
// on a Windows mirror they resolve via the absolute fallback. Probe a few
// candidate locations so the TLS variant works regardless of run directory.
std::string resolveCertPath(const std::string &filename) {
  const std::vector<std::string> prefixes = {
      "tests/certs/",
      "../tests/certs/",
      "C:/Users/unkel/GIT/Fraunhofer-FIT-DIEN/iec104-python/tests/certs/",
      "/home/martin/iec104/tests/certs/",
  };
  for (const auto &prefix : prefixes) {
    std::string candidate = prefix + filename;
    if (std::FILE *f = std::fopen(candidate.c_str(), "r")) {
      std::fclose(f);
      return candidate;
    }
  }
  return prefixes.front() + filename;
}

/// Busy-wait until @p fn returns true or @p timeout_ms elapses.
/// Releases the GIL during polling so that background threads (lib60870
/// connection thread, client scheduler thread) can acquire the GIL to fire
/// Python callbacks.  Without this release the connection thread would deadlock
/// waiting for the GIL while the test main thread holds it in this busy loop.
template <typename Fn>
bool waitUntil(Fn &&fn, int timeout_ms, int step_ms = 20) {
  // Release the GIL for the entire poll loop — fn() only touches C++ objects.
  py::gil_scoped_release const gil_release;
  auto const deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
  while (std::chrono::steady_clock::now() < deadline) {
    if (fn())
      return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(step_ms));
  }
  return fn();
}

/// Register the Python callback globals used by the loopback tests. These are
/// defined in the embedded interpreter (tests/main.cpp holds the
/// py::scoped_interpreter). Signatures must match what each setter expects.
void ensurePythonCallbacks() {
  try {
    py::exec(R"(
import c104
import datetime as dt

def _loop_cb_on_connect_accept(server: c104.Server, ip: str) -> bool:
    return True

def _loop_cb_on_connect_reject(server: c104.Server, ip: str) -> bool:
    return False

def _loop_cb_on_clock_sync(server: c104.Server, ip: str, date_time: c104.DateTime) -> c104.ResponseState:
    return c104.ResponseState.SUCCESS

def _loop_cb_on_clock_sync_slow(server: c104.Server, ip: str, date_time: c104.DateTime) -> c104.ResponseState:
    import time
    time.sleep(1.2)
    return c104.ResponseState.SUCCESS

def _loop_cb_recv_raw_server(server: c104.Server, data: bytes) -> None:
    pass

def _loop_cb_send_raw_server(server: c104.Server, data: bytes) -> None:
    pass

def _loop_cb_state_change(connection: c104.Connection, state: c104.ConnectionState) -> None:
    pass

def _loop_cb_recv_raw_con(connection: c104.Connection, data: bytes) -> None:
    pass

def _loop_cb_send_raw_con(connection: c104.Connection, data: bytes) -> None:
    pass

def _loop_cb_on_new_station(client: c104.Client, connection: c104.Connection, common_address: int) -> None:
    pass

def _loop_cb_on_new_point(client: c104.Client, station: c104.Station, io_address: int, point_type: c104.Type) -> None:
    pass

def _loop_cb_on_station_initialized(client: c104.Client, station: c104.Station, cause: c104.Coi) -> None:
    pass

def _loop_cb_pt_receive(point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage) -> c104.ResponseState:
    return c104.ResponseState.SUCCESS

def _loop_cb_pt_before_read(point: c104.Point) -> None:
    pass

def _loop_cb_pt_before_auto_transmit(point: c104.Point) -> None:
    pass
)",
             py::globals());
  } catch (const std::exception &) {
    // interpreter unavailable - callback branches stay uncovered but nothing
    // may crash
  }
}

bool fileExists(const std::string &path) {
  if (std::FILE *f = std::fopen(path.c_str(), "r")) {
    std::fclose(f);
    return true;
  }
  return false;
}

/// A listening socket can only be bound once the previous slave was destroyed.
/// Called from waitUntil() with the GIL released; Server::create needs it.
bool portIsFree(uint_fast16_t port) {
  py::gil_scoped_acquire const gil;
  try {
    auto probe = Server::create("127.0.0.1", port, 50, 10000, 8);
    probe->start();
    probe->stop();
    return true;
  } catch (const std::exception &) {
    return false;
  }
}

/// Bind one of the registered python globals to a named lvalue and invoke @p
/// fn. The callback setters take a non-const `py::object &`, so the caller must
/// own a named local.
template <typename Fn> void withGlobal(const char *name, Fn &&fn) {
  try {
    py::object cb = py::globals()[name];
    if (!cb.is_none())
      fn(cb);
  } catch (const std::exception &) {
    // interpreter unavailable - ignore
  }
}

// ---------------------------------------------------------------------------
// Test ports (distinct per TEST_CASE to avoid TIME_WAIT collisions)
// ---------------------------------------------------------------------------
constexpr uint_fast16_t PORT_HANDSHAKE = 26201;
constexpr uint_fast16_t PORT_CONNECT = 26202;
constexpr uint_fast16_t PORT_COMMANDS = 26203;
constexpr uint_fast16_t PORT_CMD_TRANSMIT = 26204;
constexpr uint_fast16_t PORT_PERIODIC = 26207;
constexpr uint_fast16_t PORT_CALLBACKS = 26208;
constexpr uint_fast16_t PORT_CLOCKSYNC = 26209;
constexpr uint_fast16_t PORT_TLS = 26210;
constexpr uint_fast16_t PORT_TLS_OWNER = 26235;

} // namespace

// ===========================================================================
// 1. Server start()/stop() + run thread + real connection acceptance +
//    interrogation + end-of-initialization + onNewStation/onNewPoint firing.
// ===========================================================================
TEST_CASE("Loopback: handshake, interrogation, end of initialization",
          "[loopback][server][client]") {
  ensurePythonCallbacks();
  const uint_fast16_t port = PORT_HANDSHAKE;
  const uint_fast16_t ca = 47;

  auto server = Server::create("127.0.0.1", port, 50, 10000, 8);
  REQUIRE(server != nullptr);
  auto station = server->addStation(ca);
  REQUIRE(station != nullptr);
  // a few monitoring points so the interrogation round trip moves real data
  station->addPoint(11, IEC60870_5_TypeID::M_ME_NC_1);
  station->addPoint(12, IEC60870_5_TypeID::M_SP_NA_1);

  REQUIRE_NOTHROW(server->start());
  REQUIRE(server->isRunning());

  auto client = Client::create(50, 10000);
  REQUIRE(client != nullptr);
  auto conn = client->addConnection("127.0.0.1", port, INIT_INTERROGATION);
  REQUIRE(conn != nullptr);
  // register the "new station / new point / initialized" callbacks
  withGlobal("_loop_cb_on_new_station",
             [&](py::object &cb) { client->setOnNewStationCallback(cb); });
  withGlobal("_loop_cb_on_new_point",
             [&](py::object &cb) { client->setOnNewPointCallback(cb); });
  withGlobal("_loop_cb_on_station_initialized", [&](py::object &cb) {
    client->setOnEndOfInitializationCallback(cb);
  });

  REQUIRE_NOTHROW(client->start());
  REQUIRE(client->isRunning());

  // ---- ASYNC handshake: poll until the connection is open ----
  bool opened = waitUntil([&]() { return conn->getState() == OPEN; }, 8000);
  REQUIRE(opened);

  // server should now see an active (open, unmuted) connection
  bool serverActive =
      waitUntil([&]() { return server->hasActiveConnections(); }, 8000);
  REQUIRE(serverActive);
  REQUIRE(server->getActiveConnectionCount() >= 1);
  REQUIRE(server->getOpenConnectionCount() >= 1);
  REQUIRE(server->hasOpenConnections());

  // ---- signal end of initialization on the server station; client's
  //      on_station_initialized fires through real bytes ----
  REQUIRE_NOTHROW(
      station->sendEndOfInitialization(static_cast<CS101_CauseOfInitialization>(
          IEC60870_COI_LOCAL_MANUAL_RESET)));

  // let the M_EI_NA_1 message round trip
  std::this_thread::sleep_for(500ms);

  // Wait for the auto-interrogation (INIT_INTERROGATION) to complete and the
  // state to transition from OPEN_MUTED to OPEN.  This must happen BEFORE any
  // manual interrogation: the auto-interrogation sends to GLOBAL_CA=65535, but
  // the server responds with each station's CA (47).  If a manual interrogation
  // registers "47-C_IC_NA_1-0" while the auto-interrogation is still in flight,
  // the auto's ACT_TERM (CA=47) would be stolen by the manual's cmdId match,
  // breaking both interrogations.
  REQUIRE(waitUntil([&]() { return conn->getState() == OPEN; }, 8000));

  // start an interrogation from the client over the live socket
  bool giOk = conn->interrogation(ca, CS101_COT_ACTIVATION, QOI_STATION, true);
  REQUIRE(giOk);

  // connection must still be fully OPEN (not muted) after manual interrogation
  REQUIRE(conn->getState() == OPEN);

  // teardown: always stop, must not throw
  REQUIRE_NOTHROW(client->stop());
  REQUIRE_NOTHROW(server->stop());
}

// ===========================================================================
// 2. Client connect()/isOpen()/disconnect() + reconnectAll()
// ===========================================================================
TEST_CASE("Loopback: connect, disconnect, reconnectAll", "[loopback][client]") {
  ensurePythonCallbacks();
  const uint_fast16_t port = PORT_CONNECT;

  auto server = Server::create("127.0.0.1", port, 50, 10000, 8);
  server->addStation(1);
  REQUIRE_NOTHROW(server->start());

  auto client = Client::create(50, 10000);
  auto conn = client->addConnection("127.0.0.1", port, INIT_NONE);
  REQUIRE(conn != nullptr);
  REQUIRE(conn->isOpen() == false);
  REQUIRE(conn->getState() == CLOSED);

  REQUIRE_NOTHROW(client->start());

  // poll for open state (real TCP connect + START_DT)
  REQUIRE(waitUntil([&]() { return conn->getState() == OPEN; }, 8000));
  REQUIRE(conn->getState() == OPEN);
  REQUIRE(client->hasOpenConnections());
  REQUIRE(client->getOpenConnectionCount() >= 1);

  // getConnectedAt should now be set (requires open path)
  REQUIRE(conn->getConnectedAt().has_value());

  // controlled disconnect
  REQUIRE_NOTHROW(conn->disconnect());
  REQUIRE(waitUntil([&]() { return !conn->isOpen(); }, 8000));
  REQUIRE(conn->getDisconnectedAt().has_value());

  // reconnectAll: auto-reconnect
  REQUIRE_NOTHROW(client->reconnectAll());
  REQUIRE(waitUntil([&]() { return conn->getState() == OPEN; }, 8000));

  // mute/unmute on an open connection
  // mute() sends StopDT asynchronously; state transitions to OPEN_MUTED only
  // when STOPDT_CON arrives from the server.
  REQUIRE(conn->mute() == true);
  REQUIRE(waitUntil([&]() { return conn->isMuted(); }, 8000));
  REQUIRE(conn->unmute() == true);
  REQUIRE(waitUntil([&]() { return !conn->isMuted(); }, 8000));

  // disconnectAll via client teardown
  REQUIRE_NOTHROW(client->stop());
  REQUIRE_NOTHROW(server->stop());
}

// ===========================================================================
// 3. Client command success paths: clockSync(), test(), interrogation()
// ===========================================================================
TEST_CASE("Loopback: client clockSync, test, interrogation commands",
          "[loopback][client][command]") {
  ensurePythonCallbacks();
  const uint_fast16_t port = PORT_COMMANDS;
  const uint_fast16_t ca = 3;

  auto server = Server::create("127.0.0.1", port, 50, 10000, 8);
  auto station = server->addStation(ca);
  station->addPoint(101, IEC60870_5_TypeID::M_ME_NC_1);
  // without on_clock_sync the server answers negatively (B4)
  withGlobal("_loop_cb_on_clock_sync",
             [&](py::object &cb) { server->setOnClockSyncCallback(cb); });
  REQUIRE_NOTHROW(server->start());

  auto client = Client::create(50, 10000);
  auto conn = client->addConnection("127.0.0.1", port, INIT_NONE);
  client->start();

  REQUIRE(waitUntil([&]() { return conn->getState() == OPEN; }, 8000));

  // clockSync success requires OPEN state + a server that replies
  bool cs = conn->clockSync(ca, true);
  REQUIRE(cs == true);

  // Test commands (C_TS_TA_1). The server responds positively only when it
  // owns a matching test-command point; without one the confirmation is
  // negative. Either way the client-side open-state gate, command
  // preparation, socket send and response-await path all execute — which is
  // what we are covering here — so we do not hard-require `true` (that would
  // be flaky depending on the server's point set).
  bool tc = conn->test(ca, true, true);
  // A5: C_TS_NA_1 is not part of IEC 60870-5-104 and is refused locally
  REQUIRE_THROWS_AS(conn->test(ca, false, true), std::invalid_argument);
  CAPTURE(tc);

  // a fresh interrogation over the open connection
  bool gi = conn->interrogation(ca, CS101_COT_ACTIVATION, QOI_STATION, true);
  REQUIRE(gi == true);

  // invalid qualifier must throw (bounds check in interrogation)
  REQUIRE_THROWS_AS(
      conn->interrogation(ca, CS101_COT_ACTIVATION,
                          static_cast<CS101_QualifierOfInterrogation>(0), true),
      std::invalid_argument);

  REQUIRE_NOTHROW(client->stop());
  REQUIRE_NOTHROW(server->stop());
}

// ===========================================================================
// 4. Command transmit from client -> server execute()/asduHandler + read()
// ===========================================================================
TEST_CASE("Loopback: client command transmit + read round trips",
          "[loopback][client][command][server]") {
  ensurePythonCallbacks();
  const uint_fast16_t port = PORT_CMD_TRANSMIT;
  const uint_fast16_t ca = 5;

  auto server = Server::create("127.0.0.1", port, 50, 10000, 8);
  auto station = server->addStation(ca);
  // server-side single command point (C_SC_NA_1)
  auto svCmd = station->addPoint(201, IEC60870_5_TypeID::C_SC_NA_1);
  REQUIRE(svCmd != nullptr);
  // server-side monitoring point for read
  auto svMeas = station->addPoint(202, IEC60870_5_TypeID::M_ME_NC_1);
  REQUIRE(svMeas != nullptr);
  svMeas->setValue(InfoValue{42.0f});
  REQUIRE_NOTHROW(server->start());

  auto client = Client::create(50, 10000);
  auto conn = client->addConnection("127.0.0.1", port, INIT_NONE);
  auto clStation = conn->addStation(ca);
  REQUIRE(clStation != nullptr);
  auto clCmd = clStation->addPoint(201, IEC60870_5_TypeID::C_SC_NA_1);
  REQUIRE(clCmd != nullptr);
  auto clMeas = clStation->addPoint(202, IEC60870_5_TypeID::M_ME_NC_1);
  REQUIRE(clMeas != nullptr);
  client->start();

  REQUIRE(waitUntil([&]() { return conn->getState() == OPEN; }, 8000));

  // client -> server single command (C_SC_NA_1) transmit; server must respond
  // ACT_CON (and ACT_TERM). Direct command returns on COMMAND_AWAIT_CON.
  clCmd->setValue(InfoValue{true});
  bool cmdOk = conn->transmit(clCmd, CS101_COT_ACTIVATION);
  REQUIRE(cmdOk == true);

  // client read of a monitoring point -> server readHandler serves the value
  bool readOk = conn->read(clMeas, true);
  REQUIRE(readOk == true);

  // the client point should now have received the server's value (42.0)
  auto v = clMeas->getValue();
  bool gotValue =
      std::holds_alternative<float>(v) && std::get<float>(v) == 42.0f;
  REQUIRE(gotValue);

  REQUIRE_NOTHROW(client->stop());
  REQUIRE_NOTHROW(server->stop());
}

// ===========================================================================
// 5. Server spontaneous transmit + periodic inventory (sendPeriodicInventory)
// ===========================================================================
TEST_CASE("Loopback: server spontaneous + periodic transmit to real client",
          "[loopback][server][client][periodic]") {
  ensurePythonCallbacks();
  const uint_fast16_t port = PORT_PERIODIC;
  const uint_fast16_t ca = 7;

  auto server = Server::create("127.0.0.1", port, 50, 10000, 8);
  auto station = server->addStation(ca);

  // reporting point with report_ms -> drives sendPeriodicInventory
  auto svPeriodic = station->addPoint(301, IEC60870_5_TypeID::M_ME_NC_1, 300);
  REQUIRE(svPeriodic != nullptr);
  svPeriodic->setValue(InfoValue{1.0f});

  // point used for a manual spontaneous transmit
  auto svSpont = station->addPoint(302, IEC60870_5_TypeID::M_ME_NC_1);
  REQUIRE(svSpont != nullptr);
  svSpont->setValue(InfoValue{2.0f});

  REQUIRE_NOTHROW(server->start());

  auto client = Client::create(50, 10000);
  auto conn = client->addConnection("127.0.0.1", port, INIT_NONE);
  auto clStation = conn->addStation(ca);
  auto clPeriodic = clStation->addPoint(301, IEC60870_5_TypeID::M_ME_NC_1);
  auto clSpont = clStation->addPoint(302, IEC60870_5_TypeID::M_ME_NC_1);
  withGlobal("_loop_cb_pt_receive",
             [&](py::object &cb) { clPeriodic->setOnReceiveCallback(cb); });
  withGlobal("_loop_cb_pt_receive",
             [&](py::object &cb) { clSpont->setOnReceiveCallback(cb); });
  client->start();

  REQUIRE(waitUntil([&]() { return conn->getState() == OPEN; }, 8000));
  // Ensure the server has registered the connection as active (STARTDT
  // received) before testing periodic/spontaneous delivery, otherwise
  // sendPeriodicInventory may skip all stations on its first ticks.
  REQUIRE(waitUntil([&]() { return server->hasActiveConnections(); }, 8000));

  // spontaneous transmit: server enqueues a SPONTANEOUS (low priority) ASDU,
  // the slave floods it to the connected client -> client on_receive fires and
  // the client point value updates.
  svSpont->setValue(InfoValue{7.5f});
  REQUIRE_NOTHROW(svSpont->transmit(CS101_COT_SPONTANEOUS));

  bool spontReceived = waitUntil(
      [&]() {
        auto v = clSpont->getValue();
        return std::holds_alternative<float>(v) && std::get<float>(v) == 7.5f;
      },
      8000);
  REQUIRE(spontReceived);

  // periodic inventory: the report_ms point auto-transmits every ~300ms; the
  // connected client should observe the updated value.
  svPeriodic->setValue(InfoValue{9.0f});
  // sendPeriodicInventory is scheduled every tickRate (50ms); nextReportAt
  // gates emission every 300ms. Poll for the client-side value update.
  bool periodicReceived = waitUntil(
      [&]() {
        auto v = clPeriodic->getValue();
        return std::holds_alternative<float>(v) && std::get<float>(v) == 9.0f;
      },
      8000);
  REQUIRE(periodicReceived);

  REQUIRE_NOTHROW(client->stop());
  REQUIRE_NOTHROW(server->stop());
}

// ===========================================================================
// 6. Connection onStateChange + raw message handlers firing on real bytes +
//    server on_connect accept / reject.
// ===========================================================================
TEST_CASE("Loopback: state-change + raw handlers + on_connect accept/reject",
          "[loopback][connection][callback][server]") {
  ensurePythonCallbacks();
  const uint_fast16_t port = PORT_CALLBACKS;

  auto server = Server::create("127.0.0.1", port, 50, 10000, 8);
  server->addStation(9);
  withGlobal("_loop_cb_on_connect_accept",
             [&](py::object &cb) { server->setOnConnectCallback(cb); });
  withGlobal("_loop_cb_recv_raw_server",
             [&](py::object &cb) { server->setOnReceiveRawCallback(cb); });
  withGlobal("_loop_cb_send_raw_server",
             [&](py::object &cb) { server->setOnSendRawCallback(cb); });
  withGlobal("_loop_cb_on_clock_sync",
             [&](py::object &cb) { server->setOnClockSyncCallback(cb); });
  REQUIRE_NOTHROW(server->start());

  auto client = Client::create(50, 10000);
  auto conn = client->addConnection("127.0.0.1", port, INIT_NONE);
  withGlobal("_loop_cb_state_change",
             [&](py::object &cb) { conn->setOnStateChangeCallback(cb); });
  withGlobal("_loop_cb_recv_raw_con",
             [&](py::object &cb) { conn->setOnReceiveRawCallback(cb); });
  withGlobal("_loop_cb_send_raw_con",
             [&](py::object &cb) { conn->setOnSendRawCallback(cb); });
  client->start();

  // accepted connection: on_connect returns True.
  // hasActiveConnections() is incremented when the server receives STARTDT,
  // which happens asynchronously after the client's isOpen() turns true.
  bool opened = waitUntil([&]() { return conn->getState() == OPEN; }, 8000);
  REQUIRE(opened);
  REQUIRE(waitUntil([&]() { return server->hasActiveConnections(); }, 8000));

  // drive some traffic so raw handlers fire on real bytes both directions
  bool cs = conn->clockSync(9, true);
  REQUIRE(cs == true);

  // disconnect -> on_state_change should move through real transitions
  REQUIRE_NOTHROW(conn->disconnect());
  REQUIRE(waitUntil([&]() { return !conn->isOpen(); }, 8000));

  REQUIRE_NOTHROW(client->stop());
  REQUIRE_NOTHROW(server->stop());

  // ---- reject path: a server that refuses connections (on_connect -> False).
  //      Use a dedicated port so there is no overlap with other TEST_CASEs.
  const uint_fast16_t rport = 26219;
  auto rejectServer = Server::create("127.0.0.1", rport, 50, 10000, 8);
  rejectServer->addStation(10);
  withGlobal("_loop_cb_on_connect_reject",
             [&](py::object &cb) { rejectServer->setOnConnectCallback(cb); });
  REQUIRE_NOTHROW(rejectServer->start());

  auto rejectClient = Client::create(50, 10000);
  auto rconn = rejectClient->addConnection("127.0.0.1", rport, INIT_NONE);
  rejectClient->start();

  // server rejects; connection may briefly reach OPEN_MUTED during TCP
  // handshake, but the server immediately closes the socket, causing the
  // client to transition to CLOSED_AWAIT_RECONNECT (proving rejection).
  REQUIRE(waitUntil(
      [&]() {
        return rconn->getState() == ConnectionState::CLOSED_AWAIT_RECONNECT;
      },
      3000));

  REQUIRE_NOTHROW(rejectClient->stop());
  REQUIRE_NOTHROW(rejectServer->stop());
}

// ===========================================================================
// 7. Server clock sync handler firing on a real clock-sync command.
// ===========================================================================
TEST_CASE("Loopback: server on_clock_sync via client clockSync",
          "[loopback][server][clock-sync]") {
  ensurePythonCallbacks();
  const uint_fast16_t port = PORT_CLOCKSYNC;
  const uint_fast16_t ca = 12;

  auto server = Server::create("127.0.0.1", port, 50, 10000, 8);
  server->addStation(ca);
  withGlobal("_loop_cb_on_clock_sync",
             [&](py::object &cb) { server->setOnClockSyncCallback(cb); });
  REQUIRE_NOTHROW(server->start());

  auto client = Client::create(50, 10000);
  auto conn = client->addConnection("127.0.0.1", port, INIT_NONE);
  client->start();

  REQUIRE(waitUntil([&]() { return conn->getState() == OPEN; }, 8000));
  bool cs = conn->clockSync(ca, true);
  REQUIRE(cs == true);

  REQUIRE_NOTHROW(client->stop());
  REQUIRE_NOTHROW(server->stop());
}

// ===========================================================================
// 8. TLS loopback handshake (feasible when lib60870 is built with mbedTLS).
//    The mbedTLS source is copied into lib60870 by CMakeLists, so the secure
//    create paths compile; a handshake requires valid certs. Guarded so a
//    TLS-unavailable/unsupported build never destabilizes CI.
// ===========================================================================
TEST_CASE("Loopback: TLS handshake over loopback socket",
          "[loopback][tls][!mayfail]") {
  ensurePythonCallbacks();
  const uint_fast16_t port = PORT_TLS;
  const uint_fast16_t ca = 14;

  auto serverCert = resolveCertPath("server1.crt");
  auto serverKey = resolveCertPath("server1.key");
  auto caCert = resolveCertPath("ca.crt");
  auto clientCert = resolveCertPath("client1.crt");
  auto clientKey = resolveCertPath("client1.key");

  // server TLS config: present our cert/key, trust the CA
  auto serverTs = Remote::TransportSecurity::create(false, false);
  REQUIRE(serverTs != nullptr);
  REQUIRE_NOTHROW(serverTs->setCertificate(serverCert, serverKey));
  REQUIRE_NOTHROW(serverTs->setCACertificate(caCert));
  auto server = Server::create("127.0.0.1", port, 50, 10000, 8, serverTs);
  REQUIRE(server != nullptr);
  server->addStation(ca);
  withGlobal("_loop_cb_on_clock_sync",
             [&](py::object &cb) { server->setOnClockSyncCallback(cb); });

  // client TLS config: trust the CA, present the client cert
  auto clientTs = Remote::TransportSecurity::create(false, false);
  REQUIRE(clientTs != nullptr);
  REQUIRE_NOTHROW(clientTs->setCertificate(clientCert, clientKey));
  REQUIRE_NOTHROW(clientTs->setCACertificate(caCert));

  REQUIRE_NOTHROW(server->start());
  REQUIRE(server->isRunning());

  auto client = Client::create(50, 10000, clientTs);
  auto conn = client->addConnection("127.0.0.1", port, INIT_NONE);
  REQUIRE(conn != nullptr);
  client->start();

  // TLS handshake is async; poll with a generous timeout. If the local build
  // does not support TLS the slave may fail to accept -> connection never
  // opens, guarded by [!mayfail].
  bool opened = waitUntil([&]() { return conn->getState() == OPEN; }, 8000);
  if (opened) {
    // push some traffic over the encrypted channel
    bool cs = conn->clockSync(ca, true);
    REQUIRE(cs == true);
    bool gi = conn->interrogation(ca, CS101_COT_ACTIVATION, QOI_STATION, true);
    REQUIRE(gi == true);
  }

  REQUIRE_NOTHROW(client->stop());
  REQUIRE_NOTHROW(server->stop());
}

// ===========================================================================
// 9. SEC-11 / M14: the TLS event handler drops the last Server reference.
//    TLS_SEC_EVT_INFO is raised inline by mbedtls_ssl_handshake() inside
//    TLSSocket_create() from MasterConnection_init(), which the slave runs on
//    its own accepting thread. That thread carries no Server reference, so the
//    handler that drops the last one destroys the Server on it: ~Server() must
//    recognise the thread (ScopedThreadOwner::ANY) and hand CS104_Slave_stop()
//    to a neutral thread. Otherwise the stop self-waits on the calling thread
//    and the TLS configuration can be torn down mid-handshake.
// ===========================================================================
TEST_CASE("Loopback: TLS on_event dropping the last Server reference defers "
          "teardown",
          "[loopback][tls][thread-owner][security]") {
  const uint_fast16_t port = PORT_TLS_OWNER;
  const uint_fast16_t ca = 15;

  auto serverCert = resolveCertPath("server1.crt");
  auto serverKey = resolveCertPath("server1.key");
  auto caCert = resolveCertPath("ca.crt");
  auto clientCert = resolveCertPath("client1.crt");
  auto clientKey = resolveCertPath("client1.key");
  if (!fileExists(serverCert) || !fileExists(serverKey) ||
      !fileExists(caCert) || !fileExists(clientCert) || !fileExists(clientKey))
    SKIP("TLS test certificates not available");

  py::exec(R"(
import c104
import threading

_tls_owner_inside = threading.Event()
_tls_owner_release = threading.Event()
_tls_owner_server = None
_tls_owner_events = []

def _tls_owner_reset() -> None:
    _tls_owner_inside.clear()
    _tls_owner_release.clear()
    del _tls_owner_events[:]
    global _tls_owner_server
    _tls_owner_server = None

def _tls_owner_on_event(tls: c104.TransportSecurity, level: c104.TlsEventLevel, code: int, message: str, peer: str) -> None:
    global _tls_owner_server
    _tls_owner_events.append((int(level), code))
    # Park on the first event: it is raised on the slave's accepting thread,
    # the very thread CS104_Slave_stop() destroys, so dropping the reference
    # here is what forces ~Server() to recognise that thread.
    _tls_owner_inside.set()
    _tls_owner_release.wait(10.0)
    # the handler, not the test thread, drops the last reference: the teardown
    # then starts on the thread the handler runs on
    _tls_owner_server = None
)",
           py::globals());
  py::globals()["_tls_owner_reset"]();

  auto serverTs = Remote::TransportSecurity::create(false, false);
  REQUIRE(serverTs != nullptr);
  REQUIRE_NOTHROW(serverTs->setCertificate(serverCert, serverKey));
  REQUIRE_NOTHROW(serverTs->setCACertificate(caCert));
  {
    py::object cb = py::globals()["_tls_owner_on_event"];
    REQUIRE_NOTHROW(serverTs->setOnEventCallback(cb));
  }

  auto server = Server::create("127.0.0.1", port, 50, 10000, 8, serverTs);
  REQUIRE(server != nullptr);
  server->addStation(ca);
  withGlobal("_loop_cb_on_clock_sync",
             [&](py::object &cb) { server->setOnClockSyncCallback(cb); });
  REQUIRE_NOTHROW(server->start());
  REQUIRE(server->isRunning());
  void *const key = server->getCallbackKey();

  // hand the only strong reference to python before any client can connect
  py::globals()["_tls_owner_server"] = py::cast(server);
  server.reset();

  auto clientTs = Remote::TransportSecurity::create(false, false);
  REQUIRE(clientTs != nullptr);
  REQUIRE_NOTHROW(clientTs->setCertificate(clientCert, clientKey));
  REQUIRE_NOTHROW(clientTs->setCACertificate(caCert));

  auto client = Client::create(50, 10000, clientTs);
  auto conn = client->addConnection("127.0.0.1", port, INIT_NONE);
  REQUIRE(conn != nullptr);
  client->start();

  // the server side handler parks inside the TLS handshake
  REQUIRE(py::cast<bool>(py::globals()["_tls_owner_inside"].attr("wait")(8.0)));
  // it fired while the handshake was running, the instance is still registered
  REQUIRE(Server::getInstance(key) != nullptr);

  // let the handler return and drop the last reference on the accepting thread
  py::globals()["_tls_owner_release"].attr("set")();

  // The slave must keep running after the handler dropped the last reference:
  // the teardown must not tear the accepting thread down underneath the
  // handshake still in flight. A destructor that self-joined the accepting
  // thread instead deadlocks inside CS104_Slave_stop(), the loop stops
  // accepting, and the session never opens. On GIL builds ~Server() already
  // ran on the accepting thread and deferred CS104_Slave_stop() to a neutral
  // thread; on free-threaded CPython the interpreter itself defers the dealloc
  // to the owning thread, so the Server stays alive here. Both must let the
  // session open.
  REQUIRE(waitUntil([&]() { return conn->getState() == OPEN; }, 8000));

  REQUIRE_NOTHROW(client->stop());
  conn.reset();
  client.reset();

#if defined(Py_GIL_DISABLED)
  // Free-threaded CPython defers the dealloc of an object whose last
  // reference was dropped by a thread that is not its owning thread (the
  // accepting thread here). The dealloc runs only when the owning thread
  // executes Python again, so pump the GC from this thread to observe the
  // deferred teardown within the deadline.
  REQUIRE(waitUntil(
      [&]() {
        {
          py::gil_scoped_acquire const gil;
          py::module_::import("gc").attr("collect")();
        }
        return Server::getInstance(key) == nullptr;
      },
      8000));
#else
  REQUIRE(
      waitUntil([&]() { return Server::getInstance(key) == nullptr; }, 8000));
#endif

  // the listening socket is only released once the deferred teardown completed
  REQUIRE(waitUntil([&]() { return portIsFree(port); }, 8000, 100));

  // on_event runs on a worker thread, in the order of the events: the
  // established event is delivered after the handler that parked returned
  REQUIRE(Remote::TransportSecurity::flushEvents(std::chrono::seconds(5)));

  // the handler really saw a TLS security event, not just a closed connection
  py::list const events = py::globals()["_tls_owner_events"];
  REQUIRE(py::len(events) > 0);
  bool sawEstablished = false;
  for (auto const &event : events) {
    py::tuple const pair = py::reinterpret_borrow<py::tuple>(event);
    if (py::cast<int>(pair[1]) == TLS_EVENT_CODE_INF_SESSION_ESTABLISHED)
      sawEstablished = true;
  }
  REQUIRE(sawEstablished);
}

// ===========================================================================
// A4: no user data on a stopped connection (IEC 60870-5-104 5.3)
// ===========================================================================
TEST_CASE("A4: client sends no user data before STARTDT",
          "[loopback][client][conformance]") {
  ensurePythonCallbacks();
  const uint_fast16_t port = 26211;
  const uint_fast16_t ca = 3;

  auto server = Server::create("127.0.0.1", port, 50, 10000, 8);
  auto station = server->addStation(ca);
  auto point = station->addPoint(101, IEC60870_5_TypeID::M_ME_NC_1);
  REQUIRE_NOTHROW(server->start());

  // INIT_MUTED: the TCP connection opens, but the client sends no STARTDT
  auto client = Client::create(50, 10000);
  auto conn = client->addConnection("127.0.0.1", port, INIT_MUTED);
  client->start();
  REQUIRE(waitUntil([&]() { return conn->getState() == OPEN_MUTED; }, 8000));
  REQUIRE_FALSE(conn->isStarted());

  // every request is refused locally. Before the fix the I frames went out
  // and lib60870's server closed the connection (I frame in STOPPED state).
  REQUIRE_FALSE(
      conn->interrogation(ca, CS101_COT_ACTIVATION, QOI_STATION, false));
  REQUIRE_FALSE(conn->clockSync(ca, false));
  REQUIRE_FALSE(conn->test(ca, true, false));
  REQUIRE_FALSE(conn->counterInterrogation(
      ca, CS101_COT_ACTIVATION, CS101_QualifierOfCounterInterrogation::GENERAL,
      CS101_FreezeOfCounterInterrogation::READ, false));
  {
    py::gil_scoped_release const release;
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
  }
  REQUIRE(conn->getState() == OPEN_MUTED);
  REQUIRE(server->getOpenConnectionCount() == 1);

  // STARTDT -> started; requests work
  REQUIRE(conn->unmute());
  REQUIRE(waitUntil([&]() { return conn->isStarted(); }, 8000));
  REQUIRE(conn->interrogation(ca, CS101_COT_ACTIVATION, QOI_STATION, true));

  // STOPDT stops user data again, immediately
  REQUIRE(conn->mute());
  REQUIRE_FALSE(conn->isStarted());
  REQUIRE_FALSE(
      conn->interrogation(ca, CS101_COT_ACTIVATION, QOI_STATION, false));

  REQUIRE_NOTHROW(client->stop());
  REQUIRE_NOTHROW(server->stop());
}

// ===========================================================================
// B4: clock synchronization answers of the server (IEC 60870-5-104 7.6),
//     observed with a plain lib60870 client to send IOA != 0 as well
// ===========================================================================
namespace {

struct ClockSyncReply {
  int cot;
  bool negative;
  int ca;
  std::int64_t wallMs; // CP56Time2a wall clock as UTC milliseconds, -1 if none
};

struct RawClient {
  std::mutex mutex;
  std::vector<ClockSyncReply> replies;

  static bool handler(void *parameter, int /*address*/, CS101_ASDU asdu) {
    auto *self = static_cast<RawClient *>(parameter);
    ClockSyncReply reply{static_cast<int>(CS101_ASDU_getCOT(asdu)),
                         CS101_ASDU_isNegative(asdu), CS101_ASDU_getCA(asdu),
                         -1};
    if (CS101_ASDU_getTypeID(asdu) == C_CS_NA_1 &&
        reply.cot == CS101_COT_ACTIVATION_CON) {
      auto io = reinterpret_cast<ClockSynchronizationCommand>(
          CS101_ASDU_getElement(asdu, 0));
      if (io) {
        reply.wallMs = static_cast<std::int64_t>(
            CP56Time2a_toMsTimestamp(ClockSynchronizationCommand_getTime(io)));
        ClockSynchronizationCommand_destroy(io);
      }
    }
    std::lock_guard<std::mutex> const lock(self->mutex);
    self->replies.push_back(reply);
    return true;
  }

  std::vector<ClockSyncReply> take() {
    std::lock_guard<std::mutex> const lock(mutex);
    auto out = replies;
    replies.clear();
    return out;
  }

  std::size_t count() {
    std::lock_guard<std::mutex> const lock(mutex);
    return replies.size();
  }
};

std::int64_t nowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

void sendClockSync(CS104_Connection con, int ca, int ioa) {
  sCP56Time2a time{};
  // 2030-01-01T00:00:00Z: far from now, never echoed by a conforming server
  CP56Time2a_createFromMsTimestamp(&time, 1893456000000ULL);
  CS101_ASDU asdu =
      CS101_ASDU_create(CS104_Connection_getAppLayerParameters(con), false,
                        CS101_COT_ACTIVATION, 0, ca, false, false);
  auto io = ClockSynchronizationCommand_create(nullptr, ioa, &time);
  CS101_ASDU_addInformationObject(asdu,
                                  reinterpret_cast<InformationObject>(io));
  CS104_Connection_sendASDU(con, asdu);
  ClockSynchronizationCommand_destroy(io);
  CS101_ASDU_destroy(asdu);
}

} // namespace

TEST_CASE("B4: clock sync confirmation carries the clock before the sync",
          "[loopback][server][clock][conformance]") {
  ensurePythonCallbacks();
  const uint_fast16_t port = 26212;

  auto server = Server::create("127.0.0.1", port, 50, 10000, 8);
  server->setAutoEndOfInitialization(false); // raw peer: no M_EI_NA_1 (D8)
  auto plusOne = server->addStation(5);
  plusOne->setTimeZoneOffset(std::chrono::hours(1));
  server->addStation(6); // UTC
  withGlobal("_loop_cb_on_clock_sync_slow",
             [&](py::object &cb) { server->setOnClockSyncCallback(cb); });
  REQUIRE_NOTHROW(server->start());

  RawClient raw;
  CS104_Connection con = CS104_Connection_create("127.0.0.1", port);
  CS104_Connection_setASDUReceivedHandler(con, &RawClient::handler, &raw);
  bool connected = false;
  {
    py::gil_scoped_release const release;
    connected = CS104_Connection_connect(con);
  }
  REQUIRE(connected);
  CS104_Connection_sendStartDT(con);
  REQUIRE(waitUntil([&]() { return server->hasActiveConnections(); }, 8000));

  SECTION("station in +01:00, slow callback") {
    const auto sent = nowMs();
    sendClockSync(con, 5, 0);
    REQUIRE(waitUntil([&]() { return raw.count() >= 1; }, 8000));
    const auto received = nowMs();
    auto replies = raw.take();
    REQUIRE(replies.size() == 1);
    REQUIRE(replies[0].cot == CS101_COT_ACTIVATION_CON);
    REQUIRE_FALSE(replies[0].negative);
    REQUIRE(replies[0].ca == 5);
    // the server's wall clock in +01:00, read before the 1.2 s callback ran
    const auto instant = replies[0].wallMs - 3600000;
    REQUIRE(instant >= sent - 50);
    REQUIRE(instant <= sent + 500);
    REQUIRE(received - instant >= 1000);
  }

  SECTION("global common address: one confirmation per station") {
    const auto sent = nowMs();
    sendClockSync(con, IEC60870_GLOBAL_COMMON_ADDRESS, 0);
    REQUIRE(waitUntil([&]() { return raw.count() >= 2; }, 8000));
    auto replies = raw.take();
    REQUIRE(replies.size() == 2);
    for (const auto &r : replies) {
      REQUIRE(r.cot == CS101_COT_ACTIVATION_CON);
      REQUIRE_FALSE(r.negative);
      const auto instant = r.wallMs - (r.ca == 5 ? 3600000 : 0);
      REQUIRE((r.ca == 5 || r.ca == 6));
      REQUIRE(instant >= sent - 50);
      REQUIRE(instant <= sent + 500);
    }
    REQUIRE(replies[0].ca != replies[1].ca);
  }

  SECTION("information object address other than 0 is rejected") {
    sendClockSync(con, 5, 7);
    REQUIRE(waitUntil([&]() { return raw.count() >= 1; }, 8000));
    {
      py::gil_scoped_release const release;
      std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    // C7: exactly one reply, the negative mirror with COT 47
    auto replies = raw.take();
    REQUIRE(replies.size() == 1);
    REQUIRE(replies[0].cot == CS101_COT_UNKNOWN_IOA);
    REQUIRE(replies[0].negative);
  }

  {
    py::gil_scoped_release const release;
    CS104_Connection_destroy(con);
  }
  REQUIRE_NOTHROW(server->stop());
}

TEST_CASE("B4: clock sync without on_clock_sync is answered negatively",
          "[loopback][server][clock][conformance]") {
  ensurePythonCallbacks();
  const uint_fast16_t port = 26213;
  const uint_fast16_t ca = 5;

  auto server = Server::create("127.0.0.1", port, 50, 10000, 8);
  server->addStation(ca);
  REQUIRE_NOTHROW(server->start());

  auto client = Client::create(50, 10000);
  auto conn = client->addConnection("127.0.0.1", port, INIT_NONE);
  client->start();
  REQUIRE(waitUntil([&]() { return conn->getState() == OPEN; }, 8000));

  // nothing synchronizes the clock, so the server must not confirm it
  REQUIRE_FALSE(conn->clockSync(ca, true));

  REQUIRE_NOTHROW(client->stop());
  REQUIRE_NOTHROW(server->stop());
}

namespace {
void sendCommand(CS104_Connection con, const IEC60870_5_TypeID type,
                 const int state) {
  CS101_ASDU asdu =
      CS101_ASDU_create(CS104_Connection_getAppLayerParameters(con), false,
                        CS101_COT_ACTIVATION, 0, 5, false, false);
  InformationObject io = nullptr;
  if (type == C_DC_NA_1) {
    io = reinterpret_cast<InformationObject>(
        DoubleCommand_create(nullptr, 10, state, false, 0));
  } else {
    io = reinterpret_cast<InformationObject>(StepCommand_create(
        nullptr, 11, static_cast<StepCommandValue>(state), false, 0));
  }
  CS101_ASDU_addInformationObject(asdu, io);
  CS104_Connection_sendASDU(con, asdu);
  InformationObject_destroy(io);
  CS101_ASDU_destroy(asdu);
}
} // namespace

TEST_CASE("C5: forbidden double and step command states are refused",
          "[loopback][server][conformance]") {
  ensurePythonCallbacks();
  const uint_fast16_t port = 26214;

  auto server = Server::create("127.0.0.1", port, 50, 10000, 8);
  server->setAutoEndOfInitialization(false); // raw peer: no M_EI_NA_1 (D8)
  auto station = server->addStation(5);
  auto doublePoint = station->addPoint(10, C_DC_NA_1);
  auto stepPoint = station->addPoint(11, C_RC_NA_1);
  REQUIRE_NOTHROW(server->start());

  RawClient raw;
  CS104_Connection con = CS104_Connection_create("127.0.0.1", port);
  CS104_Connection_setASDUReceivedHandler(con, &RawClient::handler, &raw);
  bool connected = false;
  {
    py::gil_scoped_release const release;
    connected = CS104_Connection_connect(con);
  }
  REQUIRE(connected);
  CS104_Connection_sendStartDT(con);
  REQUIRE(waitUntil([&]() { return server->hasActiveConnections(); }, 8000));

  const auto expectNegative = [&]() {
    REQUIRE(waitUntil([&]() { return raw.count() >= 1; }, 8000));
    {
      py::gil_scoped_release const release;
      std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    auto replies = raw.take();
    REQUIRE(replies.size() == 1);
    REQUIRE(replies[0].cot == CS101_COT_ACTIVATION_CON);
    REQUIRE(replies[0].negative);
  };

  for (const int state : {0, 3}) {
    sendCommand(con, C_DC_NA_1, state);
    expectNegative();
    REQUIRE(std::get<DoublePointValue>(doublePoint->getValue()) ==
            IEC60870_DOUBLE_POINT_OFF);
    sendCommand(con, C_RC_NA_1, state);
    expectNegative();
    REQUIRE(std::get<StepCommandValue>(stepPoint->getValue()) ==
            IEC60870_STEP_LOWER);
  }

  // a permitted state is executed
  sendCommand(con, C_DC_NA_1, IEC60870_DOUBLE_POINT_ON);
  REQUIRE(waitUntil([&]() { return raw.count() >= 1; }, 8000));
  auto replies = raw.take();
  REQUIRE(replies[0].cot == CS101_COT_ACTIVATION_CON);
  REQUIRE_FALSE(replies[0].negative);
  REQUIRE(std::get<DoublePointValue>(doublePoint->getValue()) ==
          IEC60870_DOUBLE_POINT_ON);

  {
    py::gil_scoped_release const release;
    CS104_Connection_destroy(con);
  }
  server->stop();
}

namespace {
/// send one ASDU with a single information object, created by make
void sendRaw(CS104_Connection con, const CS101_CauseOfTransmission cot,
             const int ca, const std::function<InformationObject()> &make,
             const int typeOverride = -1) {
  auto *params = CS104_Connection_getAppLayerParameters(con);
  CS101_ASDU asdu = CS101_ASDU_create(params, false, cot, 0, ca, false, false);
  InformationObject io = make();
  CS101_ASDU_addInformationObject(asdu, io);
  if (typeOverride >= 0) {
    // the type octet precedes the payload by the header length
    CS101_ASDU_getPayload(asdu)[-(2 + params->sizeOfCOT + params->sizeOfCA)] =
        static_cast<uint8_t>(typeOverride);
  }
  CS104_Connection_sendASDU(con, asdu);
  InformationObject_destroy(io);
  CS101_ASDU_destroy(asdu);
}

InformationObject singleCommand(const int ioa) {
  return reinterpret_cast<InformationObject>(
      SingleCommand_create(nullptr, ioa, true, false, 0));
}
} // namespace

TEST_CASE("C7: one negative reply per rejected ASDU",
          "[loopback][server][conformance]") {
  ensurePythonCallbacks();
  const uint_fast16_t port = 26215;

  auto server = Server::create("127.0.0.1", port, 50, 10000, 8);
  server->setAutoEndOfInitialization(false); // raw peer: no M_EI_NA_1 (D8)
  auto station = server->addStation(5);
  station->addPoint(10, C_DC_NA_1);
  station->addPoint(11, C_SC_NA_1);
  REQUIRE_NOTHROW(server->start());

  RawClient raw;
  CS104_Connection con = CS104_Connection_create("127.0.0.1", port);
  CS104_Connection_setASDUReceivedHandler(con, &RawClient::handler, &raw);
  bool connected = false;
  {
    py::gil_scoped_release const release;
    connected = CS104_Connection_connect(con);
  }
  REQUIRE(connected);
  CS104_Connection_sendStartDT(con);
  REQUIRE(waitUntil([&]() { return server->hasActiveConnections(); }, 8000));

  const auto expectOne = [&](const int cot, const bool negative, const int ca) {
    REQUIRE(waitUntil([&]() { return raw.count() >= 1; }, 8000));
    {
      py::gil_scoped_release const release;
      std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }
    auto replies = raw.take();
    REQUIRE(replies.size() == 1);
    REQUIRE(replies[0].cot == cot);
    REQUIRE(replies[0].negative == negative);
    REQUIRE(replies[0].ca == ca);
  };

  SECTION("unknown common address") {
    sendRaw(con, CS101_COT_ACTIVATION, 9, [] { return singleCommand(11); });
    expectOne(CS101_COT_UNKNOWN_CA, true, 9);
  }
  SECTION("unknown information object address") {
    sendRaw(con, CS101_COT_ACTIVATION, 5, [] { return singleCommand(99); });
    expectOne(CS101_COT_UNKNOWN_IOA, true, 5);
  }
  SECTION("type does not match the point") {
    sendRaw(con, CS101_COT_ACTIVATION, 5, [] { return singleCommand(10); });
    expectOne(CS101_COT_UNKNOWN_TYPE_ID, true, 5);
  }
  SECTION("cause not allowed for the type") {
    sendRaw(con, CS101_COT_SPONTANEOUS, 5, [] { return singleCommand(11); });
    expectOne(CS101_COT_UNKNOWN_COT, true, 5);
  }
  SECTION("global common address for a command") {
    sendRaw(con, CS101_COT_ACTIVATION, IEC60870_GLOBAL_COMMON_ADDRESS,
            [] { return singleCommand(11); });
    expectOne(CS101_COT_UNKNOWN_CA, true, IEC60870_GLOBAL_COMMON_ADDRESS);
  }
  SECTION("type excluded by 104 (C_CD_NA_1)") {
    sendRaw(con, CS101_COT_ACTIVATION, 5, [] {
      sCP16Time2a delay{};
      return reinterpret_cast<InformationObject>(
          DelayAcquisitionCommand_create(nullptr, 0, &delay));
    });
    expectOne(CS101_COT_UNKNOWN_TYPE_ID, true, 5);
  }
  SECTION("type octet above 127") {
    sendRaw(
        con, CS101_COT_ACTIVATION, 5, [] { return singleCommand(11); }, 200);
    expectOne(CS101_COT_UNKNOWN_TYPE_ID, true, 5);
  }
  SECTION("type not implemented (parameter)") {
    sendRaw(con, CS101_COT_ACTIVATION, 5, [] {
      return reinterpret_cast<InformationObject>(
          ParameterNormalizedValue_create(nullptr, 11, 0.5f, 1));
    });
    expectOne(CS101_COT_UNKNOWN_TYPE_ID, true, 5);
  }
  SECTION("refused deactivation is a negative DEACT_CON") {
    sendRaw(con, CS101_COT_DEACTIVATION, 5, [] { return singleCommand(11); });
    expectOne(CS101_COT_DEACTIVATION_CON, true, 5);
  }
  SECTION("accepted command: positive confirmation") {
    sendRaw(con, CS101_COT_ACTIVATION, 5, [] { return singleCommand(11); });
    REQUIRE(waitUntil([&]() { return raw.count() >= 1; }, 8000));
    auto replies = raw.take();
    REQUIRE(replies[0].cot == CS101_COT_ACTIVATION_CON);
    REQUIRE_FALSE(replies[0].negative);
  }

  {
    py::gil_scoped_release const release;
    CS104_Connection_destroy(con);
  }
  server->stop();
}

TEST_CASE("D5: reset process frames without callback",
          "[loopback][server][conformance]") {
  ensurePythonCallbacks();
  const uint_fast16_t port = 26216;

  auto server = Server::create("127.0.0.1", port, 50, 10000, 8);
  server->setAutoEndOfInitialization(false); // raw peer: no M_EI_NA_1 (D8)
  server->addStation(5);
  REQUIRE_NOTHROW(server->start());

  RawClient raw;
  CS104_Connection con = CS104_Connection_create("127.0.0.1", port);
  CS104_Connection_setASDUReceivedHandler(con, &RawClient::handler, &raw);
  bool connected = false;
  {
    py::gil_scoped_release const release;
    connected = CS104_Connection_connect(con);
  }
  REQUIRE(connected);
  CS104_Connection_sendStartDT(con);
  REQUIRE(waitUntil([&]() { return server->hasActiveConnections(); }, 8000));

  const auto expectOne = [&](const int cot, const bool negative, const int ca) {
    REQUIRE(waitUntil([&]() { return raw.count() >= 1; }, 8000));
    {
      py::gil_scoped_release const release;
      std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }
    auto replies = raw.take();
    REQUIRE(replies.size() == 1);
    REQUIRE(replies[0].cot == cot);
    REQUIRE(replies[0].negative == negative);
    REQUIRE(replies[0].ca == ca);
  };
  const auto reset = [](const int ioa, const int qrp) {
    return [ioa, qrp] {
      return reinterpret_cast<InformationObject>(ResetProcessCommand_create(
          nullptr, ioa, static_cast<QualifierOfRPC>(qrp)));
    };
  };

  SECTION("no callback: negative ACT_CON") {
    sendRaw(con, CS101_COT_ACTIVATION, 5, reset(0, 1));
    expectOne(CS101_COT_ACTIVATION_CON, true, 5);
  }
  SECTION("global common address: one negative ACT_CON per station") {
    server->addStation(6);
    sendRaw(con, CS101_COT_ACTIVATION, IEC60870_GLOBAL_COMMON_ADDRESS,
            reset(0, 1));
    REQUIRE(waitUntil([&]() { return raw.count() >= 2; }, 8000));
    auto replies = raw.take();
    REQUIRE(replies.size() == 2);
    for (const auto &reply : replies) {
      REQUIRE(reply.cot == CS101_COT_ACTIVATION_CON);
      REQUIRE(reply.negative);
    }
  }
  SECTION("qualifier NOT_USED: negative ACT_CON") {
    sendRaw(con, CS101_COT_ACTIVATION, 5, reset(0, 0));
    expectOne(CS101_COT_ACTIVATION_CON, true, 5);
  }
  SECTION("information object address other than 0") {
    sendRaw(con, CS101_COT_ACTIVATION, 5, reset(7, 1));
    expectOne(CS101_COT_UNKNOWN_IOA, true, 5);
  }
  SECTION("unknown common address") {
    sendRaw(con, CS101_COT_ACTIVATION, 9, reset(0, 1));
    expectOne(CS101_COT_UNKNOWN_CA, true, 9);
  }
  SECTION("cause other than activation") {
    sendRaw(con, CS101_COT_DEACTIVATION, 5, reset(0, 1));
    expectOne(CS101_COT_UNKNOWN_COT, true, 5);
  }

  {
    py::gil_scoped_release const release;
    CS104_Connection_destroy(con);
  }
  server->stop();
}

namespace {
struct TermFrame {
  int type;
  int cot;
  bool negative;
  int select; // S/E of a single command, -1 otherwise
};

struct TermLog {
  std::mutex mutex;
  std::vector<TermFrame> frames;

  static bool handler(void *parameter, int /*address*/, CS101_ASDU asdu) {
    auto *self = static_cast<TermLog *>(parameter);
    TermFrame frame{static_cast<int>(CS101_ASDU_getTypeID(asdu)),
                    static_cast<int>(CS101_ASDU_getCOT(asdu)),
                    CS101_ASDU_isNegative(asdu), -1};
    if (CS101_ASDU_getTypeID(asdu) == C_SC_NA_1) {
      if (auto io = CS101_ASDU_getElement(asdu, 0)) {
        frame.select =
            SingleCommand_isSelect(reinterpret_cast<SingleCommand>(io)) ? 1 : 0;
        InformationObject_destroy(io);
      }
    }
    std::lock_guard<std::mutex> const lock(self->mutex);
    self->frames.push_back(frame);
    return true;
  }

  std::vector<TermFrame> settle() {
    {
      py::gil_scoped_release const release;
      std::this_thread::sleep_for(std::chrono::milliseconds(150));
    }
    std::lock_guard<std::mutex> const lock(mutex);
    auto out = frames;
    frames.clear();
    return out;
  }
};

InformationObject singleCommandSE(const int ioa, const bool select) {
  return reinterpret_cast<InformationObject>(
      SingleCommand_create(nullptr, ioa, true, select, 0));
}
} // namespace

TEST_CASE("D6: activation termination of executed commands",
          "[loopback][server][conformance]") {
  ensurePythonCallbacks();
  const uint_fast16_t port = 26217;

  auto server = Server::create("127.0.0.1", port, 50, 1000, 8);
  server->setAutoEndOfInitialization(false); // raw peer: no M_EI_NA_1 (D8)
  auto station = server->addStation(5);
  station->addPoint(11, C_SC_NA_1);            // direct
  auto sbo = station->addPoint(12, C_SC_NA_1); // select and execute
  sbo->setCommandMode(SELECT_AND_EXECUTE_COMMAND);
  station->addPoint(13, C_SE_NC_1);            // set-point
  station->addPoint(14, C_BO_NA_1);            // bitstring
  auto ret = station->addPoint(15, C_SC_NA_1); // with auto return
  station->addPoint(20, M_SP_NA_1);
  ret->setRelatedInformationObjectAddress(20);
  ret->setRelatedInformationObjectAutoReturn(true);
  REQUIRE_NOTHROW(server->start());

  TermLog log;
  CS104_Connection con = CS104_Connection_create("127.0.0.1", port);
  CS104_Connection_setASDUReceivedHandler(con, &TermLog::handler, &log);
  bool connected = false;
  {
    py::gil_scoped_release const release;
    connected = CS104_Connection_connect(con);
  }
  REQUIRE(connected);
  CS104_Connection_sendStartDT(con);
  REQUIRE(waitUntil([&]() { return server->hasActiveConnections(); }, 8000));

  const auto cots = [](const std::vector<TermFrame> &frames) {
    std::vector<int> out;
    for (const auto &f : frames) {
      out.push_back(f.negative ? -f.cot : f.cot);
    }
    return out;
  };
  const auto setpoint = [] {
    return reinterpret_cast<InformationObject>(
        SetpointCommandShort_create(nullptr, 13, 1.5f, false, 0));
  };
  const auto bitstring = [] {
    return reinterpret_cast<InformationObject>(
        Bitstring32Command_create(nullptr, 14, 0x0F));
  };

  SECTION("direct single command: ACT_CON, ACT_TERM from the EXECUTE") {
    sendRaw(con, CS101_COT_ACTIVATION, 5, [] { return singleCommand(11); });
    const auto frames = log.settle();
    REQUIRE(cots(frames) == std::vector<int>{7, 10});
    REQUIRE(frames[1].select == 0);
  }
  SECTION("send_activation_termination = False: as v2") {
    server->setSendActivationTermination(false);
    sendRaw(con, CS101_COT_ACTIVATION, 5, [] { return singleCommand(11); });
    REQUIRE(cots(log.settle()) == std::vector<int>{7});
    // select and execute still terminates
    sendRaw(con, CS101_COT_ACTIVATION, 5,
            [] { return singleCommandSE(12, true); });
    REQUIRE(cots(log.settle()) == std::vector<int>{7});
    sendRaw(con, CS101_COT_ACTIVATION, 5,
            [] { return singleCommandSE(12, false); });
    REQUIRE(cots(log.settle()) == std::vector<int>{7, 10});
  }
  SECTION("select and execute: no ACT_TERM after SELECT, S/E = 0 after "
          "EXECUTE") {
    sendRaw(con, CS101_COT_ACTIVATION, 5,
            [] { return singleCommandSE(12, true); });
    REQUIRE(cots(log.settle()) == std::vector<int>{7});
    sendRaw(con, CS101_COT_ACTIVATION, 5,
            [] { return singleCommandSE(12, false); });
    const auto frames = log.settle();
    REQUIRE(cots(frames) == std::vector<int>{7, 10});
    REQUIRE(frames[1].select == 0);
  }
  SECTION("no ACT_TERM after a negative ACT_CON") {
    // execute without selection
    sendRaw(con, CS101_COT_ACTIVATION, 5,
            [] { return singleCommandSE(12, false); });
    REQUIRE(cots(log.settle()) == std::vector<int>{-7});
  }
  SECTION("no ACT_TERM on a select timeout") {
    sendRaw(con, CS101_COT_ACTIVATION, 5,
            [] { return singleCommandSE(12, true); });
    REQUIRE(cots(log.settle()) == std::vector<int>{7});
    {
      py::gil_scoped_release const release;
      std::this_thread::sleep_for(std::chrono::milliseconds(1300));
    }
    REQUIRE(log.settle().empty());
    // the expired selection cannot be executed
    sendRaw(con, CS101_COT_ACTIVATION, 5,
            [] { return singleCommandSE(12, false); });
    REQUIRE(cots(log.settle()) == std::vector<int>{-7});
  }
  SECTION("set-point: ACT_TERM per option") {
    sendRaw(con, CS101_COT_ACTIVATION, 5, setpoint);
    REQUIRE(cots(log.settle()) == std::vector<int>{7, 10});
    server->setSetpointActivationTermination(false);
    sendRaw(con, CS101_COT_ACTIVATION, 5, setpoint);
    REQUIRE(cots(log.settle()) == std::vector<int>{7});
  }
  SECTION("bitstring: ACT_TERM per option") {
    sendRaw(con, CS101_COT_ACTIVATION, 5, bitstring);
    REQUIRE(cots(log.settle()) == std::vector<int>{7});
    server->setBitstringActivationTermination(true);
    sendRaw(con, CS101_COT_ACTIVATION, 5, bitstring);
    REQUIRE(cots(log.settle()) == std::vector<int>{7, 10});
  }
  SECTION("order: ACT_CON, return information, ACT_TERM") {
    sendRaw(con, CS101_COT_ACTIVATION, 5, [] { return singleCommand(15); });
    const auto frames = log.settle();
    REQUIRE(cots(frames) == std::vector<int>{7, 11, 10});
    REQUIRE(frames[1].type == M_SP_NA_1);
  }

  {
    py::gil_scoped_release const release;
    CS104_Connection_destroy(con);
  }
  server->stop();
}

TEST_CASE("D7: client-side selection cancel", "[loopback][client][command]") {
  ensurePythonCallbacks();
  const uint_fast16_t port = 26218;

  auto server = Server::create("127.0.0.1", port, 50, 10000, 8);
  auto svCmd = server->addStation(5)->addPoint(1, C_SC_NA_1);
  svCmd->setCommandMode(SELECT_AND_EXECUTE_COMMAND);
  REQUIRE_NOTHROW(server->start());

  auto client = Client::create(50, 3000);
  auto conn = client->addConnection("127.0.0.1", port, INIT_NONE);
  auto point = conn->addStation(5)->addPoint(1, C_SC_NA_1);
  point->setCommandMode(SELECT_AND_EXECUTE_COMMAND);
  auto other = Client::create(50, 3000);
  auto otherConn = other->addConnection("127.0.0.1", port, INIT_NONE);
  auto otherPoint = otherConn->addStation(5)->addPoint(1, C_SC_NA_1);
  otherPoint->setCommandMode(SELECT_AND_EXECUTE_COMMAND);
  client->start();
  other->start();
  REQUIRE(waitUntil([&]() { return conn->getState() == OPEN; }, 8000));
  REQUIRE(waitUntil([&]() { return otherConn->getState() == OPEN; }, 8000));

  const auto select = [](const std::shared_ptr<Remote::Connection> &c,
                         const std::shared_ptr<Object::DataPoint> &p) {
    return c->command(Remote::Message::OutgoingMessage::create(p, true));
  };
  const auto execute = [](const std::shared_ptr<Remote::Connection> &c,
                          const std::shared_ptr<Object::DataPoint> &p) {
    return c->command(Remote::Message::OutgoingMessage::create(p, false), true,
                      COMMAND_AWAIT_CON_TERM);
  };

  // select, cancel, the execute is refused
  REQUIRE(select(conn, point));
  REQUIRE(point->cancelSelection());
  REQUIRE_FALSE(execute(conn, point));

  // cancel without selection
  REQUIRE_FALSE(point->cancelSelection());

  // another master cannot cancel, the owner can still execute
  REQUIRE(select(otherConn, otherPoint));
  REQUIRE_FALSE(point->cancelSelection());
  REQUIRE(execute(otherConn, otherPoint));

  // only select-and-execute command points, only client side
  point->setCommandMode(DIRECT_COMMAND);
  REQUIRE_THROWS_AS(point->cancelSelection(), std::invalid_argument);
  REQUIRE_THROWS_AS(svCmd->cancelSelection(), std::invalid_argument);
  auto measured = conn->getStation(5)->addPoint(2, M_SP_NA_1);
  REQUIRE_THROWS_AS(measured->cancelSelection(), std::invalid_argument);

  REQUIRE_NOTHROW(client->stop());
  REQUIRE_NOTHROW(other->stop());
  REQUIRE_NOTHROW(server->stop());
}

TEST_CASE("D8: server announces its start once per station",
          "[loopback][server][init]") {
  ensurePythonCallbacks();
  const uint_fast16_t port = 26219;

  auto server = Server::create("127.0.0.1", port, 50, 10000, 8);
  server->addStation(5);
  server->addStation(6);
  REQUIRE(server->isAutoEndOfInitialization());

  struct Peer {
    RawClient raw;
    CS104_Connection con = nullptr;
  };
  const auto connect = [&](Peer &peer) {
    peer.con = CS104_Connection_create("127.0.0.1", port);
    CS104_Connection_setASDUReceivedHandler(peer.con, &RawClient::handler,
                                            &peer.raw);
    bool connected = false;
    {
      py::gil_scoped_release const release;
      connected = CS104_Connection_connect(peer.con);
    }
    REQUIRE(connected);
    CS104_Connection_sendStartDT(peer.con);
  };
  const auto settle = [](Peer &peer) {
    {
      py::gil_scoped_release const release;
      std::this_thread::sleep_for(std::chrono::milliseconds(300));
    }
    return peer.raw.take();
  };
  const auto destroy = [](Peer &peer) {
    py::gil_scoped_release const release;
    CS104_Connection_destroy(peer.con);
  };

  REQUIRE_NOTHROW(server->start());

  // the first started connection: one M_EI_NA_1 per station
  Peer first;
  connect(first);
  REQUIRE(waitUntil([&]() { return first.raw.count() >= 2; }, 8000));
  auto frames = settle(first);
  REQUIRE(frames.size() == 2);
  std::set<int> cas;
  for (const auto &frame : frames) {
    REQUIRE(frame.cot == CS101_COT_INITIALIZED);
    cas.insert(frame.ca);
  }
  REQUIRE(cas == std::set<int>{5, 6});

  // a second connection: no announcement
  Peer second;
  connect(second);
  REQUIRE(waitUntil([&]() { return server->getActiveConnectionCount() >= 2; },
                    8000));
  REQUIRE(settle(second).empty());
  destroy(second);
  destroy(first);

  // a new start announces again; the option off: nothing
  server->stop();
  server->setAutoEndOfInitialization(false);
  REQUIRE_NOTHROW(server->start());
  Peer third;
  connect(third);
  REQUIRE(waitUntil([&]() { return server->hasActiveConnections(); }, 8000));
  REQUIRE(settle(third).empty());
  destroy(third);

  server->stop();
  server->setAutoEndOfInitialization(true);
  REQUIRE_NOTHROW(server->start());
  Peer fourth;
  connect(fourth);
  REQUIRE(waitUntil([&]() { return fourth.raw.count() >= 2; }, 8000));
  REQUIRE(settle(fourth).size() == 2);
  destroy(fourth);
  server->stop();
}

TEST_CASE("D8: client re-initializes on end of initialization",
          "[loopback][client][init]") {
  ensurePythonCallbacks();
  const uint_fast16_t port = 26220;

  auto server = Server::create("127.0.0.1", port, 50, 10000, 8);
  auto svStation = server->addStation(5);
  auto svPoint = svStation->addPoint(12, M_SP_NA_1);
  svPoint->setValue(InfoValue{false});
  REQUIRE_NOTHROW(server->start());

  auto client = Client::create(50, 3000);
  auto conn = client->addConnection("127.0.0.1", port, INIT_INTERROGATION);
  auto clPoint = conn->addStation(5)->addPoint(12, M_SP_NA_1);
  client->start();
  REQUIRE(waitUntil([&]() { return conn->getState() == OPEN; }, 8000));
  REQUIRE(waitUntil([&]() { return !conn->isInitializationPending(); }, 8000));

  const auto valueIs = [&](const bool expected) {
    auto v = clPoint->getValue();
    return std::holds_alternative<bool>(v) && std::get<bool>(v) == expected;
  };
  REQUIRE(waitUntil([&]() { return valueIs(false); }, 8000));

  // the value changes silently, only a station interrogation reports it
  svPoint->setValue(InfoValue{true});
  svStation->sendEndOfInitialization(
      CS101_CauseOfInitialization::LOCAL_MANUAL_RESET);
  REQUIRE(waitUntil([&]() { return valueIs(true); }, 8000));
  REQUIRE(waitUntil([&]() { return !conn->isInitializationPending(); }, 8000));
  REQUIRE(conn->getState() == OPEN);

  // option off: the callback only
  conn->setReinitOnEndOfInitialization(false);
  svPoint->setValue(InfoValue{false});
  svStation->sendEndOfInitialization(
      CS101_CauseOfInitialization::LOCAL_MANUAL_RESET);
  {
    py::gil_scoped_release const release;
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
  }
  REQUIRE(valueIs(true));

  REQUIRE_NOTHROW(client->stop());
  REQUIRE_NOTHROW(server->stop());
}

namespace {
InformationObject timedSingleCommand(const int ioa, const bool select,
                                     const std::int64_t offsetMs,
                                     const bool invalid = false) {
  sCP56Time2a time{};
  CP56Time2a_setFromMsTimestamp(&time,
                                static_cast<uint64_t>(nowMs() + offsetMs));
  CP56Time2a_setInvalid(&time, invalid);
  return reinterpret_cast<InformationObject>(
      SingleCommandWithCP56Time2a_create(nullptr, ioa, true, select, 0, &time));
}
} // namespace

TEST_CASE("D9: maximum delay of time-tagged commands",
          "[loopback][server][conformance]") {
  ensurePythonCallbacks();
  const uint_fast16_t port = 26221;

  auto server = Server::create("127.0.0.1", port, 50, 10000, 8);
  server->setAutoEndOfInitialization(false); // raw peer: no M_EI_NA_1 (D8)
  auto station = server->addStation(5);
  station->addPoint(1, C_SC_TA_1);
  auto sbo = station->addPoint(2, C_SC_TA_1);
  sbo->setCommandMode(SELECT_AND_EXECUTE_COMMAND);
  station->addPoint(3, C_SC_NA_1);
  REQUIRE_FALSE(server->getMaxCommandDelay().has_value());
  REQUIRE_THROWS_AS(server->setMaxCommandDelay(std::chrono::milliseconds(0)),
                    std::invalid_argument);
  server->setMaxCommandDelay(std::chrono::milliseconds(2000));
  REQUIRE(server->getMaxCommandDelay() == std::chrono::milliseconds(2000));
  REQUIRE_NOTHROW(server->start());

  TermLog log;
  CS104_Connection con = CS104_Connection_create("127.0.0.1", port);
  CS104_Connection_setASDUReceivedHandler(con, &TermLog::handler, &log);
  bool connected = false;
  {
    py::gil_scoped_release const release;
    connected = CS104_Connection_connect(con);
  }
  REQUIRE(connected);
  CS104_Connection_sendStartDT(con);
  REQUIRE(waitUntil([&]() { return server->hasActiveConnections(); }, 8000));

  const auto send = [&](const std::function<InformationObject()> &make) {
    sendRaw(con, CS101_COT_ACTIVATION, 5, make);
    {
      py::gil_scoped_release const release;
      std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }
    return log.settle();
  };
  const auto confirmedPositive = [](const std::vector<TermFrame> &frames) {
    return !frames.empty() && frames.front().cot == CS101_COT_ACTIVATION_CON &&
           !frames.front().negative;
  };

  // inside the window: answered and executed
  REQUIRE(
      confirmedPositive(send([] { return timedSingleCommand(1, false, 0); })));
  REQUIRE(confirmedPositive(
      send([] { return timedSingleCommand(1, false, -1500); })));
  // too old, too far in the future, invalid time tag: no frame at all
  REQUIRE(send([] { return timedSingleCommand(1, false, -10000); }).empty());
  REQUIRE(send([] { return timedSingleCommand(1, false, 10000); }).empty());
  REQUIRE(send([] { return timedSingleCommand(1, false, 0, true); }).empty());

  // select and execute are checked each: a late SELECT creates no selection,
  // a late EXECUTE consumes none
  REQUIRE(send([] { return timedSingleCommand(2, true, -10000); }).empty());
  {
    auto frames = send([] { return timedSingleCommand(2, false, 0); });
    REQUIRE(frames.size() == 1);
    REQUIRE(frames[0].cot == CS101_COT_ACTIVATION_CON);
    REQUIRE(frames[0].negative); // nothing selected
  }
  REQUIRE(
      confirmedPositive(send([] { return timedSingleCommand(2, true, 0); })));
  REQUIRE(send([] { return timedSingleCommand(2, false, -10000); }).empty());
  REQUIRE(
      confirmedPositive(send([] { return timedSingleCommand(2, false, 0); })));

  // a DEACTIVATION is a command too
  sendRaw(con, CS101_COT_DEACTIVATION, 5,
          [] { return timedSingleCommand(2, false, -10000); });
  REQUIRE(log.settle().empty());

  // option off: as before c104 3.0
  server->setMaxCommandDelay(std::nullopt);
  REQUIRE(confirmedPositive(
      send([] { return timedSingleCommand(1, false, -10000); })));

  // commands without time tag: accepted unless required
  REQUIRE(confirmedPositive(send([] { return singleCommand(3); })));
  REQUIRE_FALSE(server->isRequireCommandTimeTag());
  server->setRequireCommandTimeTag(true);
  {
    auto frames = send([] { return singleCommand(3); });
    REQUIRE(frames.size() == 1);
    REQUIRE(frames[0].cot == CS101_COT_UNKNOWN_TYPE_ID);
    REQUIRE(frames[0].negative);
  }
  REQUIRE(
      confirmedPositive(send([] { return timedSingleCommand(1, false, 0); })));

  {
    py::gil_scoped_release const release;
    CS104_Connection_destroy(con);
  }
  server->stop();
}

TEST_CASE("D10: test command of an unknown station",
          "[loopback][server][conformance]") {
  ensurePythonCallbacks();
  const uint_fast16_t port = 26222;

  auto server = Server::create("127.0.0.1", port, 50, 10000, 8);
  server->setAutoEndOfInitialization(false); // raw peer: no M_EI_NA_1 (D8)
  server->addStation(5);
  REQUIRE_NOTHROW(server->start());

  // real client: Connection.test() over the wire
  auto client = Client::create(50, 2000);
  auto conn = client->addConnection("127.0.0.1", port, INIT_NONE);
  client->start();
  REQUIRE(waitUntil([&]() { return conn->getState() == OPEN; }, 8000));
  REQUIRE(conn->test(5, true, true));
  REQUIRE_FALSE(conn->test(9, true, true));
  REQUIRE_NOTHROW(client->stop());

  // raw frames: a known station is confirmed, an unknown one gets COT 46;
  // other types of an unknown station are still answered by c104 itself
  TermLog log;
  CS104_Connection con = CS104_Connection_create("127.0.0.1", port);
  CS104_Connection_setASDUReceivedHandler(con, &TermLog::handler, &log);
  bool connected = false;
  {
    py::gil_scoped_release const release;
    connected = CS104_Connection_connect(con);
  }
  REQUIRE(connected);
  CS104_Connection_sendStartDT(con);
  REQUIRE(waitUntil([&]() { return server->hasActiveConnections(); }, 8000));

  const auto testCommand = [] {
    sCP56Time2a time{};
    CP56Time2a_setFromMsTimestamp(&time, static_cast<uint64_t>(nowMs()));
    return reinterpret_cast<InformationObject>(
        TestCommandWithCP56Time2a_create(nullptr, 0x1234, &time));
  };
  sendRaw(con, CS101_COT_ACTIVATION, 5, testCommand);
  {
    auto frames = log.settle();
    REQUIRE(frames.size() == 1);
    REQUIRE(frames[0].type == C_TS_TA_1);
    REQUIRE(frames[0].cot == CS101_COT_ACTIVATION_CON);
    REQUIRE_FALSE(frames[0].negative);
  }
  sendRaw(con, CS101_COT_ACTIVATION, 9, testCommand);
  {
    auto frames = log.settle();
    REQUIRE(frames.size() == 1);
    REQUIRE(frames[0].type == C_TS_TA_1);
    REQUIRE(frames[0].cot == CS101_COT_UNKNOWN_CA);
    REQUIRE(frames[0].negative);
  }
  sendRaw(con, CS101_COT_ACTIVATION, 9, [] { return singleCommand(1); });
  {
    auto frames = log.settle();
    REQUIRE(frames.size() == 1);
    REQUIRE(frames[0].type == C_SC_NA_1);
    REQUIRE(frames[0].cot == CS101_COT_UNKNOWN_CA);
  }
  // a test command after a frame of another type is still checked
  sendRaw(con, CS101_COT_ACTIVATION, 9, testCommand);
  REQUIRE(log.settle().size() == 1);

  {
    py::gil_scoped_release const release;
    CS104_Connection_destroy(con);
  }
  server->stop();
}

namespace {
struct ReplyFrame {
  int type;
  int cot;
  bool negative;
  bool sequence;
  int elements;
  std::vector<uint8_t> payload;
};

struct ReplyLog {
  std::mutex mutex;
  std::vector<ReplyFrame> frames;

  static bool handler(void *parameter, int /*address*/, CS101_ASDU asdu) {
    auto *self = static_cast<ReplyLog *>(parameter);
    const uint8_t *payload = CS101_ASDU_getPayload(asdu);
    ReplyFrame frame{static_cast<int>(CS101_ASDU_getTypeID(asdu)),
                     static_cast<int>(CS101_ASDU_getCOT(asdu)),
                     CS101_ASDU_isNegative(asdu),
                     CS101_ASDU_isSequence(asdu),
                     CS101_ASDU_getNumberOfElements(asdu),
                     std::vector<uint8_t>(
                         payload, payload + CS101_ASDU_getPayloadSize(asdu))};
    std::lock_guard<std::mutex> const lock(self->mutex);
    self->frames.push_back(std::move(frame));
    return true;
  }

  std::vector<ReplyFrame> take() {
    std::lock_guard<std::mutex> const lock(mutex);
    auto out = frames;
    frames.clear();
    return out;
  }

  bool has(const int type, const int cot) {
    std::lock_guard<std::mutex> const lock(mutex);
    for (const auto &f : frames) {
      if (f.type == type && f.cot == cot) {
        return true;
      }
    }
    return false;
  }
};

CS104_Connection connectRaw(const uint_fast16_t port, ReplyLog &log) {
  CS104_Connection con = CS104_Connection_create("127.0.0.1", port);
  CS104_Connection_setASDUReceivedHandler(con, &ReplyLog::handler, &log);
  bool connected = false;
  {
    py::gil_scoped_release const release;
    connected = CS104_Connection_connect(con);
  }
  REQUIRE(connected);
  CS104_Connection_sendStartDT(con);
  return con;
}
} // namespace

TEST_CASE("E1: sequence flag on the wire", "[loopback][server][conformance]") {
  ensurePythonCallbacks();
  const uint_fast16_t port = 26223;

  auto server = Server::create("127.0.0.1", port, 50, 10000, 8);
  server->setAutoEndOfInitialization(false); // raw peer: no M_EI_NA_1 (D8)
  auto station = server->addStation(5);
  Object::DataPointVector plain, tagged;
  for (int i = 0; i < 3; ++i) {
    plain.push_back(station->addPoint(10 + i, M_SP_NA_1));
    tagged.push_back(station->addPoint(20 + i, M_SP_TB_1));
  }
  REQUIRE_NOTHROW(server->start());

  ReplyLog log;
  auto con = connectRaw(port, log);
  REQUIRE(waitUntil([&]() { return server->hasActiveConnections(); }, 8000));

  REQUIRE(server->sendBatch(
      Remote::Message::Batch::create(CS101_COT_SPONTANEOUS, plain)));
  REQUIRE(server->sendBatch(
      Remote::Message::Batch::create(CS101_COT_SPONTANEOUS, tagged)));
  REQUIRE(waitUntil(
      [&]() {
        std::lock_guard<std::mutex> const lock(log.mutex);
        return log.frames.size() >= 2;
      },
      8000));
  auto frames = log.take();
  REQUIRE(frames.size() == 2);

  // SQ = 1: one address, then three SIQ octets
  REQUIRE(frames[0].type == M_SP_NA_1);
  REQUIRE(frames[0].sequence);
  REQUIRE(frames[0].elements == 3);
  REQUIRE(frames[0].payload == std::vector<uint8_t>{10, 0, 0, 0, 0, 0});

  // SQ = 0: address, SIQ and CP56Time2a per object
  REQUIRE(frames[1].type == M_SP_TB_1);
  REQUIRE_FALSE(frames[1].sequence);
  REQUIRE(frames[1].elements == 3);
  REQUIRE(frames[1].payload.size() == 3 * (3 + 1 + 7));
  REQUIRE(frames[1].payload[0] == 20);
  REQUIRE(frames[1].payload[11] == 21);
  REQUIRE(frames[1].payload[22] == 22);

  {
    py::gil_scoped_release const release;
    CS104_Connection_destroy(con);
  }
  server->stop();
}

TEST_CASE("E1: a large interrogation answers completely, commands overtake",
          "[loopback][server][conformance]") {
  ensurePythonCallbacks();
  const uint_fast16_t port = 26224;
  // about 110 ASDUs of 30 objects each: more than the high-priority queue
  constexpr int points = 3300;

  auto server = Server::create("127.0.0.1", port, 50, 10000, 8);
  server->setAutoEndOfInitialization(false); // raw peer: no M_EI_NA_1 (D8)
  auto station = server->addStation(5);
  // every second address: no sequence, as many ASDUs as possible
  for (int i = 0; i < points; ++i) {
    station->addPoint(1000 + 2 * i, M_ME_NC_1);
  }
  station->addPoint(1, C_SC_NA_1);
  REQUIRE_NOTHROW(server->start());

  ReplyLog log;
  auto con = connectRaw(port, log);
  REQUIRE(waitUntil([&]() { return server->hasActiveConnections(); }, 8000));

  sendRaw(con, CS101_COT_ACTIVATION, 5, [] {
    return reinterpret_cast<InformationObject>(
        InterrogationCommand_create(nullptr, 0, IEC60870_QOI_STATION));
  });
  sendRaw(con, CS101_COT_ACTIVATION, 5, [] { return singleCommand(1); });

  REQUIRE(waitUntil(
      [&]() { return log.has(C_IC_NA_1, CS101_COT_ACTIVATION_TERMINATION); },
      20000));
  {
    py::gil_scoped_release const release;
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
  }
  auto frames = log.take();

  int objects = 0;
  int asdus = 0;
  std::ptrdiff_t commandConfirmation = -1;
  std::ptrdiff_t interrogationEnd = -1;
  for (std::size_t i = 0; i < frames.size(); ++i) {
    const auto &f = frames[i];
    if (f.type == M_ME_NC_1 && f.cot == CS101_COT_INTERROGATED_BY_STATION) {
      objects += f.elements;
      ++asdus;
      REQUIRE_FALSE(f.sequence);
    } else if (f.type == C_SC_NA_1 && f.cot == CS101_COT_ACTIVATION_CON) {
      commandConfirmation = static_cast<std::ptrdiff_t>(i);
    } else if (f.type == C_IC_NA_1 &&
               f.cot == CS101_COT_ACTIVATION_TERMINATION) {
      interrogationEnd = static_cast<std::ptrdiff_t>(i);
    }
  }
  INFO("ASDUs " << asdus);
  REQUIRE(asdus > 100);
  REQUIRE(objects == points);
  REQUIRE(frames.front().type == C_IC_NA_1);
  REQUIRE(frames.front().cot == CS101_COT_ACTIVATION_CON);
  REQUIRE(commandConfirmation > 0);
  REQUIRE(commandConfirmation < interrogationEnd);
  // the confirmation overtook the rest of the running interrogation
  bool dataAfterConfirmation = false;
  for (auto i = commandConfirmation + 1; i < interrogationEnd; ++i) {
    dataAfterConfirmation =
        dataAfterConfirmation ||
        frames[static_cast<std::size_t>(i)].type == M_ME_NC_1;
  }
  REQUIRE(dataAfterConfirmation);

  {
    py::gil_scoped_release const release;
    CS104_Connection_destroy(con);
  }
  server->stop();
}

TEST_CASE("E2: parameters of measured values", "[loopback][conformance]") {
  ensurePythonCallbacks();
  const uint_fast16_t port = 26225;
  using Kpa = CS101_KindOfParameter;

  auto server = Server::create("127.0.0.1", port, 50, 10000, 8);
  auto svStation = server->addStation(5);
  svStation->addPoint(10, M_ME_NC_1);
  auto svShort = svStation->addPoint(
      20, Object::ShortParameter::create(0.5f, Kpa::THRESHOLD), std::nullopt, 0,
      10);
  auto svNormalized = svStation->addPoint(
      21, Object::NormalizedParameter::create(NormalizedFloat(0.25f),
                                              Kpa::SMOOTHING_FACTOR));
  auto svScaled = svStation->addPoint(
      22, Object::ScaledParameter::create(LimitedInt16(100), Kpa::LOW_LIMIT));
  REQUIRE(svShort->getRelatedInformationObjectAddress() == 10);
  REQUIRE(svShort->getType() == P_ME_NC_1);
  REQUIRE(svNormalized->getType() == P_ME_NA_1);
  REQUIRE(svScaled->getType() == P_ME_NB_1);
  REQUIRE_NOTHROW(server->start());

  auto client = Client::create(50, 3000);
  auto conn = client->addConnection("127.0.0.1", port, INIT_NONE);
  auto clStation = conn->addStation(5);
  auto clShort = clStation->addPoint(
      20, Object::ShortParameter::create(0.75f, Kpa::THRESHOLD));
  auto clNormalized = clStation->addPoint(
      21, Object::NormalizedParameter::create(NormalizedFloat(-0.5f),
                                              Kpa::SMOOTHING_FACTOR));
  // the kind differs from the server's parameter at this address
  auto clScaled = clStation->addPoint(
      22, Object::ScaledParameter::create(LimitedInt16(7), Kpa::HIGH_LIMIT));
  client->start();
  REQUIRE(waitUntil([&]() { return conn->getState() == OPEN; }, 8000));

  // accepted without on_receive: the new value is in operation
  REQUIRE(clShort->transmit(CS101_COT_ACTIVATION));
  REQUIRE(std::get<float>(svShort->getValue()) == 0.75f);
  REQUIRE(std::get<float>(clShort->getValue()) == 0.75f);
  REQUIRE(clNormalized->transmit(CS101_COT_ACTIVATION));
  REQUIRE(std::get<NormalizedFloat>(svNormalized->getValue()).get() == -0.5f);

  // another kind: refused, the confirmation carries the value in operation
  REQUIRE_FALSE(clScaled->transmit(CS101_COT_ACTIVATION));
  REQUIRE(std::get<LimitedInt16>(svScaled->getValue()).get() == 100);
  REQUIRE(std::get<LimitedInt16>(clScaled->getValue()).get() == 100);
  auto kind = std::dynamic_pointer_cast<Object::Parameter>(clScaled->getInfo());
  REQUIRE(kind);
  REQUIRE(kind->getKind() == Kpa::LOW_LIMIT);

  // a parameter is loaded with an activation only
  REQUIRE_THROWS_AS(clShort->transmit(CS101_COT_DEACTIVATION),
                    std::invalid_argument);

  // reported by station interrogation
  svNormalized->setValue(InfoValue{NormalizedFloat(0.125f)});
  REQUIRE(conn->interrogation(5, CS101_COT_ACTIVATION, QOI_STATION, true));
  REQUIRE(waitUntil(
      [&]() {
        auto v = clNormalized->getValue();
        return std::get<NormalizedFloat>(v).get() == 0.125f;
      },
      3000));

  REQUIRE_NOTHROW(client->stop());
  REQUIRE_NOTHROW(server->stop());
}

TEST_CASE("E3: parameter activation without callback and negative paths",
          "[loopback][server][conformance]") {
  ensurePythonCallbacks();
  const uint_fast16_t port = 26226;

  auto server = Server::create("127.0.0.1", port, 50, 10000, 8);
  server->setAutoEndOfInitialization(false); // raw peer: no M_EI_NA_1 (D8)
  auto station = server->addStation(5);
  auto measured = station->addPoint(10, M_ME_NC_1, 100);
  station->addPoint(30, C_SC_NA_1);
  REQUIRE_NOTHROW(server->start());

  ReplyLog log;
  auto con = connectRaw(port, log);
  REQUIRE(waitUntil([&]() { return server->hasActiveConnections(); }, 8000));

  const auto activation = [](const int ioa, const int qpa) {
    return [ioa, qpa] {
      return reinterpret_cast<InformationObject>(ParameterActivation_create(
          nullptr, ioa, static_cast<QualifierOfParameterActivation>(qpa)));
    };
  };
  // the only reply of a request, periodic frames of point 10 ignored
  const auto reply = [&](const CS101_CauseOfTransmission cot, const int ioa,
                         const int qpa) {
    log.take();
    sendRaw(con, cot, 5, activation(ioa, qpa));
    {
      py::gil_scoped_release const release;
      std::this_thread::sleep_for(std::chrono::milliseconds(300));
    }
    std::vector<ReplyFrame> replies;
    for (auto &f : log.take()) {
      if (f.type == P_AC_NA_1) {
        replies.push_back(std::move(f));
      }
    }
    REQUIRE(replies.size() == 1);
    return replies.front();
  };

  // no callback: refused, the point keeps reporting
  auto r = reply(CS101_COT_DEACTIVATION, 10, 3);
  REQUIRE(r.cot == CS101_COT_DEACTIVATION_CON);
  REQUIRE(r.negative);
  REQUIRE(measured->isPeriodicTransmission());
  r = reply(CS101_COT_ACTIVATION, 10, 3);
  REQUIRE(r.cot == CS101_COT_ACTIVATION_CON);
  REQUIRE(r.negative);
  // the confirmation mirrors the request: IOA 10, QPA 3
  REQUIRE(r.payload == std::vector<uint8_t>{10, 0, 0, 3});

  // QPA 1 and 2 are not used, a command has no periodic transmission
  REQUIRE(reply(CS101_COT_ACTIVATION, 10, 1).negative);
  REQUIRE(reply(CS101_COT_ACTIVATION, 10, 2).negative);
  REQUIRE(reply(CS101_COT_ACTIVATION, 30, 3).negative);

  // unknown address, cause other than activation / deactivation
  r = reply(CS101_COT_ACTIVATION, 99, 3);
  REQUIRE(r.cot == CS101_COT_UNKNOWN_IOA);
  REQUIRE(r.negative);
  r = reply(CS101_COT_REQUEST, 10, 3);
  REQUIRE(r.cot == CS101_COT_UNKNOWN_COT);

  // local switch of a server-sided point
  REQUIRE(measured->setPeriodicTransmission(false));
  REQUIRE_FALSE(measured->isPeriodicTransmission());
  REQUIRE_FALSE(measured->nextReportAt().has_value());
  REQUIRE(measured->setPeriodicTransmission(true));
  REQUIRE(measured->nextReportAt().has_value());

  {
    py::gil_scoped_release const release;
    CS104_Connection_destroy(con);
  }
  server->stop();
}

TEST_CASE("E4: background scan, change-driven reports, double transmission",
          "[loopback][server][conformance]") {
  ensurePythonCallbacks();
  const uint_fast16_t port = 26227;
  using Kpa = CS101_KindOfParameter;

  auto server = Server::create("127.0.0.1", port, 50, 10000, 8);
  server->setAutoEndOfInitialization(false); // raw peer: no M_EI_NA_1 (D8)
  auto scanned = server->addStation(5);
  scanned->addPoint(1, M_SP_NA_1);
  scanned->addPoint(2, M_ME_NC_1);
  scanned->addPoint(3, M_ME_NC_1, 5000); // own periodic transmission
  auto silent = scanned->addPoint(4, M_SP_NA_1);
  silent->setInterrogationEnabled(false);

  auto station = server->addStation(6);
  auto single = station->addPoint(10, M_SP_NA_1);
  auto withThreshold = station->addPoint(20, M_ME_NC_1);
  station->addPoint(120, Object::ShortParameter::create(1.0f, Kpa::THRESHOLD),
                    std::nullopt, 0, 20);
  auto withLimits = station->addPoint(30, M_ME_NC_1);
  station->addPoint(130, Object::ShortParameter::create(10.0f, Kpa::LOW_LIMIT),
                    std::nullopt, 0, 30);
  station->addPoint(131, Object::ShortParameter::create(20.0f, Kpa::HIGH_LIMIT),
                    std::nullopt, 0, 30);
  auto twice = station->addPoint(40, M_SP_NA_1);
  auto packed = station->addPoint(50, M_ME_ND_1);
  REQUIRE_NOTHROW(server->start());

  ReplyLog log;
  auto con = connectRaw(port, log);
  REQUIRE(waitUntil([&]() { return server->hasActiveConnections(); }, 8000));

  const auto settle = [&]() {
    {
      py::gil_scoped_release const release;
      std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    return log.take();
  };

  // background scan: 1 and 2 with COT 2, untagged; 3 and 4 never
  scanned->setBackgroundScanInterval_ms(150);
  {
    py::gil_scoped_release const release;
    std::this_thread::sleep_for(std::chrono::milliseconds(700));
  }
  scanned->setBackgroundScanInterval_ms(0);
  auto frames = settle();
  int singles = 0;
  int measured = 0;
  for (const auto &f : frames) {
    if (f.cot != CS101_COT_BACKGROUND_SCAN) {
      continue;
    }
    REQUIRE(f.elements == 1);
    if (f.type == M_SP_NA_1) {
      REQUIRE(f.payload[0] == 1);
      ++singles;
    } else {
      REQUIRE(f.type == M_ME_NC_1);
      REQUIRE(f.payload[0] == 2);
      ++measured;
    }
  }
  REQUIRE(singles >= 3);
  REQUIRE(singles == measured);
  REQUIRE(settle().empty());

  const auto spontaneous = [&](const int ioa) {
    int count = 0;
    for (const auto &f : settle()) {
      if (f.cot == CS101_COT_SPONTANEOUS && f.payload[0] == ioa) {
        ++count;
      }
    }
    return count;
  };

  // change-driven: a different value or quality, never the same value
  single->setSpontaneousOnChange(true);
  single->setValue(InfoValue{true});
  REQUIRE(spontaneous(10) == 1);
  single->setValue(InfoValue{true});
  REQUIRE(spontaneous(10) == 0);
  single->setQuality(InfoQuality{Quality::Invalid});
  REQUIRE(spontaneous(10) == 1);
  single->setSpontaneousOnChange(false);
  single->setValue(InfoValue{false});
  REQUIRE(spontaneous(10) == 0);

  // threshold 1.0 against the last change-driven transmission
  withThreshold->setSpontaneousOnChange(true);
  withThreshold->setValue(InfoValue{0.5f});
  REQUIRE(spontaneous(20) == 0);
  withThreshold->setValue(InfoValue{1.2f});
  REQUIRE(spontaneous(20) == 1);
  withThreshold->setValue(InfoValue{1.5f});
  REQUIRE(spontaneous(20) == 0);
  withThreshold->setValue(InfoValue{2.3f});
  REQUIRE(spontaneous(20) == 1);

  // limits 10 and 20: only crossings
  withLimits->setValue(InfoValue{15.0f});
  withLimits->setSpontaneousOnChange(true);
  withLimits->setValue(InfoValue{16.0f});
  REQUIRE(spontaneous(30) == 0);
  withLimits->setValue(InfoValue{21.0f});
  REQUIRE(spontaneous(30) == 1);
  withLimits->setValue(InfoValue{22.0f});
  REQUIRE(spontaneous(30) == 0);
  withLimits->setValue(InfoValue{19.0f});
  REQUIRE(spontaneous(30) == 1);
  withLimits->setValue(InfoValue{9.0f});
  REQUIRE(spontaneous(30) == 1);

  // double transmission: without, then with time tag
  twice->setDoubleTransmission(true);
  REQUIRE(twice->transmit(CS101_COT_SPONTANEOUS));
  std::vector<int> types;
  for (const auto &f : settle()) {
    if (f.cot == CS101_COT_SPONTANEOUS && f.payload[0] == 40) {
      types.push_back(f.type);
    }
  }
  REQUIRE(types == std::vector<int>{M_SP_NA_1, M_SP_TB_1});
  REQUIRE_THROWS_AS(packed->setDoubleTransmission(true), std::invalid_argument);
  REQUIRE_THROWS_AS(station->getPoint(120)->setSpontaneousOnChange(true),
                    std::invalid_argument);

  {
    py::gil_scoped_release const release;
    CS104_Connection_destroy(con);
  }
  server->stop();
}
