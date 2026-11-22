/**
 * Copyright 2026 Fraunhofer Institute for Applied Information Technology FIT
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
 * @file test_server.cpp
 * @brief Drive src/Server.cpp public methods + static handlers to high line
 * coverage using the mock sIPeerConnection technique (tests/mock_helpers.h)
 * plus a few real Server::start()/stop() lifecycle calls.
 */

#include <catch2/catch_test_macros.hpp>
#include <pybind11/eval.h>
#include <pybind11/pybind11.h>

#include <algorithm>
#include <chrono>
#include <future>
#include <thread>

#include "Server.h"
#include "mock_helpers.h"
#include "object/DataPoint.h"
#include "object/Station.h"
#include "remote/message/Batch.h"
#include "remote/message/IncomingMessage.h"
#include "remote/message/OutgoingMessage.h"
#include "remote/message/PointCommand.h"
#include "remote/message/PointMessage.h"
#include "types.h"

namespace py = pybind11;
using namespace Remote;

namespace {

// Register several well-typed python callbacks in the embedded interpreter
// (main.cpp holds the process-lifetime scoped_interpreter).
void ensureServerCallbacks() {
  static bool inited = false;
  if (inited)
    return;
  inited = true;
  py::exec(R"(
import c104
from datetime import datetime
def _srv_void(server: c104.Server, data: bytes) -> None:
    pass
def _srv_clock(server: c104.Server, ip: str, date_time: c104.DateTime) -> c104.ResponseState:
    return c104.ResponseState.SUCCESS
def _srv_unexpected(server: c104.Server, message: c104.IncomingMessage, cause: c104.Umc) -> None:
    pass
def _srv_connect(server: c104.Server, ip: str) -> bool:
    return True

_srv_cmd_rx_count = 0
def _srv_cmd_rx(point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage) -> c104.ResponseState:
    global _srv_cmd_rx_count
    _srv_cmd_rx_count += 1
    return c104.ResponseState.SUCCESS
)");
}

py::object getCallable(const char *name) {
  return py::module_::import("__main__").attr(name);
}

// Make an ASDU containing a single command information object.
CS101_ASDU makeCommandAsdu(sCS101_AppLayerParameters &params,
                           IEC60870_5_TypeID type, uint_fast32_t ioa,
                           uint_fast16_t ca, CS101_CauseOfTransmission cot,
                           uint_fast8_t oa, bool select, bool isTest = false,
                           bool isNegative = false) {
  CS101_ASDU asdu =
      CS101_ASDU_create(&params, false, cot, oa, ca, isTest, isNegative);
  CS101_ASDU_setTypeID(asdu, type);
  InformationObject io = nullptr;
  switch (type) {
  case IEC60870_5_TypeID::C_SC_NA_1:
    io = (InformationObject)SingleCommand_create(nullptr, (int)ioa, true,
                                                 select, 0);
    break;
  case IEC60870_5_TypeID::C_DC_NA_1:
    io = (InformationObject)DoubleCommand_create(nullptr, (int)ioa, 1, select,
                                                 0);
    break;
  case IEC60870_5_TypeID::C_RC_NA_1:
    io = (InformationObject)StepCommand_create(nullptr, (int)ioa,
                                               IEC60870_STEP_LOWER, select, 0);
    break;
  case IEC60870_5_TypeID::C_SE_NC_1:
    io = (InformationObject)SetpointCommandShort_create(nullptr, (int)ioa, 0.5f,
                                                        select, 0);
    break;
  case IEC60870_5_TypeID::C_CS_NA_1: {
    sCP56Time2a time{.encodedValue = {0, 0, 0, 0, 0, 0, 0}};
    CP56Time2a_createFromMsTimestamp(&time, 1680517666000);
    io = (InformationObject)ClockSynchronizationCommand_create(nullptr,
                                                               (int)ioa, &time);
    break;
  }
  default:
    break;
  }
  CS101_ASDU_addInformationObject(asdu, io);
  return asdu;
}

// the flag combinations a command ASDU can carry besides its cause (the only
// two protocol flags an ASDU header has, see CS101_ASDU_initializeStatic)
struct FlagCase {
  bool isTest;
  bool isNegative;
  const char *label;
};

std::vector<FlagCase> flaggedCommandCases() {
  return {{true, false, "T only"},
          {false, true, "P/N only"},
          {true, true, "T and P/N"}};
}

// number of on_receive invocations recorded by the _srv_cmd_rx python callback
int commandRxCount() {
  return py::module_::import("__main__").attr("_srv_cmd_rx_count").cast<int>();
}

} // namespace

// ---------------------------------------------------------------------------
// Getters + basic construction / destructor
// ---------------------------------------------------------------------------

TEST_CASE("Server: construction validator and simple getters",
          "[server][getters]") {
  REQUIRE_THROWS_AS(Server::create("127.0.0.1", 2404, 10), std::range_error);
  REQUIRE_THROWS_AS(Server::create("127.0.0.1", 2404, 49), std::range_error);

  auto server = Server::create("127.0.0.1", 2404, 100, 10000, 5);
  REQUIRE(server->getIP() == "127.0.0.1");
  REQUIRE(server->getPort() == 2404);
  REQUIRE(server->getTickRate_ms() == 100);
  REQUIRE(server->getMaxOpenConnections() == 5);
  REQUIRE(server->getParameters() != nullptr);
  REQUIRE(server->toString().find("104.Server") != std::string::npos);
}

TEST_CASE("Server: create with transport security", "[server][tls]") {
  auto ts = Remote::TransportSecurity::create();
  auto server = Server::create("127.0.0.1", 2405, 100, 10000, 0, ts);
  REQUIRE(server->getIP() == "127.0.0.1");
}

TEST_CASE("Server: station add/get/remove/has", "[server][stations]") {
  auto server = Server::create("127.0.0.1", 2404);
  REQUIRE(server->hasStations() == false);
  REQUIRE(server->getStations().empty());

  auto s1 = server->addStation(1);
  REQUIRE(s1 != nullptr);
  REQUIRE(server->hasStations() == true);
  REQUIRE(server->getStation(1).get() == s1.get());
  REQUIRE(server->getStation(2).get() == nullptr);
  REQUIRE(server->hasStation(1) == true);
  REQUIRE(server->hasStation(2) == false);
  REQUIRE(server->hasStation(IEC60870_GLOBAL_COMMON_ADDRESS) == true);

  // duplicate add returns nullptr
  auto dup = server->addStation(1);
  REQUIRE(dup.get() == nullptr);

  // remove existing
  REQUIRE(server->removeStation(1) == true);
  REQUIRE(server->hasStation(1) == false);
  // remove non-existing
  REQUIRE(server->removeStation(99) == false);
}

// ---------------------------------------------------------------------------
// Connection limit + callbacks setters
// ---------------------------------------------------------------------------

TEST_CASE("Server: max open connections setter", "[server][limits]") {
  auto server = Server::create("127.0.0.1", 2404);
  REQUIRE(server->getMaxOpenConnections() == 0);
  server->setMaxOpenConnections(3);
  REQUIRE(server->getMaxOpenConnections() == 3);
  // set same value -> early return (no state change)
  server->setMaxOpenConnections(3);
  REQUIRE(server->getMaxOpenConnections() == 3);
  server->setMaxOpenConnections(0);
  REQUIRE(server->getMaxOpenConnections() == 0);
}

TEST_CASE("Server: callback setters", "[server][callbacks]") {
  ensureServerCallbacks();
  auto server = Server::create("127.0.0.1", 2404);

  // valid signatures
  {
    auto cb = getCallable("_srv_void");
    REQUIRE_NOTHROW(server->setOnReceiveRawCallback(cb));
    REQUIRE_NOTHROW(server->setOnSendRawCallback(cb));
  }
  {
    auto cb = getCallable("_srv_clock");
    REQUIRE_NOTHROW(server->setOnClockSyncCallback(cb));
  }
  {
    auto cb = getCallable("_srv_unexpected");
    REQUIRE_NOTHROW(server->setOnUnexpectedMessageCallback(cb));
  }
  {
    auto cb = getCallable("_srv_connect");
    REQUIRE_NOTHROW(server->setOnConnectCallback(cb));
  }

  // bad signature -> invalid_argument; reset to none OK
  {
    auto cb = getCallable("_srv_connect");
    REQUIRE_THROWS_AS(server->setOnReceiveRawCallback(cb),
                      std::invalid_argument);
    py::object none = py::none();
    REQUIRE_NOTHROW(server->setOnReceiveRawCallback(none));
  }
}

// ---------------------------------------------------------------------------
// Raw message handling (onReceiveRaw / onSendRaw no-callback + callback)
// ---------------------------------------------------------------------------

TEST_CASE("Server: rawMessageHandler without callbacks", "[server][raw]") {
  auto server = Server::create("127.0.0.1", 2404);
  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;

  uint_fast8_t msg[8] = {0x68, 0x04, 0x07, 0x00, 0x00, 0x00, 0x00, 0x00};
  // no callbacks configured -> onReceiveRaw / onSendRaw early-out
  Server::rawMessageHandler(server->getCallbackKey(), mock, msg, 8, false);
  Server::rawMessageHandler(server->getCallbackKey(), mock, msg, 8, true);
  REQUIRE(state.sendASDU_count == 0);
}

TEST_CASE("Server: rawMessageHandler with callbacks", "[server][raw]") {
  ensureServerCallbacks();
  auto server = Server::create("127.0.0.1", 2404);
  auto cb = getCallable("_srv_void");
  server->setOnReceiveRawCallback(cb);
  server->setOnSendRawCallback(cb);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;

  uint_fast8_t msg[8] = {0x68, 0x04, 0x07, 0x00, 0x00, 0x00, 0x00, 0x00};
  Server::rawMessageHandler(server->getCallbackKey(), mock, msg, 8,
                            false); // recv
  Server::rawMessageHandler(server->getCallbackKey(), mock, msg, 8,
                            true); // send

  // callbacks are queued as tasks; give the queue a moment (best effort)
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  REQUIRE(state.sendASDU_count == 0);
}

