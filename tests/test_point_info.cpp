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
 * @file test_point_info.cpp
 * @brief information-based points and time tag policy (ticket C3)
 *
 * @package iec104-python
 * @namespace tests
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <memory>
#include <set>
#include <stdexcept>

#include "Server.h"
#include "object/DataPoint.h"
#include "object/Information.h"
#include "object/Station.h"
#include "remote/message/Batch.h"
#include "remote/message/OutgoingMessage.h"
#include "transformer/Type.h"

using Remote::Message::Batch;
using Remote::Message::OutgoingMessage;

namespace {
const Object::DateTime someTime(std::chrono::system_clock::time_point(
    std::chrono::milliseconds(1711111111000)));
} // namespace

TEST_CASE("C3: type overload equals the information of that type",
          "[point][C3]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);
  std::uint_fast32_t ioa = 1;
  for (const auto type :
       {M_SP_NA_1, M_SP_TB_1, M_ME_ND_1, M_ME_TF_1, M_IT_TB_1, M_EP_TD_1,
        M_PS_NA_1, C_SC_TA_1, C_SE_NB_1, C_BO_TA_1}) {
    INFO(TypeID_toString(type));
    auto byType = station->addPoint(ioa++, type);
    auto byInfo = station->addPoint(ioa++, Transformer::fromType(type),
                                    Transformer::hasTimeTag(type));
    REQUIRE(byType->getType() == type);
    REQUIRE(byInfo->getType() == type);
    REQUIRE(byType->isTimestamped() == Transformer::hasTimeTag(type));
    REQUIRE(byType->getInfo()->name() == byInfo->getInfo()->name());
    REQUIRE(byType->getRecordedAt().has_value() == byType->isTimestamped());
  }
}

TEST_CASE("C3: default of timestamped", "[point][C3]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);
  auto plain = station->addPoint(1, Object::SingleInfo::create(true));
  REQUIRE_FALSE(plain->isTimestamped());
  REQUIRE(plain->getType() == M_SP_NA_1);
  auto tagged = station->addPoint(
      2, Object::SingleInfo::create(true, Quality::None, someTime));
  REQUIRE(tagged->isTimestamped());
  REQUIRE(tagged->getType() == M_SP_TB_1);
  REQUIRE(tagged->getRecordedAt() == someTime.getWallClock());
  auto event = station->addPoint(3, Transformer::fromType(M_EP_TE_1));
  REQUIRE(event->isTimestamped());
  auto packed = station->addPoint(4, Transformer::fromType(M_PS_NA_1));
  REQUIRE_FALSE(packed->isTimestamped());
  // explicit setting wins over the information
  auto forced = station->addPoint(
      5, Object::SingleInfo::create(true, Quality::None, someTime), false);
  REQUIRE_FALSE(forced->isTimestamped());
  REQUIRE_FALSE(forced->getRecordedAt().has_value());
}

TEST_CASE("C3: invalid point definitions", "[point][C3]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);
  REQUIRE_THROWS_AS(
      station->addPoint(1, Transformer::fromType(M_PS_NA_1), true),
      std::invalid_argument);
  REQUIRE_THROWS_AS(
      station->addPoint(
          1, Object::NormalizedValueInfo::create(NormalizedFloat(0.5f)), true),
      std::invalid_argument);
  REQUIRE_THROWS_AS(
      station->addPoint(1, Transformer::fromType(M_EP_TD_1), false),
      std::invalid_argument);
  REQUIRE_THROWS_AS(station->addPoint(1, Object::ClockSyncInfo::create()),
                    std::invalid_argument);
  REQUIRE_THROWS_AS(
      station->addPoint(1, std::make_shared<Object::Information>()),
      std::invalid_argument);
  REQUIRE_THROWS_AS(
      station->addPoint(1, std::shared_ptr<Object::Information>{}),
      std::invalid_argument);
  REQUIRE_THROWS_AS(station->addPoint(1, M_EI_NA_1), std::invalid_argument);
  REQUIRE(station->getPoint(1) == nullptr);
}

