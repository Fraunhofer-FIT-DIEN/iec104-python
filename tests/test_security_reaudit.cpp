/**
 * Copyright 2020-2026 Fraunhofer Institute for Applied Information Technology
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
 * @file test_security_reaudit.cpp
 * @brief regression tests for the re-audit Low findings of SECURITY.md
 * (L14-L26, tickets SEC-13..SEC-37 of SECURITY-PLAN.md)
 *
 * @package iec104-python
 * @namespace tests
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include <catch2/catch_test_macros.hpp>
#include <pybind11/chrono.h>
#include <pybind11/eval.h>
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <thread>
#include <vector>

#include "Client.h"
#include "ProtocolParameters.h"
#include "Server.h"
#include "mock_helpers.h"
#include "module/Callback.h"
#include "module/Shutdown.h"
#include "module/ThreadOwner.h"
#include "object/DataPoint.h"
#include "object/Information.h"
#include "object/Station.h"
#include "remote/Connection.h"
#include "remote/TransportSecurity.h"
#include "remote/message/Batch.h"
#include "remote/message/IncomingMessage.h"
#include "remote/message/OutgoingMessage.h"
#include "types.h"

namespace py = pybind11;
using namespace std::chrono_literals;

namespace {

sCS101_AppLayerParameters reauditAppLayerParameters() {
  return {.sizeOfTypeId = 1,
          .sizeOfVSQ = 1,
          .sizeOfCOT = 2,
          .originatorAddress = 0,
          .sizeOfCA = 2,
          .sizeOfIOA = 3,
          .maxSizeOfASDU = 249};
}

std::chrono::system_clock::time_point fromMs(const long long ms) {
  return std::chrono::system_clock::time_point(std::chrono::milliseconds(ms));
}

} // namespace

// --------------------------------------------------------------- SEC-25 L21
TEST_CASE("SEC-25: a replaced callable is released outside callback_mutex",
          "[security][reaudit][callback]") {
  Module::Callback<void> cb("Test.sec25", "() -> None");
  bool probed = false;
  bool probeResult = false;
  py::module_ main = py::module_::import("__main__");
  main.attr("_sec25_probe") = py::cpp_function([&]() {
    // used to re-lock the non-recursive callback_mutex held by reset()
    probeResult = cb.is_set();
    probed = true;
  });
  py::exec(R"(
class _Sec25Old:
    def __call__(self) -> None:
        pass
    def __del__(self):
        _sec25_probe()

def _sec25_new() -> None:
    pass
)");
  {
    py::object old = main.attr("_Sec25Old")();
    cb.reset(old);
  }
  py::object fresh = main.attr("_sec25_new");
  cb.reset(fresh);
  REQUIRE(probed);
  REQUIRE(probeResult);
  REQUIRE(cb.is_set());
  py::delattr(main, "_sec25_probe");
}

// --------------------------------------------------------------- SEC-32 L26
TEST_CASE("SEC-32: EventState ignores the reserved bit",
          "[security][reaudit][remote::message::incoming]") {
  static sCS101_AppLayerParameters params = reauditAppLayerParameters();
  sCP56Time2a time{};
  from_time_point(&time, fromMs(1600000000000LL));
  sCP16Time2a elapsed{};
  CP16Time2a_setEplapsedTimeInMs(&elapsed, 10);
  for (std::uint8_t const raw : {0b00000100, 0b00000110, 0b00000111}) {
    tSingleEvent event = raw; // RES bit (bit 2) set by the peer
    CS101_ASDU asdu = CS101_ASDU_create(&params, false, CS101_COT_SPONTANEOUS,
                                        0, 10, false, false);
    auto io =
        (InformationObject)EventOfProtectionEquipmentWithCP56Time2a_create(
            nullptr, 7, &event, &elapsed, &time);
    CS101_ASDU_addInformationObject(asdu, io);
    InformationObject_destroy(io);
    auto message = Remote::Message::IncomingMessage::create(asdu, &params);
    CS101_ASDU_destroy(asdu);
    message->first();
    auto info = std::dynamic_pointer_cast<Object::ProtectionEquipmentEventInfo>(
        message->getInfo());
    REQUIRE(info);
    auto const state = static_cast<int>(info->getState());
    REQUIRE(state == (raw & 0b011));
  }
}

// --------------------------------------------------------------- SEC-34 L26
TEST_CASE("SEC-34: unsupported peer types are not logged to stderr",
          "[security][reaudit][remote::message::incoming]") {
  static sCS101_AppLayerParameters params = reauditAppLayerParameters();
  CS101_ASDU asdu = CS101_ASDU_create(&params, false, CS101_COT_ACTIVATION, 0,
                                      10, false, false);
  auto io = (InformationObject)ResetProcessCommand_create(nullptr, 0, 1);
  CS101_ASDU_addInformationObject(asdu, io);
  InformationObject_destroy(io);
  std::stringstream captured;
  auto *const old = std::cerr.rdbuf(captured.rdbuf());
  std::shared_ptr<Remote::Message::IncomingMessage> message;
  try {
    message = Remote::Message::IncomingMessage::create(asdu, &params);
  } catch (...) {
  }
  std::cerr.rdbuf(old);
  CS101_ASDU_destroy(asdu);
  REQUIRE(message);
  REQUIRE(captured.str().empty());
}

// --------------------------------------------------------------- SEC-35 L26
TEST_CASE("SEC-35: Batch counts more than 255 points",
          "[security][reaudit][batch]") {
  auto server = Server::create("127.0.0.1", 2404, 100);
  auto station = server->addStation(10);
  auto batch = Remote::Message::Batch::create(CS101_COT_SPONTANEOUS);
  for (std::uint_fast32_t ioa = 1; ioa <= 300; ++ioa) {
    batch->addPoint(station->addPoint(ioa, M_SP_NA_1));
    if (ioa == 255 || ioa == 256 || ioa == 300) {
      REQUIRE(batch->getNumberOfObjects() == ioa);
    }
  }
}

// --------------------------------------------------------------- SEC-36 L26
TEST_CASE("SEC-36: diagnostics name the concrete Information type",
          "[security][reaudit][object::information]") {
  std::shared_ptr<Object::Information> info =
      Object::DoubleInfo::create(IEC60870_DOUBLE_POINT_ON);
  REQUIRE(info->name() == "DoubleInfo");
  std::shared_ptr<Object::Information> cmd =
      Object::StepCmd::create(IEC60870_STEP_HIGHER);
  REQUIRE(cmd->name() == "StepCmd");

  auto server = Server::create("127.0.0.1", 2404, 100);
  auto point = server->addStation(10)->addPoint(1, M_SP_NA_1);
  try {
    point->setInfo(info);
    FAIL("setInfo accepted a mismatching type");
  } catch (const std::invalid_argument &e) {
    REQUIRE(std::string(e.what()).find("but is DoubleInfo") !=
            std::string::npos);
  }
}

// --------------------------------------------------------------- SEC-13 L14
TEST_CASE("SEC-13: peer timestamps outside 2000..2099 do not drop an ASDU",
          "[security][reaudit][remote::message::incoming]") {
  static sCS101_AppLayerParameters params = reauditAppLayerParameters();
  sCP56Time2a valid{};
  from_time_point(&valid, fromMs(1600000000000LL));
  sCP56Time2a zero{}; // device without time sync: decodes to 1999-11-30
  zero.encodedValue[2] |= 0x80; // IV
  sCP56Time2a future{};
  from_time_point(&future, fromMs(1600000000000LL));
  future.encodedValue[6] = 120; // decodes to 2120

  CS101_ASDU asdu =
      CS101_ASDU_create(&params, false, CS101_COT_REQUEST, 0, 10, false, false);
  CS101_ASDU_setTypeID(asdu, M_SP_TB_1);
  sCP56Time2a *const times[] = {&zero, &future, &valid};
  for (int ioa = 1; ioa <= 3; ++ioa) {
    auto io = (InformationObject)SinglePointWithCP56Time2a_create(
        nullptr, ioa, true, 0, times[ioa - 1]);
    CS101_ASDU_addInformationObject(asdu, io);
    InformationObject_destroy(io);
  }
  std::shared_ptr<Remote::Message::IncomingMessage> message;
  REQUIRE_NOTHROW(message =
                      Remote::Message::IncomingMessage::create(asdu, &params));
  CS101_ASDU_destroy(asdu);

  std::vector<std::shared_ptr<Object::Information>> infos;
  message->first();
  while (message->next()) { // the first next() yields element 0
    infos.push_back(message->getInfo());
  }
  REQUIRE(infos.size() == 3);
  for (auto &info : infos) {
    REQUIRE(info->isReadonly());
    REQUIRE(info->getRecordedAt().has_value());
  }
  REQUIRE(infos[0]->getRecordedAt().value() < fromMs(946684800000LL));
  REQUIRE(infos[1]->getRecordedAt().value() >= fromMs(4102444800000LL));
  REQUIRE(infos[2]->getRecordedAt().value() == fromMs(1600000000000LL));

  // encode side is still validated
  sCP56Time2a out{};
  REQUIRE_THROWS_AS(from_time_point(&out, infos[0]->getRecordedAt().value()),
                    std::invalid_argument);
  // so is user input
  REQUIRE_THROWS_AS(
      Object::SingleInfo::create(true, Quality::None, fromMs(946684799999LL)),
      std::invalid_argument);
}

// ---------------------------------------------------------- SEC-15/16 L16
namespace {

/// runs one C_IC / C_CI request through the handler, returns the peer state
Test::MockPeerState runInterrogation(const IEC60870_5_TypeID type,
                                     const CS101_CauseOfTransmission cot,
                                     const std::uint8_t qualifier,
                                     const bool freezeEnabled = false) {
  auto server = Server::create("127.0.0.1", 2532, 100);
  server->setCounterFreezeEnabled(freezeEnabled);
  auto station = server->addStation(1);
  station->addPoint(11, M_IT_NA_1);
  station->addPoint(12, M_SP_NA_1);
  server->start(); // sendBatch() only sends while the server is enabled

  Test::MockPeerState state;
  sIPeerConnection peer = Test::makeMockPeer(state);
  IMasterConnection mock = &peer;
  Server::connectionEventHandler(server->getCallbackKey(), mock,
                                 CS104_CON_EVENT_ACTIVATED);
  CS101_ASDU asdu = Test::makeASDU(type, 0, cot, 0, 1);
  auto io = type == C_IC_NA_1
                ? (InformationObject)InterrogationCommand_create(nullptr, 0,
                                                                 qualifier)
                : (InformationObject)CounterInterrogationCommand_create(
                      nullptr, 0, qualifier);
  CS101_ASDU_addInformationObject(asdu, io);
  InformationObject_destroy(io);
  if (type == C_IC_NA_1) {
    REQUIRE(Server::interrogationHandler(server->getCallbackKey(), mock, asdu,
                                         qualifier));
  } else {
    REQUIRE(Server::counterInterrogationHandler(server->getCallbackKey(), mock,
                                                asdu, qualifier));
  }
  CS101_ASDU_destroy(asdu);
  server->stop();
  return state;
}

bool onlyNegative(const Test::MockPeerState &state,
                  const CS101_CauseOfTransmission cot) {
  return state.sendASDU_count == 1 && state.cot.at(0) == cot &&
         state.negative.at(0);
}

} // namespace

TEST_CASE("SEC-15: unsupported counter interrogation qualifiers are refused",
          "[security][reaudit][server][counter]") {
  // RQT 1..5 x FRZ 0..3, plus "no counter" (0) and reserved RQTs; D3: groups
  // are read, freeze and reset only with counter_freeze_enabled
  for (const bool enabled : {false, true}) {
    for (int frz = 0; frz < 4; ++frz) {
      for (int rqt : {0, 1, 2, 3, 4, 5, 6, 37, 63}) {
        auto const qcc = static_cast<std::uint8_t>((frz << 6) | rqt);
        auto const state =
            runInterrogation(C_CI_NA_1, CS101_COT_ACTIVATION, qcc, enabled);
        INFO("rqt=" << rqt << " frz=" << frz << " enabled=" << enabled);
        const bool validRqt = rqt >= 1 && rqt <= IEC60870_QCC_RQT_GENERAL;
        if (!validRqt || (frz != 0 && !enabled)) {
          REQUIRE(onlyNegative(state, CS101_COT_ACTIVATION_CON));
        } else if (frz != 0) {
          // freeze/reset: ACT_CON only
          REQUIRE(state.sendASDU_count == 1);
          REQUIRE(state.cot.at(0) == CS101_COT_ACTIVATION_CON);
          REQUIRE_FALSE(state.negative.at(0));
        } else if (rqt == IEC60870_QCC_RQT_GENERAL) {
          // ACT_CON, counter dump, ACT_TERM
          REQUIRE(state.sendASDU_count == 3);
          REQUIRE(state.cot.at(0) == CS101_COT_ACTIVATION_CON);
          REQUIRE_FALSE(state.negative.at(0));
          REQUIRE(state.cot.at(1) == CS101_COT_REQUESTED_BY_GENERAL_COUNTER);
          REQUIRE(state.cot.at(2) == CS101_COT_ACTIVATION_TERMINATION);
        } else {
          // empty counter group: ACT_CON and ACT_TERM without data
          REQUIRE(state.sendASDU_count == 2);
          REQUIRE(state.cot.at(0) == CS101_COT_ACTIVATION_CON);
          REQUIRE_FALSE(state.negative.at(0));
          REQUIRE(state.cot.at(1) == CS101_COT_ACTIVATION_TERMINATION);
        }
      }
    }
  }
}

TEST_CASE("SEC-16: interrogation DEACTIVATION gets a negative DEACT_CON",
          "[security][reaudit][server][interrogation]") {
  REQUIRE(onlyNegative(
      runInterrogation(C_IC_NA_1, CS101_COT_DEACTIVATION, IEC60870_QOI_STATION),
      CS101_COT_DEACTIVATION_CON));
  // C_CI defines no DEACTIVATION (COT 6, 7, 10, 44..47): already refused as
  // invalid COT by getValidMessage(), never answered with a counter dump
  auto const ci = runInterrogation(C_CI_NA_1, CS101_COT_DEACTIVATION,
                                   IEC60870_QCC_RQT_GENERAL);
  REQUIRE(ci.sendASDU_count >= 1);
  for (std::size_t i = 0; i < ci.cot.size(); ++i) {
    REQUIRE(ci.negative.at(i));
    REQUIRE(ci.cot.at(i) != CS101_COT_REQUESTED_BY_GENERAL_COUNTER);
  }
  // activations are unchanged
  auto const ic =
      runInterrogation(C_IC_NA_1, CS101_COT_ACTIVATION, IEC60870_QOI_STATION);
  REQUIRE(ic.sendASDU_count == 3);
  REQUIRE(ic.cot.at(0) == CS101_COT_ACTIVATION_CON);
  REQUIRE_FALSE(ic.negative.at(0));
  REQUIRE(ic.cot.at(1) == CS101_COT_INTERROGATED_BY_STATION);
  REQUIRE(ic.cot.at(2) == CS101_COT_ACTIVATION_TERMINATION);
}

// --------------------------------------------------------------- SEC-26 L22
TEST_CASE("SEC-26: a TransportSecurity is bound to one role",
          "[security][reaudit][remote::TransportSecurity]") {
  using Role = Remote::TransportSecurity::Role;
  {
    auto ts = Remote::TransportSecurity::create(false, false);
    auto const config = ts->get(Role::SERVER);
    REQUIRE(config != nullptr);
    // same role may share the instance
    REQUIRE(ts->get(Role::SERVER) == config);
    // cross role reuse is refused before the configuration is touched
    REQUIRE_THROWS_AS(ts->get(Role::CLIENT), std::invalid_argument);
    REQUIRE(ts->get(Role::SERVER) == config);
  }
  {
    auto ts = Remote::TransportSecurity::create(false, false);
    REQUIRE_NOTHROW(ts->get(Role::CLIENT));
    REQUIRE_THROWS_AS(ts->get(Role::SERVER), std::invalid_argument);
  }
  {
    // the same through the public constructors
    auto ts = Remote::TransportSecurity::create(false, false);
    auto server = Server::create("127.0.0.1", 19998, 100, 10000, 0, ts);
    REQUIRE_THROWS_AS(Client::create(100, 10000, ts), std::invalid_argument);
    auto second = Server::create("127.0.0.1", 19999, 100, 10000, 0, ts);
    REQUIRE(second);
  }
  {
    auto ts = Remote::TransportSecurity::create(false, false);
    auto client = Client::create(100, 10000, ts);
    REQUIRE_THROWS_AS(Server::create("127.0.0.1", 19998, 100, 10000, 0, ts),
                      std::invalid_argument);
    REQUIRE(Client::create(100, 10000, ts));
  }
}

// --------------------------------------------------------------- SEC-27 L23
TEST_CASE("SEC-27: TLS setters accept only declared enum members",
          "[security][reaudit][remote::TransportSecurity]") {
  auto ts = Remote::TransportSecurity::create(false, false);
  // c104.TlsVersion(8) / (-1): rejected as integers, before a
  // TLSConfigVersion exists (holding 8 in it would be undefined behaviour)
  REQUIRE_THROWS_AS(Remote::TransportSecurity::versionFromInt(8),
                    std::invalid_argument);
  REQUIRE_THROWS_AS(Remote::TransportSecurity::versionFromInt(-1),
                    std::invalid_argument);
  REQUIRE(Remote::TransportSecurity::versionFromInt(7) == TLS_VERSION_TLS_1_3);
  // the existing floor and valid ranges are unchanged
  REQUIRE_THROWS_AS(ts->setVersion(TLS_VERSION_TLS_1_1, TLS_VERSION_TLS_1_3),
                    std::invalid_argument);
  REQUIRE_NOTHROW(ts->setVersion(TLS_VERSION_TLS_1_2, TLS_VERSION_TLS_1_3));
  REQUIRE_NOTHROW(
      ts->setVersion(TLS_VERSION_NOT_SELECTED, TLS_VERSION_NOT_SELECTED));

  auto const good = TLSCipherSuite::ECDHE_RSA_WITH_AES_128_GCM_SHA256;
  REQUIRE(Remote::TransportSecurity::isKnownCipherSuite(good));
  REQUIRE_FALSE(Remote::TransportSecurity::isKnownCipherSuite(
      static_cast<TLSCipherSuite>(0)));
  // 0 used to terminate the list and silently drop the following suites
  REQUIRE_THROWS_AS(
      ts->setCipherSuites({good, static_cast<TLSCipherSuite>(0), good}),
      std::invalid_argument);
  REQUIRE_THROWS_AS(ts->setCipherSuites({static_cast<TLSCipherSuite>(0x7777)}),
                    std::invalid_argument);
  REQUIRE_THROWS_AS(ts->setCipherSuites({TLSCipherSuite::RSA_WITH_NULL_SHA}),
                    std::invalid_argument);
  REQUIRE_NOTHROW(ts->setCipherSuites({good}));
}

// --------------------------------------------------------------- SEC-28 L23
TEST_CASE("SEC-28: hostnames with NUL or more than 255 bytes are rejected",
          "[security][reaudit][remote::TransportSecurity]") {
  auto ts = Remote::TransportSecurity::create(false, false);
  REQUIRE_THROWS_AS(
      ts->setHostnameVerification(std::string("good.example\0evil", 17)),
      std::invalid_argument);
  REQUIRE_THROWS_AS(ts->setHostnameVerification(std::string(256, 'a')),
                    std::invalid_argument);
  // the byte limit counts UTF-8 bytes, not characters: 128 x U+00E4
  std::string umlauts;
  for (int i = 0; i < 128; ++i) {
    umlauts += "\xc3\xa4";
  }
  REQUIRE_THROWS_AS(ts->setHostnameVerification(umlauts),
                    std::invalid_argument);
  REQUIRE_NOTHROW(ts->setHostnameVerification(std::string(255, 'a')));
  REQUIRE_NOTHROW(ts->setHostnameVerification(std::string("localhost")));
}

// --------------------------------------------------------------- SEC-29 L24
namespace {

std::shared_ptr<Remote::Message::IncomingMessage>
makeScaledSetpoint(sCS101_AppLayerParameters &params, const int value) {
  CS101_ASDU asdu = CS101_ASDU_create(&params, false, CS101_COT_ACTIVATION, 0,
                                      10, false, false);
  auto io = (InformationObject)SetpointCommandScaled_create(nullptr, 11, value,
                                                            false, 0);
  CS101_ASDU_addInformationObject(asdu, io);
  auto message = Remote::Message::IncomingMessage::create(asdu, &params);
  InformationObject_destroy(io);
  CS101_ASDU_destroy(asdu);
  message->first();
  return message;
}

} // namespace

TEST_CASE("SEC-29: concurrent commands cannot leave a rejected value behind",
          "[security][reaudit][object::point][on_receive]") {
  static sCS101_AppLayerParameters params = reauditAppLayerParameters();
  py::exec(R"(
import time
import c104

def _sec29_cb(point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage) -> c104.ResponseState:
    seen = int(point.value)
    time.sleep(0.02)  # let the other master interleave
    # accept 1, reject everything else
    return c104.ResponseState.SUCCESS if seen == 1 and int(point.value) == 1 else c104.ResponseState.FAILURE
)");
  py::object cb = py::module_::import("__main__").attr("_sec29_cb");

  auto server = Server::create("127.0.0.1", 2404, 100);
  auto point = server->addStation(10)->addPoint(11, C_SE_NB_1);
  point->setOnReceiveCallback(cb);
  auto accepted = makeScaledSetpoint(params, 1);
  auto rejected = makeScaledSetpoint(params, 2);

  for (int round = 0; round < 6; ++round) {
    point->setInfo(Object::ScaledCmd::create(LimitedInt16(0)));
    std::atomic<int> resA{-1};
    std::atomic<int> resR{-1};
    {
      py::gil_scoped_release const release;
      auto runA = [&] { resA = point->onReceive(accepted); };
      auto runR = [&] { resR = point->onReceive(rejected); };
      // alternate who starts first
      std::thread first(round % 2 ? std::function<void()>(runA)
                                  : std::function<void()>(runR));
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
      std::thread second(round % 2 ? std::function<void()>(runR)
                                   : std::function<void()>(runA));
      first.join();
      second.join();
    }
    INFO("round " << round);
    REQUIRE(resA.load() == RESPONSE_STATE_SUCCESS);
    REQUIRE(resR.load() == RESPONSE_STATE_FAILURE);
    REQUIRE(std::get<LimitedInt16>(point->getValue()).get() == 1);
  }
}

// --------------------------------------------------------------- SEC-30 L25
TEST_CASE("SEC-30: messages encode from a private, locked snapshot",
          "[security][reaudit][object::information]") {
  auto server = Server::create("127.0.0.1", 2404, 100);
  auto point = server->addStation(10)->addPoint(11, M_ME_NB_1);
  point->setInfo(Object::ScaledInfo::create(LimitedInt16(0)));

  // the message owns an independent copy of the point's information
  auto message = Remote::Message::OutgoingMessage::create(point);
  REQUIRE(message->getInfo());
  REQUIRE(message->getInfo().get() != point->getInfo().get());

  // concurrent writer vs. encoder (meaningful under TSan, functional here):
  // every encoded value must be one that was actually assigned
  std::atomic<bool> stop{false};
  std::atomic<int> bad{0};
  {
    py::gil_scoped_release const release;
    std::thread writer([&] {
      auto info = point->getInfo();
      for (int i = 0; i < 20000 && !stop.load(); ++i) {
        info->setValue(LimitedInt16(i % 2 ? 1000 : -1000));
      }
    });
    for (int i = 0; i < 2000; ++i) {
      auto m = Remote::Message::OutgoingMessage::create(point);
      auto const v = std::get<LimitedInt16>(m->getInfo()->getValue()).get();
      if (v != 0 && v != 1000 && v != -1000) {
        bad++;
      }
    }
    stop = true;
    writer.join();
  }
  REQUIRE(bad.load() == 0);
}

// --------------------------------------------------------------- SEC-31 L25
TEST_CASE("SEC-31: changing the originator address keeps the connection",
          "[security][reaudit][connection]") {
  auto client = Client::create(100, 1000);
  auto connection = client->addConnection("127.0.0.1", 2404);
  REQUIRE(connection);
  for (int oa : {0, 7, 255, 7}) {
    connection->setOriginatorAddress(static_cast<std::uint_fast8_t>(oa));
    REQUIRE(connection->getOriginatorAddress() == oa);
  }
}

// --------------------------------------------------------------- SEC-18 L18
namespace {

/// wait (without the GIL) until @p pred holds or @p timeout passed
template <typename Pred>
bool waitFor(Pred pred, const std::chrono::milliseconds timeout) {
  auto const end = std::chrono::steady_clock::now() + timeout;
  while (!pred()) {
    if (std::chrono::steady_clock::now() >= end) {
      return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return true;
}

} // namespace

TEST_CASE("SEC-18: concurrent start/stop is serialized",
          "[security][reaudit][server][client][lifecycle]") {
  auto server = Server::create("127.0.0.1", 2533, 100);
  auto client = Client::create(100, 1000);
  {
    py::gil_scoped_release const release;
    auto hammer = [](auto &&target, const bool starting) {
      for (int i = 0; i < 100; ++i) {
        if (starting) {
          target->start();
        } else {
          target->stop();
        }
      }
    };
    std::thread s1([&] { hammer(server, true); });
    std::thread s2([&] { hammer(server, false); });
    std::thread c1([&] { hammer(client, true); });
    std::thread c2([&] { hammer(client, false); });
    s1.join();
    s2.join();
    c1.join();
    c2.join();

    // whatever the interleaving: a final stop/start/stop cycle is consistent
    server->stop();
    REQUIRE_FALSE(server->isRunning());
    REQUIRE_NOTHROW(server->start());
    REQUIRE(server->isRunning());
    server->stop();
    REQUIRE_FALSE(server->isRunning());

    client->stop();
    client->start();
    REQUIRE(client->isRunning());
    client->stop();
    REQUIRE_FALSE(client->isRunning());
  }
}

// --------------------------------------------------------------- SEC-19 L19
TEST_CASE("SEC-19: an explicit disconnect cancels a queued reconnect",
          "[security][reaudit][connection][lifecycle]") {
  auto client = Client::create(100, 1000);
  // nothing listens here: the connect fails and a reconnect is queued
  auto connection = client->addConnection("127.0.0.1", 2534);
  connection->getParameters()->setConnectionTimeout(1);
  {
    py::gil_scoped_release const release;
    client->start();
    REQUIRE(waitFor(
        [&] { return connection->getState() == CLOSED_AWAIT_RECONNECT; },
        std::chrono::milliseconds(10000)));
    connection->disconnect();
    REQUIRE(connection->getState() == CLOSED);
    // the reconnect queued 1000 ms after the failure must not reopen it
    std::this_thread::sleep_for(std::chrono::milliseconds(1500));
    REQUIRE(connection->getState() == CLOSED);
    // an explicit connect still works afterwards
    connection->connect();
    REQUIRE(connection->getState() != CLOSED);
    connection->disconnect();
    client->stop();
  }
}

// --------------------------------------------------------------- SEC-20 L19
TEST_CASE("SEC-20: disconnect while connecting closes without the run thread",
          "[security][reaudit][connection][lifecycle]") {
  auto server = Server::create("127.0.0.1", 2535, 100);
  auto client = Client::create(100, 1000);
  auto connection = client->addConnection("127.0.0.1", 2535);
  {
    py::gil_scoped_release const release;
    server->start();
    // the client is not started: no run thread could execute a deferred
    // disconnect task (the Client.stop() during CLOSED_AWAIT_OPEN case)
    for (int i = 0; i < 10; ++i) {
      INFO("round " << i);
      connection->connect();
      connection->disconnect();
      REQUIRE(waitFor([&] { return connection->getState() == CLOSED; },
                      std::chrono::milliseconds(10000)));
    }
    // a later start/connect works
    client->start();
    REQUIRE(waitFor([&] { return connection->isOpen(); },
                    std::chrono::milliseconds(10000)));
    client->stop();
    REQUIRE(waitFor([&] { return connection->getState() == CLOSED; },
                    std::chrono::milliseconds(10000)));
    server->stop();
  }
}

// --------------------------------------------------------------- SEC-21 L19
TEST_CASE("SEC-21: concurrent window size writes keep w <= k",
          "[security][reaudit][protocol_parameters][lifecycle]") {
  auto client = Client::create(100, 1000);
  auto connection = client->addConnection("127.0.0.1", 2536);
  auto params = connection->getParameters();
  std::atomic<bool> broken{false};
  {
    py::gil_scoped_release const release;
    auto writer = [&](const int k, const int w) {
      for (int i = 0; i < 2000; ++i) {
        try {
          if (i % 2) {
            params->setSendWindowSize(k);
            params->setReceiveWindowSize(w);
          } else {
            params->setReceiveWindowSize(w);
            params->setSendWindowSize(k);
          }
        } catch (const std::invalid_argument &) {
          // refused because of the other writer, nothing written
        }
        if (params->getReceiveWindowSize() > params->getSendWindowSize()) {
          broken = true;
        }
      }
    };
    std::thread a([&] { writer(12, 8); });
    std::thread b([&] { writer(40, 30); });
    a.join();
    b.join();
  }
  REQUIRE_FALSE(broken.load());
  REQUIRE(params->getReceiveWindowSize() <= params->getSendWindowSize());
}

// --------------------------------------------------------------- SEC-22 L19
TEST_CASE("SEC-22: send_window_size is fixed after the first connect",
          "[security][reaudit][protocol_parameters][lifecycle]") {
  auto client = Client::create(100, 1000);
  auto connection = client->addConnection("127.0.0.1", 2537);
  auto params = connection->getParameters();
  // never connected: k may be changed
  REQUIRE_NOTHROW(params->setSendWindowSize(20));
  params->setConnectionTimeout(1);
  {
    py::gil_scoped_release const release;
    connection->connect(); // nothing listens, lib60870 sizes its buffer
    connection->disconnect();
    REQUIRE(waitFor([&] { return connection->getState() == CLOSED; },
                    std::chrono::milliseconds(10000)));
  }
  // a change would be ignored by lib60870: refused
  REQUIRE_THROWS_AS(params->setSendWindowSize(30), std::runtime_error);
  REQUIRE(params->getSendWindowSize() == 20);
  // re-setting the same value and the other parameters stay possible
  REQUIRE_NOTHROW(params->setSendWindowSize(20));
  REQUIRE_NOTHROW(params->setReceiveWindowSize(10));
  REQUIRE_NOTHROW(params->setMessageTimeout(20));
}

// ---------------------------------------------------------- SEC-23/24 L20
TEST_CASE("SEC-24: ~Client on a receive thread does not join a busy run thread",
          "[security][reaudit][client][lifecycle][teardown]") {
  auto server = Server::create("127.0.0.1", 2538, 100);
  // periodic data for an unknown station -> on_new_station on the receive
  // thread of the connection
  server->addStation(1)->addPoint(11, M_ME_NC_1, 100);
  auto client = Client::create(100, 500);
  auto connection = client->addConnection("127.0.0.1", 2538, INIT_NONE);
  std::weak_ptr<Client> const weakClient = client;
  std::weak_ptr<Remote::Connection> const weakConnection = connection;

  py::module_ main = py::module_::import("__main__");
  main.attr("_sec24_schedule") =
      py::cpp_function([weakClient, weakConnection]() {
        // the run thread closes the connection: CS104_Connection_close() joins
        // the receive thread that is running the callback right now
        if (auto c = weakClient.lock()) {
          c->scheduleTask(
              [weakConnection]() {
                if (auto x = weakConnection.lock()) {
                  x->disconnect();
                }
              },
              -1);
        }
      });
  py::exec(R"(
import time
import c104

_sec24_holder = []
_sec24_fired = False

def _sec24_new_station(client: c104.Client, connection: c104.Connection, common_address: int) -> None:
    global _sec24_fired
    if _sec24_fired:
        return
    _sec24_fired = True
    _sec24_schedule()
    time.sleep(0.5)  # the run thread enters connection.disconnect()
    _sec24_holder.clear()  # last python reference: ~Client on this thread
)");
  main.attr("_sec24_holder").attr("append")(client);
  py::object cb = main.attr("_sec24_new_station");
  client->setOnNewStationCallback(cb);
  cb = py::object();

  bool finished = false;
  {
    py::gil_scoped_release const release;
    server->start();
    client->start();
    client.reset();
    connection.reset();
    // the receive thread drops the last reference at the end of the frame;
    // ~Client() used to join the run thread, which waits for the receive
    // thread inside close(): a deadlock that never released the connection
    finished = waitFor(
        [&] { return weakClient.expired() && weakConnection.expired(); },
        std::chrono::milliseconds(10000));
    if (!finished) {
      std::cerr << "[SEC-24] teardown deadlocked, aborting the test run"
                << std::endl;
      std::_Exit(3); // a hung process would block the whole suite
    }
    server->stop();
  }
  REQUIRE(finished);
  REQUIRE(py::cast<bool>(main.attr("_sec24_fired")));
  py::delattr(main, "_sec24_schedule");
  py::delattr(main, "_sec24_new_station");
}

// --------------------------------------------------------------- SEC-37 L26
TEST_CASE("SEC-37: the shutdown hook stops live objects and python callbacks",
          "[security][reaudit][shutdown]") {
  py::module_ main = py::module_::import("__main__");
  py::exec(R"(
import c104
_sec37_events = 0

def _sec37_on_event(tls: c104.TransportSecurity, level: c104.TlsEventLevel, code: int, message: str, peer: str) -> None:
    global _sec37_events
    _sec37_events += 1
)");
  auto ts = Remote::TransportSecurity::create(false, false);
  py::object cb = main.attr("_sec37_on_event");
  ts->setOnEventCallback(cb);

  auto server = Server::create("127.0.0.1", 2539, 100);
  auto client = Client::create(100, 1000);
  auto connection = client->addConnection("127.0.0.1", 2539);
  {
    py::gil_scoped_release const release;
    server->start();
    client->start();
    REQUIRE(waitFor([&] { return connection->isOpen(); },
                    std::chrono::milliseconds(10000)));
  }

  Remote::TransportSecurity::eventHandler(
      ts.get(), TLS_SEC_EVT_INFO, TLS_EVENT_CODE_INF_SESSION_ESTABLISHED,
      "before", nullptr);
  REQUIRE(Remote::TransportSecurity::flushEvents(std::chrono::seconds(5)));
  REQUIRE(py::cast<int>(main.attr("_sec37_events")) == 1);

  // what the atexit hook of the module does
  Module::beginShutdown();
  Client::stopAllForShutdown();
  Server::stopAllForShutdown();
  REQUIRE_FALSE(client->isRunning());
  REQUIRE_FALSE(server->isRunning());
  REQUIRE(connection->getState() == CLOSED);

  // no python from lib60870 threads anymore
  Remote::TransportSecurity::eventHandler(
      ts.get(), TLS_SEC_EVT_INFO, TLS_EVENT_CODE_INF_SESSION_ESTABLISHED,
      "after", nullptr);
  REQUIRE(Remote::TransportSecurity::flushEvents(std::chrono::seconds(5)));
  REQUIRE(py::cast<int>(main.attr("_sec37_events")) == 1);

  Module::resetShutdownForTesting();
  py::delattr(main, "_sec37_on_event");
}

// ------------------------------------------------------------------- M2 rest
TEST_CASE("M2: stop() from an own callback thread raises instead of "
          "self-joining",
          "[security][reaudit][lifecycle][m2]") {
  auto server = Server::create("127.0.0.1", 2540, 100);
  auto client = Client::create(100, 1000);
  auto connection = client->addConnection("127.0.0.1", 2540, INIT_NONE);
  {
    py::gil_scoped_release const release;
    server->start();
    client->start();
  }

  // a lib60870 server handler (connection or listening thread)
  {
    Module::ScopedThreadOwner const owner(server->getCallbackKey());
    REQUIRE_THROWS_AS(server->stop(), std::runtime_error);
  }
  // the server's run thread (on_receive_raw, on_send_raw)
  {
    Module::ScopedThreadOwner const owner(server.get());
    REQUIRE_THROWS_AS(server->stop(), std::runtime_error);
  }
  // a TLS event thread names no owner
  {
    Module::ScopedThreadOwner const owner(Module::ScopedThreadOwner::ANY);
    REQUIRE_THROWS_AS(server->stop(), std::runtime_error);
    REQUIRE_THROWS_AS(client->stop(), std::runtime_error);
  }
  REQUIRE(server->isRunning());

  // the client's run thread and a connection's receive thread
  {
    Module::ScopedThreadOwner const owner(client.get());
    REQUIRE_THROWS_AS(client->stop(), std::runtime_error);
  }
  {
    Module::ScopedThreadOwner const owner(connection->getCallbackKey());
    REQUIRE_THROWS_AS(client->stop(), std::runtime_error);
  }
  REQUIRE(client->isRunning());

  // a foreign owner does not block: the server's thread may stop the client
  {
    Module::ScopedThreadOwner const owner(server->getCallbackKey());
    client->stop();
  }
  REQUIRE_FALSE(client->isRunning());
  server->stop();
  REQUIRE_FALSE(server->isRunning());
}

namespace {

/**
 * Real loopback: periodic data of an unknown station raises on_new_station on
 * the receive thread of the client connection, which runs `body` once with
 * `client` and `connection` bound. A hang aborts the process, like SEC-24.
 */