TEST_CASE("Server: rawMessageHandler during shutdown (null instance)",
          "[server][raw]") {
  void *dangling = reinterpret_cast<void *>(0xdeadbeef);
  uint_fast8_t msg[4] = {0, 0, 0, 0};
  // No instance -> early return, no crash
  Server::rawMessageHandler(dangling, nullptr, msg, 4, false);
}

// ---------------------------------------------------------------------------
// connection events (the big branchy handler)
// ---------------------------------------------------------------------------

TEST_CASE(
    "Server: connection event handler OPENED/CLOSED/ACTIVATED/DEACTIVATED",
    "[server][events]") {
  auto server = Server::create("127.0.0.1", 2404);
  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;

  REQUIRE(server->isExistingConnection(mock) == false);
  REQUIRE(server->hasActiveConnections() == false);
  REQUIRE(server->getActiveConnectionCount() == 0);
  REQUIRE(server->hasOpenConnections() == false);
  REQUIRE(server->getOpenConnectionCount() == 0);

  // OPENED: adds to map as invalid receiver
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_CONNECTION_OPENED);
  REQUIRE(server->isExistingConnection(mock) == true);
  REQUIRE(server->getActiveConnectionCount() == 0);
  // open counts every connection, independent of STARTDT state (SECURITY M12)
  REQUIRE(server->getOpenConnectionCount() == 1);
  REQUIRE(server->hasOpenConnections() == true);

  // OPENED again (already in map, second==false) -> no downcount. lib60870
  // reused the connection object for a new peer, so one peer replaces another
  // and the open count must not grow or shrink.
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_CONNECTION_OPENED);
  REQUIRE(server->getActiveConnectionCount() == 0);
  REQUIRE(server->getOpenConnectionCount() == 1);

  // ACTIVATED: mark valid -> activeConnections++
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);
  REQUIRE(server->getActiveConnectionCount() == 1);
  REQUIRE(server->hasActiveConnections() == true);
  REQUIRE(server->getOpenConnectionCount() == 1);

  // ACTIVATED again (already active) -> no double increment
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);
  REQUIRE(server->getActiveConnectionCount() == 1);
  REQUIRE(server->getOpenConnectionCount() == 1);

  // DEACTIVATED: active -> false, decrement. The connection stays open.
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_DEACTIVATED);
  REQUIRE(server->getActiveConnectionCount() == 0);
  REQUIRE(server->getOpenConnectionCount() == 1);

  // DEACTIVATED again (second==false) -> no change
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_DEACTIVATED);
  REQUIRE(server->getActiveConnectionCount() == 0);
  REQUIRE(server->getOpenConnectionCount() == 1);

  // reopen + activate, then CLOSED removes entry + active--
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_CONNECTION_OPENED);
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);
  REQUIRE(server->getActiveConnectionCount() == 1);
  REQUIRE(server->getOpenConnectionCount() == 1);
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_CONNECTION_CLOSED);
  REQUIRE(server->isExistingConnection(mock) == false);
  REQUIRE(server->getActiveConnectionCount() == 0);
  REQUIRE(server->getOpenConnectionCount() == 0);
  REQUIRE(server->hasOpenConnections() == false);
}

TEST_CASE("Server: connection event CLOSED on active entry & unknown close",
          "[server][events]") {
  auto server = Server::create("127.0.0.1", 2404);
  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;

  // CLOSED on a connection NOT in map -> no-op, still schedules drop
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_CONNECTION_CLOSED);
  // an unmatched CLOSED event must not wrap the unsigned open counter
  REQUIRE(server->getOpenConnectionCount() == 0);

  // OPENED then CLOSED (not active at close time) -> no downcount, entry
  // removed
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_CONNECTION_OPENED);
  REQUIRE(server->getOpenConnectionCount() == 1);
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_CONNECTION_CLOSED);
  REQUIRE(server->isExistingConnection(mock) == false);
  REQUIRE(server->getOpenConnectionCount() == 0);
}

TEST_CASE("Server: connection event in shutdown (null instance)",
          "[server][events]") {
  void *dangling = reinterpret_cast<void *>(0xdeadbeef);
  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  // no instance -> early return, no crash
  Server::connectionEventHandler(dangling, mock,
                                 CS104_CON_EVENT_CONNECTION_OPENED);
  Server::connectionEventHandler(dangling, mock,
                                 CS104_CON_EVENT_CONNECTION_CLOSED);
}

TEST_CASE("Server: connectionRequestHandler null instance and default accept",
          "[server][connect]") {
  void *dangling = reinterpret_cast<void *>(0xdeadbeef);
  REQUIRE(Server::connectionRequestHandler(dangling, "127.0.0.1") == false);

  auto server = Server::create("127.0.0.1", 2404);
  // no on_connect callback -> returns true
  REQUIRE(Server::connectionRequestHandler(server->getCallbackKey(),
                                           "127.0.0.1") == true);
}

TEST_CASE("Server: connectionRequestHandler with python callback",
          "[server][connect]") {
  ensureServerCallbacks();
  auto server = Server::create("127.0.0.1", 2404);
  auto cb = getCallable("_srv_connect");
  server->setOnConnectCallback(cb);
  REQUIRE(Server::connectionRequestHandler(server->getCallbackKey(),
                                           "127.0.0.1") == true);
}

// ---------------------------------------------------------------------------
// onUnexpectedMessage (all causes)
// ---------------------------------------------------------------------------

TEST_CASE("Server: onUnexpectedMessage all causes", "[server][unexpected]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();
  CS101_ASDU asdu = CS101_ASDU_create(&params, false, CS101_COT_ACTIVATION, 0,
                                      1, false, false);
  InformationObject io = (InformationObject)SinglePointInformation_create(
      nullptr, 100, true, IEC60870_QUALITY_GOOD);
  CS101_ASDU_addInformationObject(asdu, io);
  auto message = Remote::Message::IncomingMessage::create(asdu, &params);

  server->onUnexpectedMessage(mock, message, INVALID_TYPE_ID);
  server->onUnexpectedMessage(mock, message, MISMATCHED_TYPE_ID);
  server->onUnexpectedMessage(mock, message, UNKNOWN_TYPE_ID);
  server->onUnexpectedMessage(mock, message, INVALID_COT);
  server->onUnexpectedMessage(mock, message, UNKNOWN_COT);
  server->onUnexpectedMessage(mock, message, UNKNOWN_CA);
  server->onUnexpectedMessage(mock, message, UNKNOWN_IOA);
  server->onUnexpectedMessage(mock, message, UNIMPLEMENTED_GROUP);
  server->onUnexpectedMessage(mock, message, NO_ERROR_CAUSE); // default
  REQUIRE(state.sendASDU_count >= 7); // each non-group cause triggers a send

  InformationObject_destroy(io);
  CS101_ASDU_destroy(asdu);
}

TEST_CASE("Server: onUnexpectedMessage with python callback",
          "[server][unexpected]") {
  ensureServerCallbacks();
  auto server = Server::create("127.0.0.1", 2404);
  auto cb = getCallable("_srv_unexpected");
  server->setOnUnexpectedMessageCallback(cb);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;

  sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();
  CS101_ASDU asdu = CS101_ASDU_create(&params, false, CS101_COT_ACTIVATION, 0,
                                      1, false, false);
  InformationObject io = (InformationObject)SinglePointInformation_create(
      nullptr, 100, true, IEC60870_QUALITY_GOOD);
  CS101_ASDU_addInformationObject(asdu, io);
  auto message = Remote::Message::IncomingMessage::create(asdu, &params);
  server->onUnexpectedMessage(mock, message, INVALID_COT);
  std::this_thread::sleep_for(std::chrono::milliseconds(20));

  InformationObject_destroy(io);
  CS101_ASDU_destroy(asdu);
}

// ---------------------------------------------------------------------------
// getValidMessage
// ---------------------------------------------------------------------------

TEST_CASE("Server: getValidMessage valid / invalid CA / invalid COT",
          "[server][validmsg]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();

  // valid message (CA=1 exists, command type with ACTIVATION)
  CS101_ASDU valid = makeCommandAsdu(params, IEC60870_5_TypeID::C_SC_NA_1, 11,
                                     1, CS101_COT_ACTIVATION, 5, false);
  auto vmsg = server->getValidMessage(mock, valid);
  REQUIRE(vmsg != nullptr);
  REQUIRE(vmsg->getOriginatorAddress() == 5);
  CS101_ASDU_destroy(valid);

  // unknown CA -> UNKNOWN_CA, nullptr
  CS101_ASDU badca = makeCommandAsdu(params, IEC60870_5_TypeID::C_SC_NA_1, 11,
                                     999, CS101_COT_ACTIVATION, 0, false);
  auto bmsg = server->getValidMessage(mock, badca);
  REQUIRE(bmsg.get() == nullptr);
  CS101_ASDU_destroy(badca);

  // invalid COT (unsupported combo on a monitoring type drives INVALID_COT)
  CS101_ASDU badcot = Test::makeASDU(IEC60870_5_TypeID::M_SP_NA_1, 11,
                                     CS101_COT_ACTIVATION_CON, 0, 1);
  InformationObject io = (InformationObject)SinglePointInformation_create(
      nullptr, 11, true, IEC60870_QUALITY_GOOD);
  CS101_ASDU_addInformationObject(badcot, io);
  auto cmsg = server->getValidMessage(mock, badcot);
  REQUIRE(cmsg.get() == nullptr);
  InformationObject_destroy(io);
  CS101_ASDU_destroy(badcot);
}

// ---------------------------------------------------------------------------
// start / stop / lifecycle + isRunning/hasOpenConnections
// ---------------------------------------------------------------------------

TEST_CASE("Server: start/stop lifecycle", "[server][lifecycle]") {
  auto server = Server::create("127.0.0.1", 2406, 50);
  REQUIRE(server->isRunning() == false);
  REQUIRE_NOTHROW(server->start());
  REQUIRE(server->isRunning() == true);
  // second start is a no-op (already enabled)
  REQUIRE_NOTHROW(server->start());
  REQUIRE_NOTHROW(server->stop());
  REQUIRE(server->isRunning() == false);
  // second stop is a no-op
  REQUIRE_NOTHROW(server->stop());
}

