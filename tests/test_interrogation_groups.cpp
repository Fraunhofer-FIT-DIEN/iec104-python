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
 * @file test_interrogation_groups.cpp
 * @brief station and group interrogation on the wire (ticket D2)
 *
 * @package iec104-python
 * @namespace tests
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <functional>
#include <mutex>
#include <set>
#include <thread>
#include <vector>

#include "Server.h"
#include "object/DataPoint.h"
#include "object/Information.h"
#include "object/Station.h"
#include "transformer/Type.h"

#include <pybind11/pybind11.h>

namespace py = pybind11;

namespace {

struct Frame {
  int type;
  int cot;
  bool negative;
  int ca;
  std::vector<int> ioas;
};

struct Recorder {
  std::mutex mutex;
  std::vector<Frame> frames;

  static bool handler(void *parameter, int /*address*/, CS101_ASDU asdu) {
    auto *self = static_cast<Recorder *>(parameter);
    Frame frame{static_cast<int>(CS101_ASDU_getTypeID(asdu)),
                static_cast<int>(CS101_ASDU_getCOT(asdu)),
                CS101_ASDU_isNegative(asdu),
                CS101_ASDU_getCA(asdu),
                {}};
    for (int i = 0; i < CS101_ASDU_getNumberOfElements(asdu); ++i) {
      InformationObject io = CS101_ASDU_getElement(asdu, i);
      if (io) {
        frame.ioas.push_back(InformationObject_getObjectAddress(io));
        InformationObject_destroy(io);
      }
    }
    std::lock_guard<std::mutex> const lock(self->mutex);
    self->frames.push_back(frame);
    return true;
  }

  std::size_t count() {
    std::lock_guard<std::mutex> const lock(mutex);
    return frames.size();
  }

