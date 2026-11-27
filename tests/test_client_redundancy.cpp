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
 * @file test_client_redundancy.cpp
 * @brief redundancy groups of the client, IEC 60870-5-104 clause 10 (V3 plan
 * G2)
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

#include <chrono>
#include <functional>
#include <thread>
#include <variant>

#include "Client.h"
#include "Server.h"
#include "object/DataPoint.h"
#include "object/Station.h"
#include "remote/Connection.h"

namespace py = pybind11;

namespace {

bool waitFor(const std::function<bool()> &predicate, const int ms = 8000) {
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
  while (std::chrono::steady_clock::now() < deadline) {
    if (predicate()) {
      return true;
    }
    py::gil_scoped_release const release;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return predicate();
}

void pause(const int ms) {
  py::gil_scoped_release const release;
  std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

struct Loop {
  std::shared_ptr<Server> server;
  std::shared_ptr<Object::DataPoint> serverPoint;
  std::shared_ptr<Client> client;
  std::shared_ptr<Remote::Connection> a;
  std::shared_ptr<Remote::Connection> b;
  std::shared_ptr<Object::DataPoint> pointA;
  std::shared_ptr<Object::DataPoint> pointB;

  explicit Loop(const uint_fast16_t port) {
    // one server, one process image for both connections (G1)
    server = Server::create("0.0.0.0", port, 50, 10000, 0, nullptr,
                            CS104_MODE_SINGLE_REDUNDANCY_GROUP);
    server->setAutoEndOfInitialization(false);
    serverPoint =
        server->addStation(5)->addPoint(11, IEC60870_5_TypeID::M_SP_NA_1);
    client = Client::create(50, 10000);
    // two paths to the server: 127.0.0.1 and 127.0.0.2
    a = client->addConnection("127.0.0.1", port, INIT_INTERROGATION);
    b = client->addConnection("127.0.0.2", port, INIT_INTERROGATION);
    pointA = a->addStation(5)->addPoint(11, IEC60870_5_TypeID::M_SP_NA_1);
    pointB = b->addStation(5)->addPoint(11, IEC60870_5_TypeID::M_SP_NA_1);
  }

  void start() {
    client->addRedundancyGroup({a, b});
    REQUIRE_NOTHROW(server->start());
    REQUIRE_NOTHROW(client->start());
    REQUIRE(waitFor([this]() { return a->isOpen() && b->isOpen(); }));
    REQUIRE(waitFor([this]() { return a->isStarted() || b->isStarted(); }));
    pause(300);
  }

  ~Loop() {
    client->stop();
    server->stop();
  }

  static bool on(const std::shared_ptr<Object::DataPoint> &point) {
    return std::get<bool>(point->getValue());
  }
};

} // namespace

TEST_CASE("G2: redundancy group configuration", "[client][redundancy]") {
  auto client = Client::create(50, 10000);
  auto a = client->addConnection("127.0.0.1", 26310, INIT_NONE);
  auto b = client->addConnection("127.0.0.2", 26310, INIT_NONE);
  auto muted = client->addConnection("127.0.0.3", 26310, INIT_MUTED);
  auto other = Client::create(50, 10000)->addConnection("127.0.0.4", 26310);

  REQUIRE_THROWS_AS(client->addRedundancyGroup({a}), std::invalid_argument);
  REQUIRE_THROWS_AS(client->addRedundancyGroup({a, a}), std::invalid_argument);
  REQUIRE_THROWS_AS(client->addRedundancyGroup({a, other}),
                    std::invalid_argument);
  REQUIRE_THROWS_AS(client->addRedundancyGroup({a, muted}),
                    std::invalid_argument);
  REQUIRE_THROWS_AS(a->activate(100), std::invalid_argument);
  REQUIRE(a->getRedundancyMembers().empty());

  REQUIRE_NOTHROW(client->addRedundancyGroup({a, b}));
  REQUIRE_THROWS_AS(client->addRedundancyGroup({b, muted}),
                    std::invalid_argument);
  REQUIRE(client->getRedundancyGroups().size() == 1);
  REQUIRE(a->getRedundancyMembers() ==
          std::vector<std::shared_ptr<Remote::Connection>>{a, b});
  REQUIRE_FALSE(a->activate(100)); // not open

  client->start();
  auto c = client->addConnection("127.0.0.5", 26310, INIT_NONE);
  auto d = client->addConnection("127.0.0.6", 26310, INIT_NONE);
  REQUIRE_THROWS_AS(client->addRedundancyGroup({c, d}), std::runtime_error);
  client->stop();
}

TEST_CASE("G2: one started connection, switch-over on connection loss",
          "[client][redundancy][conformance]") {
  Loop loop(26311);
  loop.start();

  // rules 1, 2: exactly one connection started, the other open and stopped
  REQUIRE(loop.a->isStarted() != loop.b->isStarted());
  auto started = loop.a->isStarted() ? loop.a : loop.b;
  auto standby = started == loop.a ? loop.b : loop.a;
  auto standbyPoint = standby == loop.a ? loop.pointA : loop.pointB;
  REQUIRE(standby->isOpen());
  REQUIRE(loop.server->getOpenConnectionCount() == 2);
  REQUIRE(loop.server->getActiveConnectionCount() == 1);

  // rules 6, 7: the standby takes over and interrogates the station
  loop.serverPoint->setValue(true);
  REQUIRE_FALSE(Loop::on(standbyPoint));
  started->disconnect();
  REQUIRE(waitFor([&standby]() { return standby->isStarted(); }));
  REQUIRE(waitFor([&standbyPoint]() { return Loop::on(standbyPoint); }));

  // no automatic switch-back: the reopened connection stays stopped
  started->connect();
  REQUIRE(waitFor([&started]() { return started->isOpen(); }));
  pause(400);
  REQUIRE_FALSE(started->isStarted());
  REQUIRE(standby->isStarted());
  REQUIRE(loop.server->getActiveConnectionCount() == 1);
}

TEST_CASE("G2: manual switch-over with activate",
          "[client][redundancy][conformance]") {
  Loop loop(26312);
  loop.start();
  auto started = loop.a->isStarted() ? loop.a : loop.b;
  auto standby = started == loop.a ? loop.b : loop.a;

  REQUIRE(started->activate(1000)); // already started

  // rule 5: STOPDT on the started connection first, so the server does not
  // close it, then STARTDT on the new one
  REQUIRE(standby->activate(3000));
  REQUIRE(standby->isStarted());
  REQUIRE_FALSE(started->isStarted());
  pause(300);
  REQUIRE(started->isOpen());
  REQUIRE(loop.server->getOpenConnectionCount() == 2);
  REQUIRE(loop.server->getActiveConnectionCount() == 1);

  // and back
  REQUIRE(started->activate(3000));
  REQUIRE_FALSE(standby->isStarted());
  pause(300);
  REQUIRE(standby->isOpen());
}
