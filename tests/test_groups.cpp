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
 *
 * @file test_groups.cpp
 * @brief interrogation and counter interrogation groups (ticket D1)
 *
 * @package iec104-python
 * @namespace tests
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <memory>
#include <stdexcept>
#include <thread>
#include <vector>

#include "Client.h"
#include "Server.h"
#include "object/DataPoint.h"
#include "object/Information.h"
#include "object/Station.h"
#include "remote/Connection.h"
#include "transformer/Type.h"

#include <pybind11/pybind11.h>

namespace py = pybind11;

TEST_CASE("D1: group membership round trip", "[groups][D1]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);
  auto a = station->addPoint(1, Object::SingleInfo::create(true));
  auto b = station->addPoint(2, Object::ShortInfo::create(1.0f));
  auto counter = station->addPoint(3, Transformer::fromType(M_IT_NA_1));

  REQUIRE(a->getGroups().empty());
  a->setGroups({3, 1, 3, 16});
  b->setGroups({3});
  counter->setGroups({4, 1});
  REQUIRE(a->getGroups() == std::vector<std::uint8_t>{1, 3, 16});
  REQUIRE(counter->getGroups() == std::vector<std::uint8_t>{1, 4});

  auto three = station->getGroup(3);
  REQUIRE(three.size() == 2);
  REQUIRE(three[0] == a);
  REQUIRE(three[1] == b);
  REQUIRE(station->getGroup(2).empty());
  REQUIRE(station->getGroup(1, true).size() == 1);
  REQUIRE(station->getGroup(1, true)[0] == counter);
  // separate storage: counter group 1 is not interrogation group 1
  REQUIRE(station->getGroup(1).size() == 1);
  REQUIRE(station->getGroup(1)[0] == a);

  // replace
  a->setGroups({2});
  REQUIRE(a->getGroups() == std::vector<std::uint8_t>{2});
  REQUIRE(station->getGroup(3).size() == 1);
  a->setGroups({});
  REQUIRE(a->getGroups().empty());
}

TEST_CASE("D1: group validation", "[groups][D1]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);
  auto status = station->addPoint(1, Object::SingleInfo::create(true));
  auto counter = station->addPoint(2, Transformer::fromType(M_IT_NA_1));
  auto event = station->addPoint(3, Transformer::fromType(M_EP_TD_1));
  auto command = station->addPoint(4, Object::SingleCmd::create(true));

  REQUIRE_THROWS_AS(status->setGroups({0}), std::invalid_argument);
  REQUIRE_THROWS_AS(status->setGroups({17}), std::invalid_argument);
  REQUIRE_THROWS_AS(counter->setGroups({5}), std::invalid_argument);
  REQUIRE_THROWS_AS(event->setGroups({1}), std::invalid_argument);
  REQUIRE_THROWS_AS(command->setGroups({1}), std::invalid_argument);
  // a rejected assignment keeps the previous memberships
  status->setGroups({5});
  REQUIRE_THROWS_AS(status->setGroups({6, 99}), std::invalid_argument);
  REQUIRE(status->getGroups() == std::vector<std::uint8_t>{5});

  REQUIRE_THROWS_AS(station->getGroup(0), std::invalid_argument);
  REQUIRE_THROWS_AS(station->getGroup(17), std::invalid_argument);
  REQUIRE_THROWS_AS(station->getGroup(5, true), std::invalid_argument);

  // client-side points have no groups
  auto client = Client::create(100, 1000);
  auto connection = client->addConnection("127.0.0.1", 2404, INIT_NONE);
  auto clStation = connection->addStation(1);
  auto clPoint = clStation->addPoint(1, Object::SingleInfo::create(true));
  REQUIRE_THROWS_AS(clPoint->setGroups({1}), std::invalid_argument);

  // a point of another station
  auto other = server->addStation(2);
  auto foreign = other->addPoint(1, Object::SingleInfo::create(true));
  REQUIRE_THROWS_AS(station->setPointGroups(foreign, {1}),
                    std::invalid_argument);
}

TEST_CASE("D1: removing a point clears its memberships", "[groups][D1]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);
  auto a = station->addPoint(1, Object::SingleInfo::create(true));
  a->setGroups({1, 2});
  REQUIRE(station->removePoint(1));
  REQUIRE(station->getGroup(1).empty());
  REQUIRE(station->getPointGroups(1).empty());
  REQUIRE_THROWS_AS(a->getGroups(), std::invalid_argument);
  // a new point at the same address starts without groups
  auto b = station->addPoint(1, Object::SingleInfo::create(true));
  REQUIRE(b->getGroups().empty());
}

TEST_CASE("D1: concurrent assignment and lookup", "[groups][D1]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);
  std::vector<std::shared_ptr<Object::DataPoint>> points;
  for (std::uint_fast32_t ioa = 1; ioa <= 32; ++ioa) {
    points.push_back(station->addPoint(ioa, Object::SingleInfo::create(true)));
  }
  std::atomic_bool failed{false};
  {
    py::gil_scoped_release const release;
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t) {
      threads.emplace_back([&, t]() {
        try {
          for (int i = 0; i < 200; ++i) {
            const auto &point = points[(t * 7 + i) % points.size()];
            point->setGroups({1 + (i % 16), 1 + ((i + t) % 16)});
            (void)station->getGroup(1 + (i % 16));
            (void)point->getGroups();
            if (i % 50 == 0) {
              (void)station->getPoints();
            }
          }
        } catch (...) {
          failed = true;
        }
      });
    }
    for (auto &thread : threads) {
      thread.join();
    }
  }
  REQUIRE_FALSE(failed.load());
  std::size_t memberships = 0;
  for (int group = 1; group <= 16; ++group) {
    memberships += station->getGroup(group).size();
  }
  REQUIRE(memberships >= points.size());
}