TEST_CASE("C3: setInfo keeps the class and normalises the time tag",
          "[point][C3]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);
  auto point = station->addPoint(
      1, Object::NormalizedInfo::create(NormalizedFloat(0.5f)));
  // a subclass is another point type
  REQUIRE_THROWS_AS(point->setInfo(Object::NormalizedValueInfo::create(
                        NormalizedFloat(0.5f))),
                    std::invalid_argument);
  REQUIRE_THROWS_AS(point->setInfo(Object::ScaledInfo::create(LimitedInt16(1))),
                    std::invalid_argument);
  point->setInfo(Object::NormalizedInfo::create(NormalizedFloat(0.25f),
                                                Quality::None, someTime));
  REQUIRE_FALSE(point->getRecordedAt().has_value());
  point->setTimestamped(true);
  REQUIRE(point->getType() == M_ME_TD_1);
  point->setInfo(Object::NormalizedInfo::create(NormalizedFloat(0.25f)));
  REQUIRE(point->getRecordedAt().has_value());
  point->setTimestamped(false);
  REQUIRE(point->getType() == M_ME_NA_1);
  REQUIRE_FALSE(point->getRecordedAt().has_value());
}

TEST_CASE("C3: points created from one information share no state",
          "[point][C3]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);
  auto info = Object::ScaledInfo::create(LimitedInt16(7));
  auto a = station->addPoint(1, info);
  auto b = station->addPoint(2, info);
  a->setValue(LimitedInt16(100));
  REQUIRE(std::get<LimitedInt16>(b->getValue()).get() == 7);
  REQUIRE(std::get<LimitedInt16>(info->getValue()).get() == 7);
  REQUIRE(a->getInfo() != b->getInfo());
  REQUIRE(a->getInfo() != info);
}

TEST_CASE("C3: same point sent with and without time tag", "[point][C3]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);
  auto point = station->addPoint(1, Object::ShortInfo::create(1.5f));
  REQUIRE(OutgoingMessage::create(point)->getType() == M_ME_NC_1);
  REQUIRE(OutgoingMessage::create(point, false, true)->getType() == M_ME_TF_1);
  point->setTimestamped(true);
  REQUIRE(OutgoingMessage::create(point)->getType() == M_ME_TF_1);
  REQUIRE(OutgoingMessage::create(point, false, false)->getType() == M_ME_NC_1);
  auto command = station->addPoint(2, Object::SingleCmd::create(true));
  REQUIRE(OutgoingMessage::create(command, true, true)->getType() == C_SC_TA_1);
}

TEST_CASE("C3: causes that forbid a time tag", "[point][C3]") {
  using Transformer::resolveTimeTag;
  using Transformer::timeTagAllowed;
  REQUIRE_FALSE(timeTagAllowed(CS101_COT_PERIODIC));
  REQUIRE_FALSE(timeTagAllowed(CS101_COT_BACKGROUND_SCAN));
  REQUIRE_FALSE(timeTagAllowed(CS101_COT_INTERROGATED_BY_STATION));
  REQUIRE_FALSE(timeTagAllowed(CS101_COT_INTERROGATED_BY_GROUP_16));
  REQUIRE(timeTagAllowed(CS101_COT_SPONTANEOUS));
  REQUIRE(timeTagAllowed(CS101_COT_REQUEST));
  REQUIRE(timeTagAllowed(CS101_COT_REQUESTED_BY_GENERAL_COUNTER));
  REQUIRE(timeTagAllowed(CS101_COT_ACTIVATION));
  REQUIRE(resolveTimeTag(CS101_COT_SPONTANEOUS, std::nullopt) == std::nullopt);
  REQUIRE(resolveTimeTag(CS101_COT_SPONTANEOUS, true) == true);
  REQUIRE(resolveTimeTag(CS101_COT_PERIODIC, std::nullopt) == false);
  REQUIRE(resolveTimeTag(CS101_COT_PERIODIC, false) == false);
  REQUIRE_THROWS_AS(resolveTimeTag(CS101_COT_BACKGROUND_SCAN, true),
                    std::invalid_argument);
  REQUIRE(Transformer::withoutTimeTag(M_SP_TB_1) == M_SP_NA_1);
  REQUIRE(Transformer::withoutTimeTag(C_BO_TA_1) == C_BO_NA_1);
  REQUIRE(Transformer::withoutTimeTag(M_EP_TD_1) == M_EP_TD_1);
  REQUIRE(Transformer::withoutTimeTag(M_ME_ND_1) == M_ME_ND_1);
}