TEST_CASE("Server: open connection counts without clients",
          "[server][counts]") {
  auto server = Server::create("127.0.0.1", 2407, 50);
  REQUIRE(server->hasOpenConnections() == false);
  REQUIRE(server->getOpenConnectionCount() == 0);
  server->start();
  REQUIRE_NOTHROW(server->hasOpenConnections());
  REQUIRE(server->getOpenConnectionCount() == 0);

  // an event-maintained count survives stop/start cycles: open a peer through
  // the handler, then stop the server, which must reset both counters
  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_CONNECTION_OPENED);
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);
  REQUIRE(server->getOpenConnectionCount() == 1);
  REQUIRE(server->getActiveConnectionCount() == 1);

  server->stop();
  REQUIRE(server->getOpenConnectionCount() == 0);
  REQUIRE(server->getActiveConnectionCount() == 0);
  REQUIRE(server->hasOpenConnections() == false);

  // restart and reuse: the counts start from zero again
  REQUIRE_NOTHROW(server->start());
  REQUIRE(server->getOpenConnectionCount() == 0);
  REQUIRE(server->getActiveConnectionCount() == 0);
  REQUIRE_NOTHROW(server->stop());
}

// ---------------------------------------------------------------------------
// send / transmit / sendBatch
// ---------------------------------------------------------------------------

TEST_CASE("Server: send not enabled returns false", "[server][send]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);
  auto point = station->addPoint(11, IEC60870_5_TypeID::M_SP_NA_1);

  auto message = Remote::Message::PointMessage::create(point);
  // not enabled -> false
  REQUIRE(server->send(message) == false);
}

TEST_CASE("Server: transmit monitoring + control + high-priority send",
          "[server][send]") {
  auto server = Server::create("127.0.0.1", 2408, 50);
  auto station = server->addStation(1);
  auto mpoint = station->addPoint(11, IEC60870_5_TypeID::M_ME_NC_1);
  auto cpoint = station->addPoint(12, IEC60870_5_TypeID::C_SC_NA_1);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;

  server->start();
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);
  REQUIRE(server->hasActiveConnections() == true);

  // transmit monitoring point -> PointMessage, low-priority enqueue
  REQUIRE(server->transmit(mpoint, CS101_COT_SPONTANEOUS, 7) == true);
  // transmit control point -> PointCommand, low-priority enqueue
  REQUIRE(server->transmit(cpoint, CS101_COT_ACTIVATION_CON, 7) == true);

  // send high priority via mock connection (non-periodic, non-spontaneous)
  {
    auto msg = Remote::Message::PointMessage::create(mpoint);
    msg->setCauseOfTransmission(CS101_COT_REQUEST);
    REQUIRE(server->send(msg, mock) == true);
    REQUIRE(state.sendASDU_count == 1);
  }

  server->stop();
  // after stop -> enabled false, send returns false
  auto msg2 = Remote::Message::PointMessage::create(mpoint);
  REQUIRE(server->send(msg2) == false);
  REQUIRE(server->send(msg2, mock) == false);
}

TEST_CASE("Server: sendBatch branches", "[server][send]") {
  auto server = Server::create("127.0.0.1", 2409, 50);
  auto station = server->addStation(1);
  auto p1 = station->addPoint(11, IEC60870_5_TypeID::M_ME_NC_1);
  auto p2 = station->addPoint(12, IEC60870_5_TypeID::M_ME_NC_1);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;

  // not enabled -> false
  auto batch = Remote::Message::Batch::create(CS101_COT_SPONTANEOUS);
  batch->addPoint(p1);
  REQUIRE(server->sendBatch(batch) == false);

  server->start();
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  // empty batch -> false (after enabled+active)
  auto empty = Remote::Message::Batch::create(CS101_COT_SPONTANEOUS);
  REQUIRE(server->sendBatch(empty) == false);

  // valid batch, low priority (connection null)
  auto b1 = Remote::Message::Batch::create(CS101_COT_SPONTANEOUS);
  b1->addPoint(p1);
  b1->addPoint(p2);
  REQUIRE(server->sendBatch(b1) == true);

  // valid batch, high priority to mock connection, PERIODIC ->
  // onBeforeAutoTransmit
  auto b2 = Remote::Message::Batch::create(CS101_COT_PERIODIC);
  b2->addPoint(p1);
  REQUIRE(server->sendBatch(b2, mock) == true);

  // non-periodic to mock -> onBeforeRead + high priority send
  auto b3 = Remote::Message::Batch::create(CS101_COT_REQUEST);
  b3->addPoint(p1);
  REQUIRE(server->sendBatch(b3, mock) == true);
  REQUIRE(state.sendASDU_count >= 1);

  server->stop();
}

// ---------------------------------------------------------------------------
// activation confirmation / termination
// ---------------------------------------------------------------------------

TEST_CASE("Server: sendActivationConfirmation / Termination",
          "[server][activation]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);
  auto station2 = server->addStation(2);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;

  sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();

  // not an existing connection -> early return
  CS101_ASDU a = Test::makeASDU(IEC60870_5_TypeID::C_SC_NA_1, 11,
                                CS101_COT_ACTIVATION, 0, 1);
  server->sendActivationConfirmation(mock, a);
  REQUIRE(state.sendASDU_count == 0);
  CS101_ASDU_destroy(a);

  // make connection existing
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  // non-global CA -> single send
  CS101_ASDU b = Test::makeASDU(IEC60870_5_TypeID::C_SC_NA_1, 11,
                                CS101_COT_ACTIVATION, 0, 1);
  server->sendActivationConfirmation(mock, b);
  REQUIRE(state.sendASDU_count == 1);
  CS101_ASDU_destroy(b);

  // global CA -> send to all stations
  CS101_ASDU g =
      Test::makeASDU(IEC60870_5_TypeID::C_SC_NA_1, 11, CS101_COT_ACTIVATION, 0,
                     IEC60870_GLOBAL_COMMON_ADDRESS);
  server->sendActivationConfirmation(mock, g);
  REQUIRE(state.sendASDU_count == 3);
  CS101_ASDU_destroy(g);

  // termination non-global
  CS101_ASDU t = Test::makeASDU(IEC60870_5_TypeID::C_SC_NA_1, 11,
                                CS101_COT_ACTIVATION, 0, 1);
  server->sendActivationTermination(mock, t);
  REQUIRE(state.sendASDU_count == 4);
  CS101_ASDU_destroy(t);

  // termination global
  CS101_ASDU tg =
      Test::makeASDU(IEC60870_5_TypeID::C_SC_NA_1, 11, CS101_COT_ACTIVATION, 0,
                     IEC60870_GLOBAL_COMMON_ADDRESS);
  server->sendActivationTermination(mock, tg);
  REQUIRE(state.sendASDU_count == 6);

  // termination on a non-existing connection -> nothing is sent
  Test::MockPeerState state2;
  sIPeerConnection peer2 = Test::makeMockPeer(state2);
  IMasterConnection mock2 = &peer2;
  server->sendActivationTermination(mock2, tg);
  REQUIRE(state2.sendASDU_count == 0);
  CS101_ASDU_destroy(tg);
}

// ---------------------------------------------------------------------------
// sendEndOfInitialization / sendPeriodicInventory
// ---------------------------------------------------------------------------

TEST_CASE("Server: sendEndOfInitialization", "[server][eoi]") {
  auto server = Server::create("127.0.0.1", 2410, 50);
  server->start();
  REQUIRE_NOTHROW(server->sendEndOfInitialization(
      1, CS101_CauseOfInitialization::LOCAL_POWER_ON));
  server->stop();
}

TEST_CASE("Server: sendPeriodicInventory no-conn / disabled", "[server][inv]") {
  auto server = Server::create("127.0.0.1", 2411, 50);
  auto station = server->addStation(1);
  auto p = station->addPoint(11, IEC60870_5_TypeID::M_ME_NC_1);

  // not enabled -> early return
  server->sendPeriodicInventory();

  server->start();
  // enabled but no active connections -> early return
  server->sendPeriodicInventory();
  server->stop();
}

TEST_CASE("Server: sendPeriodicInventory fills batch",
          "[server][inv][!mayfail]") {
  auto server = Server::create("127.0.0.1", 2412, 50);
  auto station = server->addStation(1);
  auto p = station->addPoint(11, IEC60870_5_TypeID::M_ME_NC_1);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;

  server->start();
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);
  // timing sensitive: periodic may or may not be due yet
  server->sendPeriodicInventory();
  server->sendPeriodicInventory();
  server->stop();
}

// ---------------------------------------------------------------------------
// interrogationHandler
// ---------------------------------------------------------------------------

TEST_CASE("Server: interrogationHandler null instance + non-station group",
          "[server][interrogation]") {
  void *dangling = reinterpret_cast<void *>(0xdeadbeef);
  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();
  CS101_ASDU asdu = Test::makeASDU(IEC60870_5_TypeID::M_SP_NA_1, 11,
                                   CS101_COT_ACTIVATION, 0, 1);
  REQUIRE(Server::interrogationHandler(dangling, mock, asdu,
                                       IEC60870_QOI_STATION) == false);
  CS101_ASDU_destroy(asdu);
}

TEST_CASE("Server: interrogationHandler STATION group with points",
          "[server][interrogation]") {
  auto server = Server::create("127.0.0.1", 2413, 50);
  auto station = server->addStation(1);
  for (int i = 0; i < 5; i++) {
    station->addPoint(100 + i, IEC60870_5_TypeID::M_ME_NC_1);
  }

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();
  CS101_ASDU asdu = Test::makeASDU(IEC60870_5_TypeID::C_IC_NA_1, 11,
                                   CS101_COT_ACTIVATION, 123, 1);
  InformationObject io = (InformationObject)InterrogationCommand_create(
      nullptr, 11, IEC60870_QOI_STATION);
  CS101_ASDU_addInformationObject(asdu, io);
  REQUIRE(Server::interrogationHandler(server->getCallbackKey(), mock, asdu,
                                       IEC60870_QOI_STATION) == true);
  REQUIRE(state.sendASDU_count >= 1);
  CS101_ASDU_destroy(asdu);
}

