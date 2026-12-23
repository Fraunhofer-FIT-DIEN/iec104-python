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
 * @file test_counter_freeze.cpp
 * @brief counter freeze, reset, sequence number and flags (tickets D3, D4)
 *
 * @package iec104-python
 * @namespace tests
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <climits>
#include <memory>
#include <stdexcept>

#include "Server.h"
#include "object/DataPoint.h"
#include "object/Information.h"
#include "object/Station.h"
#include "remote/message/OutgoingMessage.h"
#include "transformer/Type.h"

using Object::BinaryCounterInfo;

TEST_CASE("D3: never frozen counters report the running value",
          "[counter][D3]") {
  auto info = BinaryCounterInfo::create(42, LimitedUInt5(7),
                                        BinaryCounterQuality::Invalid);
  REQUIRE_FALSE(info->getFrozenValue().has_value());
  const auto reading = info->getReported();
  REQUIRE(reading.value == 42);
  REQUIRE(reading.sequence.get() == 7);
  REQUIRE(reading.quality == BinaryCounterQuality::Invalid);
}

TEST_CASE("D3: freeze, freeze with reset, reset", "[counter][D3]") {
  auto info = BinaryCounterInfo::create(100, LimitedUInt5(31));

  info->freeze(false);
  REQUIRE(info->getFrozenValue() == 100);
  auto reading = info->getReported();
  REQUIRE(reading.value == 100);
  REQUIRE(reading.sequence.get() == 0); // modulo 32
  REQUIRE(reading.quality == BinaryCounterQuality::None);

  // the frozen value persists while the running value moves on
  info->setValue(int32_t{150});
  REQUIRE(info->getReported().value == 100);
  REQUIRE(info->getCounter() == 150);

  info->freeze(true);
  reading = info->getReported();
  REQUIRE(reading.value == 150);
  REQUIRE(reading.sequence.get() == 1);
  REQUIRE(info->getCounter() == 0);

  // the reset is announced with CA on the next frozen reading
  info->setValue(int32_t{5});
  info->freeze(false);
  reading = info->getReported();
  REQUIRE(reading.value == 5);
  REQUIRE(reading.sequence.get() == 2);
  REQUIRE(reading.quality == BinaryCounterQuality::Adjusted);
  // and only once
  info->freeze(false);
  REQUIRE(info->getReported().quality == BinaryCounterQuality::None);

  info->reset();
  REQUIRE(info->getCounter() == 0);
  REQUIRE(info->getSequence().get() == 4);
  info->freeze(false);
  REQUIRE(info->getReported().quality == BinaryCounterQuality::Adjusted);
  REQUIRE(info->getReported().sequence.get() == 5);
}

TEST_CASE("D3: frozen flags are the application's flags or the computed ones",
          "[counter][D3]") {
  auto info = BinaryCounterInfo::create(INT32_MAX);
  // two's complement wrap: carry
  info->setValue(int32_t{INT32_MIN});
  info->setQuality(BinaryCounterQuality::Invalid);
  info->freeze(false);
  REQUIRE(info->getReported().quality ==
          (BinaryCounterQuality::Carry | BinaryCounterQuality::Invalid));
  // a normal decrease is no carry
  info->setValue(int32_t{10});
  info->setValue(int32_t{3});
  info->setQuality(BinaryCounterQuality::Adjusted); // set by the application
  info->freeze(false);
  REQUIRE(info->getReported().quality == BinaryCounterQuality::Adjusted);
}

TEST_CASE("D3: freeze state survives Point.info assignment", "[counter][D3]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);
  auto point = station->addPoint(1, BinaryCounterInfo::create(10));
  point->freezeCounter(true);
  point->setInfo(BinaryCounterInfo::create(77));
  auto info = std::dynamic_pointer_cast<BinaryCounterInfo>(point->getInfo());
  REQUIRE(info->getFrozenValue() == 10);
  REQUIRE(info->getCounter() == 77);
  // the pending reset flag was taken over as well
  point->freezeCounter(false);
  info = std::dynamic_pointer_cast<BinaryCounterInfo>(point->getInfo());
  REQUIRE(info->getReported().quality == BinaryCounterQuality::Adjusted);

  // the transmitted value is the frozen one
  auto msg = Remote::Message::OutgoingMessage::create(point);
  auto io = reinterpret_cast<IntegratedTotals>(msg->getInformationObject());
  REQUIRE(BinaryCounterReading_getValue(IntegratedTotals_getBCR(io)) == 77);

  auto single = station->addPoint(2, Object::SingleInfo::create(true));
  REQUIRE_THROWS_AS(single->freezeCounter(false), std::invalid_argument);
  REQUIRE_THROWS_AS(single->resetCounter(), std::invalid_argument);
}

TEST_CASE("D4: a frozen reading carries the time of the freeze",
          "[counter][D4]") {
  auto info = BinaryCounterInfo::create(5);
  REQUIRE_FALSE(info->getReported().frozenAt.has_value());
  const auto before = std::chrono::system_clock::now();
  info->freeze(false);
  const auto after = std::chrono::system_clock::now();
  const auto at = info->getReported().frozenAt;
  REQUIRE(at.has_value());
  REQUIRE(at->getTime() >= before);
  REQUIRE(at->getTime() <= after);
}

TEST_CASE("D4: local freeze and transmit_on_freeze", "[counter][D4]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);
  auto counter = station->addPoint(1, BinaryCounterInfo::create(10));
  REQUIRE_FALSE(counter->isTransmitOnFreeze());
  counter->setTransmitOnFreeze(true);
  REQUIRE(counter->isTransmitOnFreeze());
  // no connection: the transmission is skipped, the freeze happens
  counter->freeze(true);
  auto info = std::dynamic_pointer_cast<BinaryCounterInfo>(counter->getInfo());
  REQUIRE(info->getFrozenValue() == 10);
  REQUIRE(info->getCounter() == 0);

  auto single = station->addPoint(2, Object::SingleInfo::create(true));
  REQUIRE_THROWS_AS(single->freeze(false), std::invalid_argument);
  REQUIRE_THROWS_AS(single->setTransmitOnFreeze(true), std::invalid_argument);
}