void runOnReceiveThread(
    const std::uint_fast16_t port, const char *tag, const std::string &body,
    const std::function<bool(Client &, Remote::Connection &)> &settled) {
  auto server = Server::create("127.0.0.1", port, 100);
  server->addStation(1)->addPoint(11, M_ME_NC_1, 100);
  auto client = Client::create(100, 1000);
  auto connection = client->addConnection("127.0.0.1", port, INIT_NONE);
  connection->getParameters()->setConnectionTimeout(1);

  py::module_ main = py::module_::import("__main__");
  py::exec(std::string(R"(
import c104
_m2_fired = False
_m2_done = False
_m2_error = None

def _m2_new_station(client: c104.Client, connection: c104.Connection, common_address: int) -> None:
    global _m2_fired, _m2_done, _m2_error
    if _m2_fired:
        return
    _m2_fired = True
    try:
)") + body +
           R"(
    except Exception as e:
        _m2_error = repr(e)
    _m2_done = True
)");
  py::object cb = main.attr("_m2_new_station");
  client->setOnNewStationCallback(cb);
  cb = py::object();

  bool done = false;
  bool ok = false;
  {
    py::gil_scoped_release const release;
    server->start();
    client->start();
    done = waitFor(
        [&] {
          py::gil_scoped_acquire const gil;
          return py::cast<bool>(main.attr("_m2_done"));
        },
        std::chrono::milliseconds(10000));
    if (!done) {
      std::cerr << "[" << tag << "] callback deadlocked, aborting the test run"
                << std::endl;
      std::_Exit(3); // a hung process would block the whole suite
    }
    ok = waitFor([&] { return settled(*client, *connection); },
                 std::chrono::milliseconds(10000));
  }
  INFO(tag);
  REQUIRE(main.attr("_m2_error").is_none());
  REQUIRE(ok);
  {
    py::gil_scoped_release const release;
    client->stop();
    server->stop();
  }
  py::delattr(main, "_m2_new_station");
}

} // namespace