TEST_CASE("Server: interrogationHandler special (non-station) group",
          "[server][interrogation]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);
  station->addPoint(11, IEC60870_5_TypeID::M_ME_NC_1);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();
  CS101_ASDU asdu = Test::makeASDU(IEC60870_5_TypeID::C_IC_NA_1, 11,
                                   CS101_COT_ACTIVATION, 0, 1);
  InformationObject io = (InformationObject)InterrogationCommand_create(
      nullptr, 11, IEC60870_QOI_STATION);
  CS101_ASDU_addInformationObject(asdu, io);
  // group 1 -> negative confirmation + UNIMPLEMENTED_GROUP
  REQUIRE(Server::interrogationHandler(server->getCallbackKey(), mock, asdu,
                                       IEC60870_QOI_GROUP_1) == true);
  REQUIRE(state.sendASDU_count >= 1);
  CS101_ASDU_destroy(asdu);
}

// ---------------------------------------------------------------------------
// counterInterrogationHandler
// ---------------------------------------------------------------------------

TEST_CASE("Server: counterInterrogationHandler branches", "[server][counter]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);
  station->addPoint(11, IEC60870_5_TypeID::M_IT_NA_1); // binary counter

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();

  // null instance -> false
  CS101_ASDU a = Test::makeASDU(IEC60870_5_TypeID::C_CI_NA_1, 11,
                                CS101_COT_ACTIVATION, 0, 1);
  void *dangling = reinterpret_cast<void *>(0xdeadbeef);
  REQUIRE(Server::counterInterrogationHandler(dangling, mock, a, 0) == false);
  CS101_ASDU_destroy(a);

  // GENERAL request (qcc rqt=GENERAL, frz=READ) -> confirm + batch + term
  CS101_ASDU b = Test::makeASDU(IEC60870_5_TypeID::C_CI_NA_1, 11,
                                CS101_COT_ACTIVATION, 3, 1);
  InformationObject io = (InformationObject)CounterInterrogationCommand_create(
      nullptr, 11, IEC60870_QCC_RQT_GENERAL);
  CS101_ASDU_addInformationObject(b, io);
  REQUIRE(Server::counterInterrogationHandler(server->getCallbackKey(), mock, b,
                                              IEC60870_QCC_RQT_GENERAL) ==
          true);
  REQUIRE(state.sendASDU_count >= 1);
  CS101_ASDU_destroy(b);
}

TEST_CASE("Server: counterInterrogationHandler unsupported group",
          "[server][counter]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);
  station->addPoint(11, IEC60870_5_TypeID::M_IT_NA_1);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();
  // rqt=group1 (1), frz=READ(0) -> NOT GENERAL && frz==READ -> unsupported
  CS101_ASDU asdu = Test::makeASDU(IEC60870_5_TypeID::C_CI_NA_1, 11,
                                   CS101_COT_ACTIVATION, 0, 1);
  InformationObject io =
      (InformationObject)CounterInterrogationCommand_create(nullptr, 11, 1);
  CS101_ASDU_addInformationObject(asdu, io);
  uint8_t qcc = 1; // RQT_GROUP_1
  REQUIRE(Server::counterInterrogationHandler(server->getCallbackKey(), mock,
                                              asdu, qcc) == true);
  REQUIRE(state.sendASDU_count >= 1);
  CS101_ASDU_destroy(asdu);
}

// ---------------------------------------------------------------------------
// readHandler
// ---------------------------------------------------------------------------

TEST_CASE("Server: readHandler read allowed monitoring point",
          "[server][read]") {
  auto server = Server::create("127.0.0.1", 2414, 50);
  auto station = server->addStation(1);
  auto p = station->addPoint(11, IEC60870_5_TypeID::M_ME_NC_1);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  server->start();
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();
  CS101_ASDU asdu =
      Test::makeASDU(IEC60870_5_TypeID::M_SP_NA_1, 11, CS101_COT_REQUEST, 4, 1);
  REQUIRE(Server::readHandler(server->getCallbackKey(), mock, asdu, 11) ==
          true);
  CS101_ASDU_destroy(asdu);

  server->stop();
}

TEST_CASE(
    "Server: readHandler null instance + unsupported type + unknown ioa/ca",
    "[server][read]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);
  station->addPoint(11,
                    IEC60870_5_TypeID::M_IT_NA_1); // counter read not allowed

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();

  // null instance -> false
  CS101_ASDU a =
      Test::makeASDU(IEC60870_5_TypeID::M_SP_NA_1, 11, CS101_COT_REQUEST, 0, 1);
  void *dangling = reinterpret_cast<void *>(0xdeadbeef);
  REQUIRE(Server::readHandler(dangling, mock, a, 11) == false);
  CS101_ASDU_destroy(a);

  // M_IT_NA_1 type (binary counter) -> INVALID_TYPE_ID (read not allowed)
  CS101_ASDU b =
      Test::makeASDU(IEC60870_5_TypeID::M_IT_NA_1, 11, CS101_COT_REQUEST, 0, 1);
  BinaryCounterReading bcr =
      BinaryCounterReading_create(nullptr, 0, 0, false, false, false);
  InformationObject io =
      (InformationObject)IntegratedTotals_create(nullptr, 11, bcr);
  CS101_ASDU_addInformationObject(b, io);
  REQUIRE(Server::readHandler(server->getCallbackKey(), mock, b, 11) == true);
  InformationObject_destroy(io);
  BinaryCounterReading_destroy(bcr);
  CS101_ASDU_destroy(b);

  // unknown IOA -> UNKNOWN_IOA
  CS101_ASDU c = Test::makeASDU(IEC60870_5_TypeID::M_SP_NA_1, 999,
                                CS101_COT_REQUEST, 0, 1);
  InformationObject io2 = (InformationObject)SinglePointInformation_create(
      nullptr, 999, true, IEC60870_QUALITY_GOOD);
  CS101_ASDU_addInformationObject(c, io2);
  REQUIRE(Server::readHandler(server->getCallbackKey(), mock, c, 999) == true);
  InformationObject_destroy(io2);
  CS101_ASDU_destroy(c);

  // unknown CA -> UNKNOWN_CA
  CS101_ASDU d = Test::makeASDU(IEC60870_5_TypeID::M_SP_NA_1, 11,
                                CS101_COT_REQUEST, 0, 999);
  InformationObject io3 = (InformationObject)SinglePointInformation_create(
      nullptr, 11, true, IEC60870_QUALITY_GOOD);
  CS101_ASDU_addInformationObject(d, io3);
  REQUIRE(Server::readHandler(server->getCallbackKey(), mock, d, 11) == true);
  InformationObject_destroy(io3);
  CS101_ASDU_destroy(d);
}

// ---------------------------------------------------------------------------
// asduHandler - clock sync, commands, select/execute, errors
// ---------------------------------------------------------------------------

TEST_CASE("Server: asduHandler null instance", "[server][asdu]") {
  void *dangling = reinterpret_cast<void *>(0xdeadbeef);
  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();
  CS101_ASDU asdu = Test::makeASDU(IEC60870_5_TypeID::C_SC_NA_1, 11,
                                   CS101_COT_ACTIVATION, 0, 1);
  REQUIRE(Server::asduHandler(dangling, mock, asdu) == false);
  CS101_ASDU_destroy(asdu);
}

TEST_CASE("Server: asduHandler clock sync (C_CS_NA_1)", "[server][asdu]") {
  ensureServerCallbacks();
  auto server = Server::create("127.0.0.1", 2415, 50);
  auto station = server->addStation(1);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();
  CS101_ASDU asdu = makeCommandAsdu(params, IEC60870_5_TypeID::C_CS_NA_1, 1, 1,
                                    CS101_COT_ACTIVATION, 0, false);
  REQUIRE(Server::asduHandler(server->getCallbackKey(), mock, asdu) == true);
  CS101_ASDU_destroy(asdu);
}

TEST_CASE("Server: asduHandler direct command execute success",
          "[server][asdu]") {
  auto server = Server::create("127.0.0.1", 2416, 50);
  auto station = server->addStation(1);
  auto point = station->addPoint(11, IEC60870_5_TypeID::C_SC_NA_1);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();
  // execute command (select=false) on DIRECT point -> success
  CS101_ASDU asdu = makeCommandAsdu(params, IEC60870_5_TypeID::C_SC_NA_1, 11, 1,
                                    CS101_COT_ACTIVATION, 3, false);
  REQUIRE(Server::asduHandler(server->getCallbackKey(), mock, asdu) == true);
  REQUIRE(state.sendASDU_count >= 1);
  CS101_ASDU_destroy(asdu);
}

TEST_CASE("Server: asduHandler select in DIRECT mode -> failure",
          "[server][asdu]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);
  auto point = station->addPoint(11, IEC60870_5_TypeID::C_SC_NA_1); // DIRECT

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();
  // select command on DIRECT point -> failure (negative confirmation sent)
  CS101_ASDU asdu = makeCommandAsdu(params, IEC60870_5_TypeID::C_SC_NA_1, 11, 1,
                                    CS101_COT_ACTIVATION, 3, true);
  REQUIRE(Server::asduHandler(server->getCallbackKey(), mock, asdu) == true);
  REQUIRE(state.sendASDU_count >= 1);
  CS101_ASDU_destroy(asdu);
}

TEST_CASE("Server: asduHandler select-and-execute select + execute",
          "[server][asdu]") {
  auto server = Server::create("127.0.0.1", 2417, 50);
  auto station = server->addStation(1);
  auto point = station->addPoint(11, IEC60870_5_TypeID::C_SC_NA_1);
  point->setCommandMode(SELECT_AND_EXECUTE_COMMAND);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();

  // select command on S&E point -> SUCCESS -> getSelector reflects selection
  CS101_ASDU s = makeCommandAsdu(params, IEC60870_5_TypeID::C_SC_NA_1, 11, 1,
                                 CS101_COT_ACTIVATION, 9, true);
  REQUIRE(Server::asduHandler(server->getCallbackKey(), mock, s) == true);
  REQUIRE(server->getSelector(1, 11).has_value() == true);
  REQUIRE(server->getSelector(1, 11).value() == 9);
  CS101_ASDU_destroy(s);

  // execute command on S&E point (selected) -> success
  CS101_ASDU e = makeCommandAsdu(params, IEC60870_5_TypeID::C_SC_NA_1, 11, 1,
                                 CS101_COT_ACTIVATION, 9, false);
  REQUIRE(Server::asduHandler(server->getCallbackKey(), mock, e) == true);
  CS101_ASDU_destroy(e);
}