TEST_CASE("C3: batch type id and objects agree on the time tag",
          "[point][C3]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);
  auto a = station->addPoint(1, Object::SingleInfo::create(true), true);
  auto b = station->addPoint(2, Object::SingleInfo::create(false), true);
  auto c = station->addPoint(3, Object::SingleInfo::create(false), false);

  auto spontaneous = Batch::create(CS101_COT_SPONTANEOUS);
  spontaneous->addPoint(a);
  spontaneous->addPoint(b);
  REQUIRE(spontaneous->getType() == M_SP_TB_1);
  REQUIRE(spontaneous->isTimestamped());
  // another form of the same class is another type id
  REQUIRE_THROWS_AS(spontaneous->addPoint(c), std::invalid_argument);

  // periodic, background and interrogation batches never carry a time tag
  // (PERIODIC is not allowed for single points at all, C6: strict=false)
  for (const auto cot : {CS101_COT_PERIODIC, CS101_COT_BACKGROUND_SCAN,
                         CS101_COT_INTERROGATED_BY_STATION}) {
    auto batch = Batch::create(cot, std::nullopt, false);
    batch->addPoint(a);
    batch->addPoint(c);
    REQUIRE(batch->getType() == M_SP_NA_1);
    REQUIRE_FALSE(batch->isTimestamped());
  }

  auto command = station->addPoint(10, Object::SingleCmd::create(true));
  REQUIRE_THROWS_AS(spontaneous->addPoint(command), std::invalid_argument);
}

TEST_CASE("C3: category based point options", "[point][C3]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);
  auto status = station->addPoint(1, Object::SingleInfo::create(true));
  auto counter = station->addPoint(2, Transformer::fromType(M_IT_NA_1));
  auto event = station->addPoint(3, Transformer::fromType(M_EP_TD_1));
  auto packed = station->addPoint(4, Transformer::fromType(M_PS_NA_1));
  auto command = station->addPoint(5, Object::SingleCmd::create(true));
  auto binary = station->addPoint(6, Transformer::fromType(C_BO_NA_1));

  const auto tick = server->getTickRate_ms();
  status->setReportInterval_ms(tick);
  counter->setReportInterval_ms(tick);
  REQUIRE_THROWS_AS(event->setReportInterval_ms(tick), std::invalid_argument);
  packed->setReportInterval_ms(tick); // C6: background scan
  REQUIRE_THROWS_AS(command->setReportInterval_ms(tick), std::invalid_argument);

  command->setCommandMode(SELECT_AND_EXECUTE_COMMAND);
  REQUIRE_THROWS_AS(binary->setCommandMode(SELECT_AND_EXECUTE_COMMAND),
                    std::invalid_argument);
  REQUIRE_THROWS_AS(status->setCommandMode(SELECT_AND_EXECUTE_COMMAND),
                    std::invalid_argument);

  command->setRelatedInformationObjectAddress(1);
  command->setRelatedInformationObjectAutoReturn(true);
  status->setRelatedInformationObjectAddress(2);
  REQUIRE_THROWS_AS(status->setRelatedInformationObjectAutoReturn(true),
                    std::invalid_argument);
}

namespace {
/// IEC 60870-5-104 clause 9, type/cause assignment, written down
/// independently of the implementation
std::set<int> expectedCauses(const IEC60870_5_TypeID type) {
  auto range = [](int from, int to, std::set<int> base) {
    for (int c = from; c <= to; ++c)
      base.insert(c);
    return base;
  };
  switch (type) {
  case M_SP_NA_1:
  case M_DP_NA_1:
  case M_ST_NA_1:
    return range(20, 36, {2, 3, 5, 11, 12});
  case M_BO_NA_1:
  case M_PS_NA_1:
    return range(20, 36, {2, 3, 5});
  case M_ME_NA_1:
  case M_ME_NB_1:
  case M_ME_NC_1:
  case M_ME_ND_1:
    return range(20, 36, {1, 2, 3, 5});
  case M_IT_NA_1:
  case M_IT_TB_1:
    return range(37, 41, {3});
  case M_SP_TB_1:
  case M_DP_TB_1:
  case M_ST_TB_1:
    return {3, 5, 11, 12};
  case M_BO_TB_1:
  case M_ME_TD_1:
  case M_ME_TE_1:
  case M_ME_TF_1:
    return {3, 5};
  case M_EP_TD_1:
  case M_EP_TE_1:
  case M_EP_TF_1:
    return {3};
  case C_BO_NA_1:
  case C_BO_TA_1:
    return range(44, 47, {6, 7, 10});
  default: // other commands
    return range(44, 47, {6, 7, 8, 9, 10});
  }
}
} // namespace