  std::vector<Frame> take() {
    std::lock_guard<std::mutex> const lock(mutex);
    auto out = frames;
    frames.clear();
    return out;
  }
};

bool waitFor(const std::function<bool()> &predicate, const int timeout_ms) {
  py::gil_scoped_release const release;
  const auto end =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
  while (std::chrono::steady_clock::now() < end) {
    if (predicate()) {
      return true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  return predicate();
}

/// frames until (and including) the ACT_TERM of the given number of stations
std::vector<Frame> collect(Recorder &rec, const int terminations) {
  REQUIRE(waitFor(
      [&]() {
        std::lock_guard<std::mutex> const lock(rec.mutex);
        int seen = 0;
        for (const auto &f : rec.frames) {
          seen += (f.cot == CS101_COT_ACTIVATION_TERMINATION ||
                   (f.cot == CS101_COT_ACTIVATION_CON && f.negative) ||
                   f.cot == CS101_COT_DEACTIVATION_CON)
                      ? 1
                      : 0;
        }
        return seen >= terminations;
      },
      8000));
  waitFor([]() { return false; }, 150);
  return rec.take();
}

std::set<int> dataIoas(const std::vector<Frame> &frames, const int cot) {
  std::set<int> out;
  for (const auto &f : frames) {
    if (f.cot == cot && f.type < C_SC_NA_1) {
      out.insert(f.ioas.begin(), f.ioas.end());
    }
  }
  return out;
}

} // namespace

TEST_CASE("D2: station and group interrogation",
          "[loopback][server][interrogation][D2]") {
  const uint_fast16_t port = 26216;
  auto server = Server::create("127.0.0.1", port, 50, 10000, 8);
  server->setAutoEndOfInitialization(false); // raw peer: no M_EI_NA_1 (D8)
  auto st5 = server->addStation(5);
  auto st6 = server->addStation(6);

  auto a = st5->addPoint(1, Object::SingleInfo::create(true), true);
  auto b = st5->addPoint(2, Object::ShortInfo::create(1.0f));
  auto c = st5->addPoint(3, Object::SingleInfo::create(false));
  auto counter = st5->addPoint(4, Transformer::fromType(M_IT_NA_1));
  auto hidden = st5->addPoint(5, Object::SingleInfo::create(true));
  a->setGroups({1, 3});
  b->setGroups({3});
  counter->setGroups({1}); // counter group, never part of an interrogation
  hidden->setGroups({3});
  hidden->setInterrogationEnabled(false);
  st6->addPoint(1, Object::DoubleInfo::create(IEC60870_DOUBLE_POINT_ON));

  REQUIRE_NOTHROW(server->start());
  Recorder rec;
  CS104_Connection con = CS104_Connection_create("127.0.0.1", port);
  CS104_Connection_setASDUReceivedHandler(con, &Recorder::handler, &rec);
  bool connected = false;
  {
    py::gil_scoped_release const release;
    connected = CS104_Connection_connect(con);
  }
  REQUIRE(connected);
  CS104_Connection_sendStartDT(con);
  REQUIRE(waitFor([&]() { return server->hasActiveConnections(); }, 8000));

  SECTION("station interrogation, no time tag, disabled point skipped") {
    CS104_Connection_sendInterrogationCommand(con, CS101_COT_ACTIVATION, 5,
                                              IEC60870_QOI_STATION);
    auto frames = collect(rec, 1);
    REQUIRE(frames.front().cot == CS101_COT_ACTIVATION_CON);
    REQUIRE_FALSE(frames.front().negative);
    REQUIRE(frames.back().cot == CS101_COT_ACTIVATION_TERMINATION);
    REQUIRE(dataIoas(frames, CS101_COT_INTERROGATED_BY_STATION) ==
            std::set<int>{1, 2, 3});
    for (const auto &f : frames) {
      REQUIRE(f.ca == 5);
      if (f.cot == CS101_COT_INTERROGATED_BY_STATION) {
        REQUIRE((f.type == M_SP_NA_1 || f.type == M_ME_NC_1));
      }
    }
  }

  SECTION("group 3: members with COT 23") {
    CS104_Connection_sendInterrogationCommand(con, CS101_COT_ACTIVATION, 5,
                                              IEC60870_QOI_STATION + 3);
    auto frames = collect(rec, 1);
    REQUIRE(frames.front().cot == CS101_COT_ACTIVATION_CON);
    REQUIRE(dataIoas(frames, CS101_COT_INTERROGATED_BY_GROUP_3) ==
            std::set<int>{1, 2});
    REQUIRE(dataIoas(frames, CS101_COT_INTERROGATED_BY_STATION).empty());
  }

  SECTION("group 1: counters are not interrogated") {
    CS104_Connection_sendInterrogationCommand(con, CS101_COT_ACTIVATION, 5,
                                              IEC60870_QOI_STATION + 1);
    auto frames = collect(rec, 1);
    REQUIRE(dataIoas(frames, CS101_COT_INTERROGATED_BY_GROUP_1) ==
            std::set<int>{1});
  }

  SECTION("empty group still gets ACT_CON and ACT_TERM") {
    CS104_Connection_sendInterrogationCommand(con, CS101_COT_ACTIVATION, 5,
                                              IEC60870_QOI_GROUP_16);
    auto frames = collect(rec, 1);
    REQUIRE(frames.size() == 2);
    REQUIRE(frames[0].cot == CS101_COT_ACTIVATION_CON);
    REQUIRE_FALSE(frames[0].negative);
    REQUIRE(frames[1].cot == CS101_COT_ACTIVATION_TERMINATION);
  }

  SECTION("global common address: one sequence per station") {
    CS104_Connection_sendInterrogationCommand(con, CS101_COT_ACTIVATION,
                                              IEC60870_GLOBAL_COMMON_ADDRESS,
                                              IEC60870_QOI_STATION);
    auto frames = collect(rec, 2);
    // ACT_CON(ca) .. data(ca) .. ACT_TERM(ca), stations one after another
    int current = -1;
    std::set<int> finished;
    for (const auto &f : frames) {
      if (f.cot == CS101_COT_ACTIVATION_CON) {
        REQUIRE(current == -1);
        current = f.ca;
      } else if (f.cot == CS101_COT_ACTIVATION_TERMINATION) {
        REQUIRE(f.ca == current);
        finished.insert(current);
        current = -1;
      } else {
        REQUIRE(f.ca == current);
      }
    }
    REQUIRE(finished == std::set<int>{5, 6});
  }

  SECTION("undefined qualifier is refused") {
    CS104_Connection_sendInterrogationCommand(con, CS101_COT_ACTIVATION, 5, 37);
    auto frames = collect(rec, 1);
    REQUIRE(frames.size() == 1);
    REQUIRE(frames[0].cot == CS101_COT_ACTIVATION_CON);
    REQUIRE(frames[0].negative);
  }

  SECTION("deactivation is refused") {
    CS104_Connection_sendInterrogationCommand(con, CS101_COT_DEACTIVATION, 5,
                                              IEC60870_QOI_STATION + 2);
    auto frames = collect(rec, 1);
    REQUIRE(frames.size() == 1);
    REQUIRE(frames[0].cot == CS101_COT_DEACTIVATION_CON);
    REQUIRE(frames[0].negative);
  }

  {
    py::gil_scoped_release const release;
    CS104_Connection_destroy(con);
  }
  server->stop();
}