TEST_CASE("Server: asduHandler S&E execute without selection -> failure",
          "[server][asdu]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);
  auto point = station->addPoint(11, IEC60870_5_TypeID::C_DC_NA_1);
  point->setCommandMode(SELECT_AND_EXECUTE_COMMAND);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();
  // execute without prior selection -> FAILURE
  CS101_ASDU asdu = makeCommandAsdu(params, IEC60870_5_TypeID::C_DC_NA_1, 11, 1,
                                    CS101_COT_ACTIVATION, 3, false);
  REQUIRE(Server::asduHandler(server->getCallbackKey(), mock, asdu) == true);
  CS101_ASDU_destroy(asdu);
}

TEST_CASE("Server: asduHandler mismatched type / unknown ioa / unknown ca / "
          "monitoring",
          "[server][asdu]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);
  auto point = station->addPoint(11, IEC60870_5_TypeID::C_SC_NA_1);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();

  // mismatched type: point type C_SC_NA_1(45), message type C_DC_NA_1(46)
  CS101_ASDU m = makeCommandAsdu(params, IEC60870_5_TypeID::C_DC_NA_1, 11, 1,
                                 CS101_COT_ACTIVATION, 0, false);
  REQUIRE(Server::asduHandler(server->getCallbackKey(), mock, m) == true);
  CS101_ASDU_destroy(m);

  // unknown IOA (no point at 999)
  CS101_ASDU u = makeCommandAsdu(params, IEC60870_5_TypeID::C_SC_NA_1, 999, 1,
                                 CS101_COT_ACTIVATION, 0, false);
  REQUIRE(Server::asduHandler(server->getCallbackKey(), mock, u) == true);
  CS101_ASDU_destroy(u);

  // unknown CA (no station 999)
  CS101_ASDU c = makeCommandAsdu(params, IEC60870_5_TypeID::C_SC_NA_1, 11, 999,
                                 CS101_COT_ACTIVATION, 0, false);
  REQUIRE(Server::asduHandler(server->getCallbackKey(), mock, c) == true);
  CS101_ASDU_destroy(c);

  // monitoring message type (not a command) -> INVALID_TYPE_ID
  CS101_ASDU mo = Test::makeASDU(IEC60870_5_TypeID::M_SP_NA_1, 11,
                                 CS101_COT_SPONTANEOUS, 0, 1);
  InformationObject io = (InformationObject)SinglePointInformation_create(
      nullptr, 11, true, IEC60870_QUALITY_GOOD);
  CS101_ASDU_addInformationObject(mo, io);
  REQUIRE(Server::asduHandler(server->getCallbackKey(), mock, mo) == true);
  InformationObject_destroy(io);
  CS101_ASDU_destroy(mo);
}

TEST_CASE("Server: asduHandler related auto return path", "[server][asdu]") {
  auto server = Server::create("127.0.0.1", 2418, 50);
  auto station = server->addStation(1);
  auto cmd = station->addPoint(11, IEC60870_5_TypeID::C_SC_NA_1);
  auto rel = station->addPoint(12, IEC60870_5_TypeID::M_SP_NA_1);
  cmd->setRelatedInformationObjectAddress(12);
  cmd->setRelatedInformationObjectAutoReturn(true);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();
  CS101_ASDU asdu = makeCommandAsdu(params, IEC60870_5_TypeID::C_SC_NA_1, 11, 1,
                                    CS101_COT_ACTIVATION, 3, false);
  REQUIRE(Server::asduHandler(server->getCallbackKey(), mock, asdu) == true);
  CS101_ASDU_destroy(asdu);
}

// ---------------------------------------------------------------------------
// command COT gating (SECURITY.md M11)
// ---------------------------------------------------------------------------

TEST_CASE("Server: asduHandler dispatches only ACTIVATION commands",
          "[server][asdu][security]") {
  // every COT that IncomingMessage accepts for a command ASDU: 6..10 and
  // 44..47. Only ACTIVATION may reach select()/execute(); DEACTIVATION may
  // only cancel a selection, and these points are in DIRECT command mode, so
  // they have none.
  const std::vector<CS101_CauseOfTransmission> causes = {
      CS101_COT_ACTIVATION,             // 6 -> the only accepted cause
      CS101_COT_ACTIVATION_CON,         // 7 -> reflected confirmation
      CS101_COT_DEACTIVATION,           // 8 -> cancel only, see SEC-04
      CS101_COT_DEACTIVATION_CON,       // 9
      CS101_COT_ACTIVATION_TERMINATION, // 10 -> reflected confirmation
      CS101_COT_UNKNOWN_TYPE_ID,        // 44
      CS101_COT_UNKNOWN_COT,            // 45
      CS101_COT_UNKNOWN_CA,             // 46
      CS101_COT_UNKNOWN_IOA};           // 47

  // the ASDU keeps a pointer to the parameters, see Test::makeASDU
  static sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();

  auto server = Server::create("127.0.0.1", 2499);
  auto station = server->addStation(1);

  // one point per cause: every point starts at false and is never reset, so a
  // rejected cause cannot be hidden by a preceding one. DIRECT command mode
  // (the default) means no selection is involved, so every observable change of
  // the point comes from execute()
  std::vector<std::shared_ptr<Object::DataPoint>> points;
  for (std::size_t i = 0; i < causes.size(); i++) {
    points.push_back(station->addPoint(11 + i, IEC60870_5_TypeID::C_SC_NA_1));
  }

  for (std::size_t i = 0; i < causes.size(); i++) {
    const auto cot = causes[i];
    const auto point = points[i];
    const auto ioa = 11 + i;
    CAPTURE(static_cast<int>(cot));

    // a fresh peer per cause, so one rejected cause cannot influence another
    Test::MockPeerState state;
    sIPeerConnection peer = Test::makeMockPeer(state);
    IMasterConnection mock = &peer;
    Server::connectionEventHandler(server->getCallbackKey(), mock,
                                   CS104_CON_EVENT_ACTIVATED);

    // on=true, select=false: executing the command raises the point value
    CS101_ASDU asdu = makeCommandAsdu(params, IEC60870_5_TypeID::C_SC_NA_1, ioa,
                                      1, cot, 0, false);
    REQUIRE(Server::asduHandler(server->getCallbackKey(), mock, asdu) == true);
    CS101_ASDU_destroy(asdu);

    if (cot == CS101_COT_ACTIVATION) {
      // executed and confirmed with a positive ACT_CON
      REQUIRE(std::get<bool>(point->getValue()) == true);
      REQUIRE(state.sendASDU_count == 1);
      REQUIRE(state.cot.back() == CS101_COT_ACTIVATION_CON);
      REQUIRE(state.negative.back() == false);
    } else if (cot == CS101_COT_DEACTIVATION) {
      // a cancel request never selects or executes; DIRECT mode has no
      // selection, so the single answer is a negative DEACT_CON and no
      // activation termination is queued
      REQUIRE(std::get<bool>(point->getValue()) == false);
      REQUIRE(server->getSelector(1, ioa).has_value() == false);
      REQUIRE(state.sendASDU_count == 1);
      REQUIRE(state.cot.back() == CS101_COT_DEACTIVATION_CON);
      REQUIRE(state.negative.back() == true);
      REQUIRE(state.sendACT_TERM_count == 0);
    } else {
      // rejected: value untouched, exactly one negative UNKNOWN_COT reply and
      // no confirmation reflected back to the peer
      REQUIRE(std::get<bool>(point->getValue()) == false);
      REQUIRE(server->getSelector(1, ioa).has_value() == false);
      REQUIRE(state.sendASDU_count == 1);
      REQUIRE(state.cot.back() == CS101_COT_UNKNOWN_COT);
      REQUIRE(state.negative.back() == true);
      REQUIRE(state.sendACT_TERM_count == 0);
    }
  }
}

TEST_CASE("Server: asduHandler rejects T and P/N flagged commands",
          "[server][asdu][security]") {
  // a command carrying the test bit (T) or the P/N bit is not an executable
  // request: it must never reach select()/execute(), never run the point's
  // on_receive callback and never change the point. The single answer is a
  // negative UNKNOWN_COT echo, no confirmation is reflected.
  const auto cases = flaggedCommandCases();

  // the ASDU keeps a pointer to the parameters, see Test::makeASDU
  static sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();

  ensureServerCallbacks();
  auto server = Server::create("127.0.0.1", 2496);
  auto station = server->addStation(1);

  // one point per flag combination: every point starts and stays false, so a
  // rejected command cannot be hidden by a preceding one
  std::vector<std::shared_ptr<Object::DataPoint>> points;
  for (std::size_t i = 0; i < cases.size(); i++) {
    auto point = station->addPoint(11 + i, IEC60870_5_TypeID::C_SC_NA_1);
    auto cb = getCallable("_srv_cmd_rx");
    point->setOnReceiveCallback(cb);
    points.push_back(point);
  }
  REQUIRE(commandRxCount() == 0);

  for (std::size_t i = 0; i < cases.size(); i++) {
    const auto &flags = cases[i];
    const auto ioa = 11 + i;
    CAPTURE(flags.label);

    // a fresh peer per case, so one rejected command cannot influence another
    Test::MockPeerState state;
    sIPeerConnection peer = Test::makeMockPeer(state);
    IMasterConnection mock = &peer;
    Server::connectionEventHandler(server->getCallbackKey(), mock,
                                   CS104_CON_EVENT_ACTIVATED);

    // on=true, select=false, ACTIVATION: executing it would raise the value
    CS101_ASDU asdu = makeCommandAsdu(params, IEC60870_5_TypeID::C_SC_NA_1, ioa,
                                      1, CS101_COT_ACTIVATION, 0, false,
                                      flags.isTest, flags.isNegative);
    REQUIRE(Server::asduHandler(server->getCallbackKey(), mock, asdu) == true);
    CS101_ASDU_destroy(asdu);

    REQUIRE(std::get<bool>(points[i]->getValue()) == false);
    REQUIRE(server->getSelector(1, ioa).has_value() == false);
    REQUIRE(commandRxCount() == 0);
    REQUIRE(state.sendASDU_count == 1);
    REQUIRE(state.cot.back() == CS101_COT_UNKNOWN_COT);
    REQUIRE(state.negative.back() == true);
    REQUIRE(state.sendACT_TERM_count == 0);
  }
}