TEST_CASE("M2: connection control from a callback on the receive thread",
          "[security][reaudit][lifecycle][m2]") {
  SECTION("Connection.disconnect() closes after the callback returned") {
    runOnReceiveThread(
        2541, "M2 disconnect", "        connection.disconnect()",
        [](Client &, Remote::Connection &c) { return c.getState() == CLOSED; });
  }

  SECTION("Client.stop() raises RuntimeError") {
    runOnReceiveThread(2542, "M2 stop",
                       "        try:\n"
                       "            client.stop()\n"
                       "            raise AssertionError('no RuntimeError')\n"
                       "        except RuntimeError:\n"
                       "            pass",
                       [](Client &client, Remote::Connection &c) {
                         return client.isRunning() && c.isOpen();
                       });
  }

  SECTION("Client.reconnect_all() reopens the connection") {
    runOnReceiveThread(
        2543, "M2 reconnect_all",
        "        global _m2_before\n"
        "        _m2_before = connection.connected_at\n"
        "        client.reconnect_all()",
        [](Client &, Remote::Connection &c) {
          if (!c.isOpen()) {
            return false;
          }
          // a new opening has a new timestamp
          py::gil_scoped_acquire const gil;
          py::module_ main = py::module_::import("__main__");
          auto const before =
              main.attr("_m2_before")
                  .cast<std::optional<std::chrono::system_clock::time_point>>();
          return before.has_value() && c.getConnectedAt() != before;
        });
  }

  SECTION("Client.remove_connection() closes the removed connection") {
    runOnReceiveThread(
        2544, "M2 remove_connection",
        "        assert client.remove_connection('127.0.0.1', 2544)",
        [](Client &client, Remote::Connection &c) {
          return !client.hasConnections() && c.getState() == CLOSED;
        });
  }
}
