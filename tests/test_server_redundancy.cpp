/**
 * Copyright 2024-2026 Fraunhofer Institute for Applied Information Technology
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
 *
 * @file test_server_redundancy.cpp
 * @brief redundancy groups of the server, IEC 60870-5-104 clause 10 (V3 plan
 * G1)
 *
 * @package iec104-python
 * @namespace
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include <catch2/catch_test_macros.hpp>

#include <pybind11/embed.h>
#include <pybind11/pybind11.h>

#include <atomic>
#include <chrono>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "Server.h"
#include "object/DataPoint.h"
#include "object/Station.h"

#include <cs104_connection.h>

namespace py = pybind11;

namespace {

struct Frame {
  int type;
  int cot;
  bool negative;
};

void pause(const int ms) {
  py::gil_scoped_release const release;
  std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

bool waitFor(const std::function<bool()> &predicate, const int ms = 3000) {
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
  while (std::chrono::steady_clock::now() < deadline) {
    if (predicate()) {
      return true;
    }
    pause(10);
  }
  return predicate();
}

/// a master connection of lib60870 without c104 client logic
struct Peer {
  std::mutex mutex;
  std::vector<Frame> frames;
  std::atomic_bool closed{false};
  std::atomic_bool started{false};
  std::atomic_bool stopped{false};
  CS104_Connection con = nullptr;

  static bool handler(void *parameter, int, CS101_ASDU asdu) {
    auto *self = static_cast<Peer *>(parameter);
    std::lock_guard<std::mutex> const lock(self->mutex);
    self->frames.push_back(Frame{static_cast<int>(CS101_ASDU_getTypeID(asdu)),
                                 static_cast<int>(CS101_ASDU_getCOT(asdu)),
                                 CS101_ASDU_isNegative(asdu)});
    return true;
  }

  static void events(void *parameter, CS104_Connection,
                     CS104_ConnectionEvent event) {
    auto *self = static_cast<Peer *>(parameter);
    if (event == CS104_CONNECTION_CLOSED) {
      self->closed = true;
    } else if (event == CS104_CONNECTION_STARTDT_CON_RECEIVED) {
      self->started = true;
    } else if (event == CS104_CONNECTION_STOPDT_CON_RECEIVED) {
      self->stopped = true;
    }
  }

  bool connect(const uint_fast16_t port, const bool start,
               const char *local = nullptr) {
    con = CS104_Connection_create("127.0.0.1", port);
    if (local) {
      CS104_Connection_setLocalAddress(con, local, 0);
    }
    CS104_Connection_setASDUReceivedHandler(con, &Peer::handler, this);
    CS104_Connection_setConnectionHandler(con, &Peer::events, this);
    bool connected = false;
    {
      py::gil_scoped_release const release;
      connected = CS104_Connection_connect(con);
    }
    if (connected && start) {
      startDT();
    }
    return connected;
  }

  void startDT() {
    started = false;
    CS104_Connection_sendStartDT(con);
    REQUIRE(waitFor([this]() { return started.load(); }));
  }

  void stopDT() {
    stopped = false;
    CS104_Connection_sendStopDT(con);
    REQUIRE(waitFor([this]() { return stopped.load(); }));
  }

  ~Peer() {
    if (con) {
      py::gil_scoped_release const release;
      CS104_Connection_destroy(con);
    }
  }

  /// wait for at least n frames (or the time), then take all of them
  std::vector<Frame> take(const std::size_t n, const int ms = 3000) {
    waitFor(
        [this, n]() {
          std::lock_guard<std::mutex> const lock(mutex);
          return frames.size() >= n;
        },
        ms);
    pause(150); // nothing more may follow
    std::lock_guard<std::mutex> const lock(mutex);
    auto out = frames;
    frames.clear();
    return out;
  }

  void command(const int ioa, const bool select) {
    auto *io = reinterpret_cast<InformationObject>(
        SingleCommand_create(nullptr, ioa, true, select, 0));
    CS104_Connection_sendProcessCommandEx(con, CS101_COT_ACTIVATION, 5, io);
    InformationObject_destroy(io);
  }
};

struct Setup {
  std::shared_ptr<Server> server;
  std::shared_ptr<Object::DataPoint> info;
  std::shared_ptr<Object::DataPoint> command;
};

Setup redundantServer(const uint_fast16_t port, const CS104_ServerMode mode,
                      const bool start = true) {
  Setup setup;
  setup.server = Server::create("127.0.0.1", port, 50, 10000, 8, nullptr, mode);
  setup.server->setAutoEndOfInitialization(false); // raw peers (D8)
  auto station = setup.server->addStation(5);
  setup.info = station->addPoint(11, IEC60870_5_TypeID::M_SP_NA_1);
  setup.command = station->addPoint(20, IEC60870_5_TypeID::C_SC_NA_1);
  setup.command->setCommandMode(SELECT_AND_EXECUTE_COMMAND);
  if (start) {
    REQUIRE_NOTHROW(setup.server->start());
  }
  return setup;
}

bool spontaneous(const Setup &setup) {
  return setup.server->transmit(setup.info, CS101_COT_SPONTANEOUS);
}

} // namespace

TEST_CASE("G1: redundancy group configuration", "[server][redundancy]") {
  auto plain = Server::create("127.0.0.1", 26300);
  REQUIRE(plain->getMode() == CS104_MODE_CONNECTION_IS_REDUNDANCY_GROUP);
  REQUIRE_FALSE(plain->buffersEvents());
  REQUIRE_THROWS_AS(plain->addRedundancyGroup("a", {}), std::invalid_argument);

  auto single = Server::create("127.0.0.1", 26300, 100, 10000, 0, nullptr,
                               CS104_MODE_SINGLE_REDUNDANCY_GROUP);
  REQUIRE(single->buffersEvents());
  REQUIRE_THROWS_AS(single->addRedundancyGroup("a", {}), std::invalid_argument);

  auto multiple = Server::create("127.0.0.1", 26300, 100, 10000, 0, nullptr,
                                 CS104_MODE_MULTIPLE_REDUNDANCY_GROUPS);
  REQUIRE_NOTHROW(multiple->addRedundancyGroup("a", {"127.0.0.2"}));
  REQUIRE_THROWS_AS(multiple->addRedundancyGroup("a", {"127.0.0.3"}),
                    std::invalid_argument);
  REQUIRE_THROWS_AS(multiple->addRedundancyGroup("b", {"127.0.0.2"}),
                    std::invalid_argument);
  REQUIRE_THROWS_AS(multiple->addRedundancyGroup("b", {"300.0.0.1"}),
                    std::invalid_argument);
  REQUIRE_THROWS_AS(multiple->addRedundancyGroup("b", {"localhost"}),
                    std::invalid_argument);
  REQUIRE_THROWS_AS(multiple->addRedundancyGroup("", {}),
                    std::invalid_argument);
  REQUIRE_NOTHROW(multiple->addRedundancyGroup("rest", {}));
  REQUIRE_THROWS_AS(multiple->addRedundancyGroup("rest2", {}),
                    std::invalid_argument);
  REQUIRE(multiple->getRedundancyGroups() ==
          std::vector<std::string>{"a", "rest"});
  REQUIRE_NOTHROW(multiple->start());
  REQUIRE_THROWS_AS(multiple->addRedundancyGroup("c", {"127.0.0.4"}),
                    std::runtime_error);
  multiple->stop();
  REQUIRE_NOTHROW(multiple->addRedundancyGroup("c", {"127.0.0.4"}));
}

TEST_CASE("G1: only the started connection of a group carries user data",
          "[server][redundancy][conformance]") {
  const uint_fast16_t port = 26301;
  auto setup = redundantServer(port, CS104_MODE_SINGLE_REDUNDANCY_GROUP);
  Peer a;
  Peer b;
  REQUIRE(a.connect(port, true));
  REQUIRE(b.connect(port, false));
  pause(200);

  // rule 3: one started connection per group
  REQUIRE(spontaneous(setup));
  REQUIRE(a.take(1).size() == 1);
  REQUIRE(b.take(0, 300).empty());

  // rule 4: the connection that received STARTDT_ACT last is the started
  // one; every connection not stopped is closed (104 10.7)
  b.startDT();
  REQUIRE(waitFor([&a]() { return a.closed.load(); }));
  REQUIRE(spontaneous(setup));
  // 104 10.6: the event a did not acknowledge yet (the master acknowledges
  // after w frames or t2) is sent again on the new started connection
  REQUIRE(b.take(2).size() == 2);
  setup.server->stop();
}

TEST_CASE("G1: a group keeps events for the next started connection",
          "[server][redundancy][conformance]") {
  const uint_fast16_t port = 26302;
  auto setup = redundantServer(port, CS104_MODE_SINGLE_REDUNDANCY_GROUP);

  // no master yet: the group buffer keeps the events
  REQUIRE(spontaneous(setup));
  REQUIRE(spontaneous(setup));
  Peer a;
  REQUIRE(a.connect(port, true));
  REQUIRE(a.take(2).size() == 2);

  // manual switch-over (104 10.2): STOPDT on the started connection, an
  // event in between, STARTDT on the standby connection
  Peer b;
  REQUIRE(b.connect(port, false));
  pause(200);
  a.stopDT();
  REQUIRE(spontaneous(setup));
  REQUIRE(a.take(0, 300).empty());
  b.startDT();
  auto frames = b.take(1);
  REQUIRE(frames.size() == 1);
  REQUIRE(frames[0].type == M_SP_NA_1);
  REQUIRE(frames[0].cot == CS101_COT_SPONTANEOUS);
  setup.server->stop();
}

TEST_CASE("G1: the default mode keeps no events without a master",
          "[server][redundancy]") {
  const uint_fast16_t port = 26303;
  auto setup = redundantServer(port, CS104_MODE_CONNECTION_IS_REDUNDANCY_GROUP);
  REQUIRE_FALSE(spontaneous(setup));
  Peer a;
  REQUIRE(a.connect(port, true));
  REQUIRE(a.take(1, 500).empty());
  setup.server->stop();
}

TEST_CASE("G1: a selection ends with STOPDT in a redundancy group",
          "[server][redundancy][conformance]") {
  for (const auto mode : {CS104_MODE_SINGLE_REDUNDANCY_GROUP,
                          CS104_MODE_CONNECTION_IS_REDUNDANCY_GROUP}) {
    const uint_fast16_t port =
        mode == CS104_MODE_SINGLE_REDUNDANCY_GROUP ? 26304 : 26305;
    auto setup = redundantServer(port, mode);
    Peer a;
    REQUIRE(a.connect(port, true));
    a.command(20, true);
    auto selected = a.take(1);
    REQUIRE(selected.size() == 1);
    REQUIRE(selected[0].cot == CS101_COT_ACTIVATION_CON);
    REQUIRE_FALSE(selected[0].negative);

    a.stopDT();
    a.startDT();
    a.command(20, false);
    auto executed = a.take(1);
    REQUIRE(executed.size() >= 1);
    REQUIRE(executed[0].cot == CS101_COT_ACTIVATION_CON);
    // a group: the selection did not survive the switch-over; the default
    // mode keeps it as in v2
    REQUIRE(executed[0].negative ==
            (mode == CS104_MODE_SINGLE_REDUNDANCY_GROUP));
    setup.server->stop();
  }
}

TEST_CASE("G1: user data on a stopped connection is not processed",
          "[server][redundancy][conformance]") {
  const uint_fast16_t port = 26306;
  auto setup = redundantServer(port, CS104_MODE_SINGLE_REDUNDANCY_GROUP);
  Peer a;
  Peer b;
  REQUIRE(a.connect(port, true));
  REQUIRE(b.connect(port, false));
  pause(200);
  // rule 8 (104 10.5): lib60870 closes a connection that sends an I frame
  // while it is not started, so the frame is neither processed nor
  // acknowledged (as in v2, in every mode)
  CS104_Connection_sendInterrogationCommand(b.con, CS101_COT_ACTIVATION, 5,
                                            IEC60870_QOI_STATION);
  REQUIRE(waitFor([&b]() { return b.closed.load(); }));
  REQUIRE(b.take(0, 300).empty());
  REQUIRE(a.take(0, 300).empty());
  REQUIRE_FALSE(a.closed.load());
  setup.server->stop();
}

TEST_CASE("G1: multiple redundancy groups by client address",
          "[server][redundancy][conformance]") {
  const uint_fast16_t port = 26307;
  auto setup =
      redundantServer(port, CS104_MODE_MULTIPLE_REDUNDANCY_GROUPS, false);
  setup.server->addRedundancyGroup("a", {"127.0.0.2"});
  setup.server->addRedundancyGroup("b", {"127.0.0.3"});
  REQUIRE_NOTHROW(setup.server->start());

  // rule 7: every master its own group with its own process image
  Peer a;
  Peer b;
  REQUIRE(a.connect(port, true, "127.0.0.2"));
  REQUIRE(b.connect(port, true, "127.0.0.3"));
  pause(200);
  REQUIRE(spontaneous(setup));
  REQUIRE(a.take(1).size() == 1);
  REQUIRE(b.take(1).size() == 1);

  // a second connection of group a takes over, group b stays started
  Peer a2;
  REQUIRE(a2.connect(port, true, "127.0.0.2"));
  REQUIRE(waitFor([&a]() { return a.closed.load(); }));
  REQUIRE_FALSE(b.closed.load());
  REQUIRE(spontaneous(setup));
  // the unacknowledged event of a is sent again on a2 (104 10.6)
  REQUIRE(a2.take(2).size() == 2);
  REQUIRE(b.take(1).size() == 1);

  // a client of no group is refused
  Peer other;
  other.connect(port, false, "127.0.0.4");
  REQUIRE(waitFor([&other]() { return other.closed.load(); }));
  setup.server->stop();
}