TEST_CASE("Server: flagged DEACTIVATION does not cancel a selection",
          "[server][asdu][security]") {
  // the same gate covers a cancel request: a flagged DEACTIVATION must not
  // reach cancelSelection(), so the requester's own selection survives and no
  // DEACT_CON is sent
  const auto cases = flaggedCommandCases();

  // the ASDU keeps a pointer to the parameters, see Test::makeASDU
  static sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();

  auto server = Server::create("127.0.0.1", 2495);
  auto station = server->addStation(1);
  auto point = station->addPoint(11, IEC60870_5_TypeID::C_SC_NA_1);
  point->setCommandMode(SELECT_AND_EXECUTE_COMMAND);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  // a normal selection, originator address 1
  CS101_ASDU sel = makeCommandAsdu(params, IEC60870_5_TypeID::C_SC_NA_1, 11, 1,
                                   CS101_COT_ACTIVATION, 1, true);
  REQUIRE(Server::asduHandler(server->getCallbackKey(), mock, sel) == true);
  CS101_ASDU_destroy(sel);
  REQUIRE(server->getSelector(1, 11).has_value() == true);

  const auto sent = state.sendASDU_count;

  for (std::size_t i = 0; i < cases.size(); i++) {
    const auto &flags = cases[i];
    CAPTURE(flags.label);

    CS101_ASDU deact = makeCommandAsdu(params, IEC60870_5_TypeID::C_SC_NA_1, 11,
                                       1, CS101_COT_DEACTIVATION, 1, false,
                                       flags.isTest, flags.isNegative);
    REQUIRE(Server::asduHandler(server->getCallbackKey(), mock, deact) == true);
    CS101_ASDU_destroy(deact);

    REQUIRE(server->getSelector(1, 11).has_value() == true);
    REQUIRE(state.cot.back() == CS101_COT_UNKNOWN_COT);
    REQUIRE(state.negative.back() == true);
  }

  REQUIRE(state.sendASDU_count == sent + 3);
  REQUIRE(state.sendACT_TERM_count == 0);
  REQUIRE(std::get<bool>(point->getValue()) == false);
}

TEST_CASE("Server: asduHandler DEACTIVATION cancels the requester's selection",
          "[server][asdu][security]") {
  // the ASDU keeps a pointer to the parameters, see Test::makeASDU
  static sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();

  auto server = Server::create("127.0.0.1", 2498);
  auto station = server->addStation(1);
  auto point = station->addPoint(11, IEC60870_5_TypeID::C_SC_NA_1);
  point->setCommandMode(SELECT_AND_EXECUTE_COMMAND);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  // a normal selection, originator address 1
  CS101_ASDU sel = makeCommandAsdu(params, IEC60870_5_TypeID::C_SC_NA_1, 11, 1,
                                   CS101_COT_ACTIVATION, 1, true);
  REQUIRE(Server::asduHandler(server->getCallbackKey(), mock, sel) == true);
  CS101_ASDU_destroy(sel);
  REQUIRE(server->getSelector(1, 11).has_value() == true);
  REQUIRE(server->getSelector(1, 11).value() == 1);

  const auto sent = state.sendASDU_count;

  // DEACTIVATION select (a cancel request) removes the own selection; the
  // select flag and the originator address of the cancel are irrelevant
  CS101_ASDU deact = makeCommandAsdu(params, IEC60870_5_TypeID::C_SC_NA_1, 11,
                                     1, CS101_COT_DEACTIVATION, 7, true);
  REQUIRE(Server::asduHandler(server->getCallbackKey(), mock, deact) == true);
  CS101_ASDU_destroy(deact);
  REQUIRE(server->getSelector(1, 11).has_value() == false);
  REQUIRE(state.sendASDU_count == sent + 1);
  REQUIRE(state.cot.back() == CS101_COT_DEACTIVATION_CON);
  REQUIRE(state.negative.back() == false);
  REQUIRE(state.sendACT_TERM_count == 0);

  // the cancellation removed the selection, it did not execute it: the
  // follow-up execute finds nothing to consume and is answered negatively
  CS101_ASDU deact_exec =
      makeCommandAsdu(params, IEC60870_5_TypeID::C_SC_NA_1, 11, 1,
                      CS101_COT_ACTIVATION, 1, false);
  REQUIRE(Server::asduHandler(server->getCallbackKey(), mock, deact_exec) ==
          true);
  CS101_ASDU_destroy(deact_exec);
  REQUIRE(std::get<bool>(point->getValue()) == false);
  REQUIRE(state.sendASDU_count == sent + 2);
  REQUIRE(state.cot.back() == CS101_COT_ACTIVATION_CON);
  REQUIRE(state.negative.back() == true);
}

TEST_CASE("Server: getSelector not found", "[server][selector]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);
  auto cmd = station->addPoint(11, IEC60870_5_TypeID::C_SC_NA_1);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();

  // getSelector not found
  REQUIRE(server->getSelector(1, 11).has_value() == false);
}

// ---------------------------------------------------------------------------
// select-and-execute ownership (SECURITY.md M4)
// ---------------------------------------------------------------------------

namespace {

// Send a C_SC_NA_1 select (select=true) or execute (select=false) for
// CA 1 / IOA 11 through the asdu handler and return whether the ACT_CON that
// went back to the peer was positive.
bool sendSingleCommand(const std::shared_ptr<Server> &server,
                       IMasterConnection connection, Test::MockPeerState &state,
                       uint_fast8_t oa, bool select) {
  // the ASDU keeps a pointer to the parameters, see Test::makeASDU
  static sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();
  CS101_ASDU asdu = makeCommandAsdu(params, IEC60870_5_TypeID::C_SC_NA_1, 11, 1,
                                    CS101_COT_ACTIVATION, oa, select);
  const auto before = state.negative.size();
  REQUIRE(Server::asduHandler(server->getCallbackKey(), connection, asdu) ==
          true);
  CS101_ASDU_destroy(asdu);
  REQUIRE(state.negative.size() == before + 1);
  return !state.negative.back();
}

std::shared_ptr<Server> makeSelectServer(uint_fast16_t port,
                                         uint_fast16_t select_timeout_ms) {
  auto server = Server::create("127.0.0.1", port, 100, select_timeout_ms);
  auto station = server->addStation(1);
  auto point = station->addPoint(11, IEC60870_5_TypeID::C_SC_NA_1);
  point->setCommandMode(SELECT_AND_EXECUTE_COMMAND);
  return server;
}

// Send a C_SC_NA_1 DEACTIVATION (cancel request) for CA 1 / IOA 11 through the
// asdu handler and return whether the DEACT_CON that went back was positive.
bool sendCancel(const std::shared_ptr<Server> &server,
                IMasterConnection connection, Test::MockPeerState &state,
                uint_fast8_t oa, bool select) {
  // the ASDU keeps a pointer to the parameters, see Test::makeASDU
  static sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();
  CS101_ASDU asdu = makeCommandAsdu(params, IEC60870_5_TypeID::C_SC_NA_1, 11, 1,
                                    CS101_COT_DEACTIVATION, oa, select);
  const auto before = state.negative.size();
  REQUIRE(Server::asduHandler(server->getCallbackKey(), connection, asdu) ==
          true);
  CS101_ASDU_destroy(asdu);
  REQUIRE(state.negative.size() == before + 1);
  REQUIRE(state.cot.back() == CS101_COT_DEACTIVATION_CON);
  return !state.negative.back();
}

} // namespace

TEST_CASE("Server: expired selection is taken over by another connection",
          "[server][selection]") {
  // 50 ms select timeout, server not started: no periodic cleanup interferes
  auto server = makeSelectServer(2404, 50);

  Test::MockPeerState stateA;
  Test::MockPeerState stateB;
  sIPeerConnection peerA = Test::makeMockPeer(stateA);
  sIPeerConnection peerB = Test::makeMockPeer(stateB);
  IMasterConnection a = &peerA;
  IMasterConnection b = &peerB;
  Server::connectionEventHandler(server->getCallbackKey(), a,
                                 CS104_CON_EVENT_ACTIVATED);
  Server::connectionEventHandler(server->getCallbackKey(), b,
                                 CS104_CON_EVENT_ACTIVATED);

  // A selects, B is rejected while A's selection is valid
  REQUIRE(sendSingleCommand(server, a, stateA, 1, true) == true);
  REQUIRE(server->getSelector(1, 11).value() == 1);
  REQUIRE(sendSingleCommand(server, b, stateB, 2, true) == false);
  REQUIRE(server->getSelector(1, 11).value() == 1);

  // let A's selection expire
  std::this_thread::sleep_for(std::chrono::milliseconds(80));
  REQUIRE(server->getSelector(1, 11).has_value() == false);

  // B takes the selection over, A's lock is not extended
  REQUIRE(sendSingleCommand(server, b, stateB, 2, true) == true);
  REQUIRE(server->getSelector(1, 11).value() == 2);

  // only B may execute now
  REQUIRE(sendSingleCommand(server, a, stateA, 1, false) == false);
  REQUIRE(sendSingleCommand(server, b, stateB, 2, false) == true);
}

TEST_CASE("Server: same connection re-select refreshes the selection",
          "[server][selection]") {
  auto server = makeSelectServer(2404, 10000);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  REQUIRE(sendSingleCommand(server, mock, state, 1, true) == true);
  REQUIRE(server->getSelector(1, 11).value() == 1);

  // a second select by the owner is accepted and carries the new originator
  REQUIRE(sendSingleCommand(server, mock, state, 3, true) == true);
  REQUIRE(server->getSelector(1, 11).value() == 3);
  REQUIRE(sendSingleCommand(server, mock, state, 3, false) == true);
}

// ---------------------------------------------------------------------------
// cancellation of selections by command DEACTIVATION (SECURITY.md SEC-04)
// ---------------------------------------------------------------------------