TEST_CASE("C6: cause of transmission table of every point type",
          "[point][C6]") {
  for (const auto type :
       {M_SP_NA_1, M_SP_TB_1, M_DP_NA_1, M_DP_TB_1, M_ST_NA_1, M_ST_TB_1,
        M_BO_NA_1, M_BO_TB_1, M_ME_NA_1, M_ME_TD_1, M_ME_NB_1, M_ME_TE_1,
        M_ME_NC_1, M_ME_TF_1, M_ME_ND_1, M_IT_NA_1, M_IT_TB_1, M_EP_TD_1,
        M_EP_TE_1, M_EP_TF_1, M_PS_NA_1, C_SC_NA_1, C_SC_TA_1, C_DC_NA_1,
        C_DC_TA_1, C_RC_NA_1, C_RC_TA_1, C_SE_NA_1, C_SE_TA_1, C_SE_NB_1,
        C_SE_TB_1, C_SE_NC_1, C_SE_TC_1, C_BO_NA_1, C_BO_TA_1}) {
    const auto expected = expectedCauses(type);
    for (int cot = 1; cot <= 47; ++cot) {
      INFO(TypeID_toString(type) << " COT " << cot);
      REQUIRE(Transformer::causeAllowed(
                  type, static_cast<CS101_CauseOfTransmission>(cot)) ==
              (expected.count(cot) == 1));
    }
  }
}

TEST_CASE("C6: transmit and batch check the cause", "[point][C6]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);
  auto single = station->addPoint(1, Object::SingleInfo::create(true));
  auto measured = station->addPoint(2, Object::ShortInfo::create(1.0f), true);
  auto command = station->addPoint(3, Object::SingleCmd::create(true));

  REQUIRE_NOTHROW(single->transmit(CS101_COT_RETURN_INFO_LOCAL));
  REQUIRE_NOTHROW(single->transmit(CS101_COT_BACKGROUND_SCAN));
  REQUIRE_THROWS_AS(single->transmit(CS101_COT_PERIODIC),
                    std::invalid_argument);
  REQUIRE_NOTHROW(single->transmit(CS101_COT_PERIODIC, 0, std::nullopt, false));
  // the form decides: M_ME_TF_1 has no COT 2, M_ME_NC_1 has
  REQUIRE_NOTHROW(measured->transmit(CS101_COT_PERIODIC));
  REQUIRE_THROWS_AS(measured->transmit(CS101_COT_RETURN_INFO_REMOTE),
                    std::invalid_argument);
  // server side commands: confirmations only
  REQUIRE_NOTHROW(command->transmit(CS101_COT_ACTIVATION_TERMINATION));
  REQUIRE_THROWS_AS(command->transmit(CS101_COT_DEACTIVATION),
                    std::invalid_argument);

  auto batch = Batch::create(CS101_COT_PERIODIC);
  REQUIRE_THROWS_AS(batch->addPoint(single), std::invalid_argument);
  REQUIRE_NOTHROW(batch->addPoint(measured));
  REQUIRE(batch->getType() == M_ME_NC_1);
}

TEST_CASE("C6: return information types", "[point][C6]") {
  REQUIRE(Object::DataPoint::isReturnInformation(
      *Object::SingleInfo::create(true)));
  REQUIRE(Object::DataPoint::isReturnInformation(
      *Transformer::fromType(M_ST_TB_1)));
  REQUIRE_FALSE(Object::DataPoint::isReturnInformation(
      *Transformer::fromType(M_ME_NC_1)));
  REQUIRE_FALSE(Object::DataPoint::isReturnInformation(
      *Transformer::fromType(M_PS_NA_1)));
}