TEST_CASE("Server: DEACTIVATION by a foreign connection is rejected",
          "[server][selection][security]") {
  auto server = makeSelectServer(2404, 10000);

  Test::MockPeerState stateA;
  Test::MockPeerState stateB;
  sIPeerConnection peerA = Test::makeMockPeer(stateA);
  sIPeerConnection peerB = Test::makeMockPeer(stateB);
  IMasterConnection a = &peerA;
  IMasterConnection b = &peerB;
  Server::connectionEventHandler(server->getCallbackKey(), a,
                                 CS104_CON_EVENT_ACTIVATED);
  Server::connectionEventHandler(server->getCallbackKey(), b,
                                 CS104_CON_EVENT_ACTIVATED);

  REQUIRE(sendSingleCommand(server, a, stateA, 1, true) == true);
  REQUIRE(server->getSelector(1, 11).value() == 1);

  // B addresses A's selection: negative DEACT_CON, nothing is removed
  REQUIRE(sendCancel(server, b, stateB, 2, false) == false);
  REQUIRE(server->getSelector(1, 11).has_value() == true);
  REQUIRE(server->getSelector(1, 11).value() == 1);
  REQUIRE(stateB.sendACT_TERM_count == 0);

  // A's selection survived untouched, so A may still execute it
  REQUIRE(sendSingleCommand(server, a, stateA, 1, false) == true);
}

TEST_CASE("Server: DEACTIVATION without a selection is rejected",
          "[server][selection][security]") {
  auto server = makeSelectServer(2404, 10000);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  // nothing to cancel: negative DEACT_CON instead of a silent accept
  REQUIRE(sendCancel(server, mock, state, 1, false) == false);
  REQUIRE(server->getSelector(1, 11).has_value() == false);
  REQUIRE(state.sendACT_TERM_count == 0);
}

TEST_CASE("Server: DEACTIVATION of an expired selection is rejected",
          "[server][selection][security]") {
  // 50 ms select timeout, server not started: no periodic cleanup interferes
  auto server = makeSelectServer(2404, 50);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  REQUIRE(sendSingleCommand(server, mock, state, 1, true) == true);
  REQUIRE(server->getSelector(1, 11).has_value() == true);

  // the timeout is the behavior under test, so time has to pass here
  std::this_thread::sleep_for(std::chrono::milliseconds(80));

  // an expired selection is not the requester's valid one any more: it is
  // reported as not cancelled and left for select()/cleanupSelections()
  REQUIRE(sendCancel(server, mock, state, 1, false) == false);
  REQUIRE(server->getSelector(1, 11).has_value() == false);
  REQUIRE(state.sendACT_TERM_count == 0);
}

TEST_CASE("Server: DEACTIVATION never queues an activation termination",
          "[server][selection][security]") {
  auto server = makeSelectServer(2423, 10000);
  server->start();

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  REQUIRE(sendSingleCommand(server, mock, state, 1, true) == true);
  REQUIRE(sendCancel(server, mock, state, 1, false) == true);
  REQUIRE(server->getSelector(1, 11).has_value() == false);

  // barrier instead of a sleep: the run thread executes tasks as a min-heap on
  // their due time, so a marker scheduled 1 ms ahead runs after every 0 ms task
  // a cancellation could have queued. Its promise publishes that ordering.
  std::promise<void> reached;
  auto marker = reached.get_future();
  server->scheduleTask([&reached]() { reached.set_value(); }, 1);
  REQUIRE(marker.wait_for(std::chrono::seconds(5)) ==
          std::future_status::ready);

  // cancelled, not executed: no activation termination reached the peer
  REQUIRE(state.sendACT_TERM_count == 0);
  REQUIRE(std::none_of(state.cot.begin(), state.cot.end(), [](int c) {
    return c == CS101_COT_ACTIVATION_TERMINATION;
  }));
  REQUIRE(std::count(state.cot.begin(), state.cot.end(),
                     CS101_COT_DEACTIVATION_CON) == 1);

  server->stop();
}

TEST_CASE("Server: unknown connection cannot select", "[server][selection]") {
  auto server = makeSelectServer(2404, 10000);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  // no connection event: the server has never seen this connection

  sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();
  CS101_ASDU asdu = makeCommandAsdu(params, IEC60870_5_TypeID::C_SC_NA_1, 11, 1,
                                    CS101_COT_ACTIVATION, 1, true);
  REQUIRE(Server::asduHandler(server->getCallbackKey(), mock, asdu) == true);
  CS101_ASDU_destroy(asdu);
  REQUIRE(server->getSelector(1, 11).has_value() == false);
  // nothing is sent to a connection the server does not know
  REQUIRE(state.sendASDU_count == 0);
}

TEST_CASE("Server: closed connection drops its selections synchronously",
          "[server][selection]") {
  auto server = makeSelectServer(2404, 10000);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);
  const auto firstId = server->getConnectionId(mock);
  REQUIRE(firstId.has_value() == true);

  REQUIRE(sendSingleCommand(server, mock, state, 1, true) == true);
  REQUIRE(server->getSelector(1, 11).has_value() == true);

  // CLOSED: selection is gone right away, no run thread involved
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_CONNECTION_CLOSED);
  REQUIRE(server->getSelector(1, 11).has_value() == false);
  REQUIRE(server->getConnectionId(mock).has_value() == false);

  // lib60870 hands the same connection object to the next peer
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_CONNECTION_OPENED);
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);
  const auto secondId = server->getConnectionId(mock);
  REQUIRE(secondId.has_value() == true);
  REQUIRE(secondId.value() != firstId.value());

  // the new peer cannot execute without its own select, but may select
  REQUIRE(sendSingleCommand(server, mock, state, 2, false) == false);
  REQUIRE(sendSingleCommand(server, mock, state, 2, true) == true);
  REQUIRE(server->getSelector(1, 11).value() == 2);
}

TEST_CASE("Server: reused connection object without CLOSED ends the old "
          "selection",
          "[server][selection]") {
  auto server = makeSelectServer(2404, 10000);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);
  const auto firstId = server->getConnectionId(mock);
  REQUIRE(sendSingleCommand(server, mock, state, 1, true) == true);
  REQUIRE(server->getActiveConnectionCount() == 1);

  // OPENED for a pointer that is still known = new peer on the same object
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_CONNECTION_OPENED);
  REQUIRE(server->getSelector(1, 11).has_value() == false);
  REQUIRE(server->getConnectionId(mock).value() != firstId.value());
  REQUIRE(server->getActiveConnectionCount() == 0);
}

TEST_CASE("Server: activation termination is bound to the connection id",
          "[server][selection]") {
  auto server = Server::create("127.0.0.1", 2404);
  server->addStation(1);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);
  const auto firstId = server->getConnectionId(mock).value();

  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_CONNECTION_CLOSED);
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_CONNECTION_OPENED);
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);
  const auto secondId = server->getConnectionId(mock).value();
  REQUIRE(secondId != firstId);

  CS101_ASDU asdu = Test::makeASDU(IEC60870_5_TypeID::C_SC_NA_1, 11,
                                   CS101_COT_ACTIVATION, 0, 1);

  // stale id: the object belongs to another peer by now -> nothing is sent
  server->sendActivationTermination(mock, asdu, firstId);
  REQUIRE(state.sendASDU_count == 0);

  // current id -> sent
  server->sendActivationTermination(mock, asdu, secondId);
  REQUIRE(state.sendASDU_count == 1);

  // no id -> pointer check only, as before
  server->sendActivationTermination(mock, asdu);
  REQUIRE(state.sendASDU_count == 2);
  CS101_ASDU_destroy(asdu);
}

TEST_CASE("Server: stop clears selections", "[server][selection]") {
  auto server = makeSelectServer(2422, 10000);
  server->start();

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  REQUIRE(sendSingleCommand(server, mock, state, 1, true) == true);
  REQUIRE(server->getSelector(1, 11).has_value() == true);

  server->stop();
  REQUIRE(server->getSelector(1, 11).has_value() == false);
  REQUIRE(server->isExistingConnection(mock) == false);
}

TEST_CASE("Server: scheduleTask / schedulePeriodicTask", "[server][sched]") {
  auto server = Server::create("127.0.0.1", 2404);
  int counter = 0;
  server->scheduleTask([&counter]() { counter++; }, 0);
  server->scheduleTask([&counter]() { counter++; },
                       -5); // negative -> immediate
  // interval < 50 throws
  REQUIRE_THROWS_AS(server->schedulePeriodicTask([]() {}, 49),
                    std::out_of_range);
  REQUIRE_NOTHROW(server->schedulePeriodicTask([]() {}, 100));
}

TEST_CASE("Server: scheduleDataPointTimer via server thread",
          "[server][timer][!mayfail]") {
  auto server = Server::create("127.0.0.1", 2419, 50);
  auto station = server->addStation(1);
  auto p = station->addPoint(11, IEC60870_5_TypeID::M_SP_NA_1);

  server->start();
  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);
  // the periodic thread calls scheduleDataPointTimer automatically
  std::this_thread::sleep_for(std::chrono::milliseconds(30));
  server->stop();
}

// ---------------------------------------------------------------------------
// Fail-closed callbacks (regression for SECURITY H2): a raising or
// ill-typed python handler must reject the request and stay registered.
// ---------------------------------------------------------------------------

namespace {

void ensureFailClosedCallbacks() {
  static bool inited = false;
  if (inited)
    return;
  inited = true;
  py::exec(R"(
import c104
from datetime import datetime

# raises KeyError for every ip that is not in the allow list
_srv_allowed = {"10.0.0.1": True}
def _srv_connect_raising(server: c104.Server, ip: str) -> bool:
    return _srv_allowed[ip]

# declared bool, returns something that cannot be cast to bool
def _srv_connect_bad_return(server: c104.Server, ip: str) -> bool:
    return object()

def _srv_clock_raising(server: c104.Server, ip: str, date_time: c104.DateTime) -> c104.ResponseState:
    raise ValueError("clock rejected")

def _srv_clock_none(server: c104.Server, ip: str, date_time: c104.DateTime) -> c104.ResponseState:
    return None
)");
}

} // namespace

TEST_CASE("Server: on_connect raising handler rejects and stays registered",
          "[server][connect][fail-closed]") {
  ensureFailClosedCallbacks();
  auto server = Server::create("127.0.0.1", 2404);
  auto cb = getCallable("_srv_connect_raising");
  server->setOnConnectCallback(cb);

  // unknown ip -> KeyError in the handler -> connection rejected
  REQUIRE(Server::connectionRequestHandler(server->getCallbackKey(),
                                           "192.0.2.7") == false);
  // the handler was NOT removed, so the next unknown peer is rejected too ...
  REQUIRE(Server::connectionRequestHandler(server->getCallbackKey(),
                                           "192.0.2.8") == false);
  // ... and an allowed peer is still accepted by the very same handler
  REQUIRE(Server::connectionRequestHandler(server->getCallbackKey(),
                                           "10.0.0.1") == true);
}

TEST_CASE("Server: on_connect ill-typed return rejects and stays registered",
          "[server][connect][fail-closed]") {
  ensureFailClosedCallbacks();
  auto server = Server::create("127.0.0.1", 2404);
  auto cb = getCallable("_srv_connect_bad_return");
  server->setOnConnectCallback(cb);

  REQUIRE(Server::connectionRequestHandler(server->getCallbackKey(),
                                           "127.0.0.1") == false);
  REQUIRE(Server::connectionRequestHandler(server->getCallbackKey(),
                                           "127.0.0.1") == false);
}

TEST_CASE("Server: on_clock_sync raising or ill-typed handler fails closed",
          "[server][clock][fail-closed]") {
  ensureFailClosedCallbacks();
  auto server = Server::create("127.0.0.1", 2404);
  auto const now = std::chrono::system_clock::now();

  // no handler -> failure: nothing synchronizes the clock (B4)
  REQUIRE(server->onClockSync("127.0.0.1", now) == RESPONSE_STATE_FAILURE);

  // raising handler -> failure, twice (handler kept)
  auto raising = getCallable("_srv_clock_raising");
  server->setOnClockSyncCallback(raising);
  REQUIRE(server->onClockSync("127.0.0.1", now) == RESPONSE_STATE_FAILURE);
  REQUIRE(server->onClockSync("127.0.0.1", now) == RESPONSE_STATE_FAILURE);

  // handler without return statement (None) -> failure
  auto none = getCallable("_srv_clock_none");
  server->setOnClockSyncCallback(none);
  REQUIRE(server->onClockSync("127.0.0.1", now) == RESPONSE_STATE_FAILURE);

  // well-behaved handler -> success
  ensureServerCallbacks();
  auto good = getCallable("_srv_clock");
  server->setOnClockSyncCallback(good);
  REQUIRE(server->onClockSync("127.0.0.1", now) == RESPONSE_STATE_SUCCESS);
}

TEST_CASE("SEC-14: EXECUTE consumes the selection synchronously",
          "[server][asdu][security][reaudit]") {
  // the ASDU keeps a pointer to the parameters, see Test::makeASDU
  static sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();

  auto server = Server::create("127.0.0.1", 2531);
  auto station = server->addStation(1);
  auto point = station->addPoint(11, IEC60870_5_TypeID::C_SC_NA_1);
  point->setCommandMode(SELECT_AND_EXECUTE_COMMAND);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  auto send = [&](const bool select) {
    CS101_ASDU asdu = makeCommandAsdu(params, IEC60870_5_TypeID::C_SC_NA_1, 11,
                                      1, CS101_COT_ACTIVATION, 1, select);
    REQUIRE(Server::asduHandler(server->getCallbackKey(), mock, asdu));
    CS101_ASDU_destroy(asdu);
  };

  // SELECT + pipelined EXECUTE, EXECUTE, EXECUTE before the run thread ran:
  // only the first EXECUTE may pass
  send(true);
  REQUIRE(server->getSelector(1, 11).has_value());
  send(false);
  REQUIRE(state.cot.back() == CS101_COT_ACTIVATION_CON);
  REQUIRE_FALSE(state.negative.back());
  REQUIRE_FALSE(server->getSelector(1, 11).has_value());
  for (int i = 0; i < 2; ++i) {
    send(false);
    REQUIRE(state.cot.back() == CS101_COT_ACTIVATION_CON);
    REQUIRE(state.negative.back());
  }

  // the owner re-selects before the delayed termination of the first EXECUTE
  // ran; that termination must not delete the fresh selection
  send(true);
  REQUIRE(server->getSelector(1, 11).has_value());
  server->start();
  {
    py::gil_scoped_release const release;
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
  }
  REQUIRE(server->getSelector(1, 11).has_value());
  server->stop();
}

TEST_CASE("L15: EXECUTE must repeat the selected command",
          "[server][asdu][security][reaudit]") {
  // the ASDU keeps a pointer to the parameters, see Test::makeASDU
  static sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();

  auto server = Server::create("127.0.0.1", 2545);
  auto station = server->addStation(1);
  station->addPoint(11, IEC60870_5_TypeID::C_SC_NA_1)
      ->setCommandMode(SELECT_AND_EXECUTE_COMMAND);
  station->addPoint(12, IEC60870_5_TypeID::C_SE_NC_1)
      ->setCommandMode(SELECT_AND_EXECUTE_COMMAND);
  station->addPoint(13, IEC60870_5_TypeID::C_SC_TA_1)
      ->setCommandMode(SELECT_AND_EXECUTE_COMMAND);

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  auto send = [&](const IEC60870_5_TypeID type, InformationObject io) {
    CS101_ASDU asdu = CS101_ASDU_create(&params, false, CS101_COT_ACTIVATION, 1,
                                        1, false, false);
    CS101_ASDU_setTypeID(asdu, type);
    CS101_ASDU_addInformationObject(asdu, io);
    InformationObject_destroy(io);
    REQUIRE(Server::asduHandler(server->getCallbackKey(), mock, asdu));
    CS101_ASDU_destroy(asdu);
    REQUIRE(state.cot.back() == CS101_COT_ACTIVATION_CON);
    return !state.negative.back();
  };
  auto single = [](const bool on, const bool select, const int qu) {
    return (InformationObject)SingleCommand_create(nullptr, 11, on, select, qu);
  };
  auto setpoint = [](const float value, const bool select) {
    return (InformationObject)SetpointCommandShort_create(nullptr, 12, value,
                                                          select, 0);
  };

  SECTION("a different value is refused, the selection survives") {
    REQUIRE(send(C_SE_NC_1, setpoint(0.5f, true)));
    REQUIRE_FALSE(send(C_SE_NC_1, setpoint(0.75f, false)));
    REQUIRE(server->getSelector(1, 12).has_value());
    REQUIRE(send(C_SE_NC_1, setpoint(0.5f, false)));
    REQUIRE_FALSE(server->getSelector(1, 12).has_value());
  }

  SECTION("a different state or qualifier is refused") {
    REQUIRE(send(C_SC_NA_1, single(true, true, 0)));
    REQUIRE_FALSE(send(C_SC_NA_1, single(false, false, 0)));
    REQUIRE_FALSE(send(C_SC_NA_1, single(true, false, 1)));
    REQUIRE(server->getSelector(1, 11).has_value());
    REQUIRE(send(C_SC_NA_1, single(true, false, 0)));
    REQUIRE_FALSE(server->getSelector(1, 11).has_value());
  }

  SECTION("the time tag of a timed command may differ") {
    auto timed = [](const bool on, const bool select, const uint64_t ms) {
      sCP56Time2a time{};
      CP56Time2a_createFromMsTimestamp(&time, ms);
      return (InformationObject)SingleCommandWithCP56Time2a_create(
          nullptr, 13, on, select, 0, &time);
    };
    auto const now = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch())
            .count());
    REQUIRE(send(C_SC_TA_1, timed(true, true, now)));
    REQUIRE_FALSE(send(C_SC_TA_1, timed(false, false, now + 10)));
    REQUIRE(send(C_SC_TA_1, timed(true, false, now + 20)));
    REQUIRE_FALSE(server->getSelector(1, 13).has_value());
  }
}

TEST_CASE("A3: read command is answered without a confirmation",
          "[server][read][conformance]") {
  // IEC 60870-5-101 7.3.4.3 / 7.4.14: the answer to C_RD_NA_1 is the object
  // with COT 5; a rejected read gets exactly one mirror with P/N=1 and COT
  // 44..47. There is no ACT_CON (COT 7) for C_RD.
  auto server = Server::create("127.0.0.1", 2546, 50);
  auto station = server->addStation(1);
  station->addPoint(11, IEC60870_5_TypeID::M_ME_NC_1);
  station->addPoint(12, IEC60870_5_TypeID::M_IT_NA_1); // not readable

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  server->start();
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);

  // the ASDU keeps a pointer to the parameters, see Test::makeASDU
  static sCS101_AppLayerParameters params = Test::defaultAppLayerParameters();
  auto read = [&](const uint16_t ca, const int ioa) {
    state.cot.clear();
    state.negative.clear();
    CS101_ASDU asdu = CS101_ASDU_create(&params, false, CS101_COT_REQUEST, 0,
                                        ca, false, false);
    CS101_ASDU_setTypeID(asdu, C_RD_NA_1);
    InformationObject io = (InformationObject)ReadCommand_create(nullptr, ioa);
    CS101_ASDU_addInformationObject(asdu, io);
    InformationObject_destroy(io);
    REQUIRE(Server::readHandler(server->getCallbackKey(), mock, asdu, ioa));
    CS101_ASDU_destroy(asdu);
  };

  SECTION("known point: only the object with COT 5") {
    read(1, 11);
    REQUIRE(state.cot == std::vector<int>{CS101_COT_REQUEST});
    REQUIRE(state.negative == std::vector<bool>{false});
  }
  SECTION("type that cannot be read: one mirror, COT 44") {
    read(1, 12);
    REQUIRE(state.cot == std::vector<int>{CS101_COT_UNKNOWN_TYPE_ID});
    REQUIRE(state.negative == std::vector<bool>{true});
  }
  SECTION("unknown IOA: one mirror, COT 47") {
    read(1, 999);
    REQUIRE(state.cot == std::vector<int>{CS101_COT_UNKNOWN_IOA});
    REQUIRE(state.negative == std::vector<bool>{true});
  }
  SECTION("unknown CA: one mirror, COT 46") {
    read(7, 11);
    REQUIRE(state.cot == std::vector<int>{CS101_COT_UNKNOWN_CA});
    REQUIRE(state.negative == std::vector<bool>{true});
  }
  server->stop();
}
