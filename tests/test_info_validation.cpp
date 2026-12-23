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
 * @file test_info_validation.cpp
 * @brief information element validation (ticket C5)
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
#include <stdexcept>

#include "object/Information.h"
#include "transformer/Information.h"

namespace {
const Quality OV = Quality::Overflow;
const Quality EI = Quality::ElapsedTimeInvalid;
const Quality IV = Quality::Invalid;
const Quality RESERVED = static_cast<Quality>(0x06);

sCS101_AppLayerParameters appLayer() {
  return {.sizeOfTypeId = 1,
          .sizeOfVSQ = 1,
          .sizeOfCOT = 2,
          .originatorAddress = 0,
          .sizeOfCA = 2,
          .sizeOfIOA = 3,
          .maxSizeOfASDU = 249};
}

/// decode one information object as a received message would
std::shared_ptr<Object::Information> decode(InformationObject io,
                                            const IEC60870_5_TypeID type) {
  auto params = appLayer();
  CS101_ASDU asdu = CS101_ASDU_create(&params, false, CS101_COT_SPONTANEOUS, 0,
                                      1, false, false);
  REQUIRE(CS101_ASDU_addInformationObject(asdu, io));
  InformationObject_destroy(io);
  InformationObject element = CS101_ASDU_getElement(asdu, 0);
  auto info =
      Transformer::fromInformationObject(element, type, Object::StationTime{});
  InformationObject_destroy(element);
  CS101_ASDU_destroy(asdu);
  return info;
}
} // namespace

TEST_CASE("C5: quality bits per type on local information",
          "[information][C5]") {
  // SIQ/DIQ: no OV, no EI
  REQUIRE_THROWS_AS(Object::SingleInfo::create(true, OV),
                    std::invalid_argument);
  REQUIRE_THROWS_AS(Object::DoubleInfo::create(IEC60870_DOUBLE_POINT_ON, EI),
                    std::invalid_argument);
  REQUIRE_NOTHROW(Object::SingleInfo::create(true, IV | Quality::Blocked));
  // QDS: OV yes, EI no
  REQUIRE_NOTHROW(Object::ScaledInfo::create(LimitedInt16(1), OV | IV));
  REQUIRE_THROWS_AS(Object::ScaledInfo::create(LimitedInt16(1), EI),
                    std::invalid_argument);
  REQUIRE_THROWS_AS(Object::ShortInfo::create(1.0f, RESERVED),
                    std::invalid_argument);
  // M_PS_NA_1: QDS without OV
  REQUIRE_THROWS_AS(Object::StatusWithChangeDetection::create(
                        FieldSet16(0), FieldSet16(0), OV),
                    std::invalid_argument);
  // QDP: EI yes, OV no
  REQUIRE_NOTHROW(Object::ProtectionEquipmentEventInfo::create(
      IEC60870_EVENTSTATE_ON, LimitedUInt16(0), EI));
  REQUIRE_THROWS_AS(Object::ProtectionEquipmentEventInfo::create(
                        IEC60870_EVENTSTATE_ON, LimitedUInt16(0), OV),
                    std::invalid_argument);
  // M_ME_ND_1: no quality at all
  auto nd = Object::NormalizedValueInfo::create(NormalizedFloat(0.5f));
  REQUIRE_THROWS_AS(nd->setQuality(IV), std::invalid_argument);
  REQUIRE_NOTHROW(nd->setQuality(Quality::None));

  // setQuality: rejected without change
  auto single = Object::SingleInfo::create(true);
  REQUIRE_THROWS_AS(single->setQuality(OV | IV), std::invalid_argument);
  REQUIRE(std::get<Quality>(single->getQuality()) == Quality::None);
  single->setQuality(IV);
  REQUIRE(std::get<Quality>(single->getQuality()) == IV);
}

TEST_CASE("C5: received quality is masked to the bits of the type",
          "[information][C5]") {
  auto single =
      decode(reinterpret_cast<InformationObject>(SinglePointInformation_create(
                 nullptr, 1, true, static_cast<QualityDescriptor>(0xFF))),
             M_SP_NA_1);
  REQUIRE(std::get<Quality>(single->getQuality()) ==
          static_cast<Quality>(0xF0));
  auto scaled =
      decode(reinterpret_cast<InformationObject>(MeasuredValueScaled_create(
                 nullptr, 1, 5, static_cast<QualityDescriptor>(0xFF))),
             M_ME_NB_1);
  REQUIRE(std::get<Quality>(scaled->getQuality()) ==
          static_cast<Quality>(0xF1));
  tStatusAndStatusChangeDetection scd{};
  auto packed = decode(
      reinterpret_cast<InformationObject>(PackedSinglePointWithSCD_create(
          nullptr, 1, &scd, static_cast<QualityDescriptor>(0xFF))),
      M_PS_NA_1);
  REQUIRE(std::get<Quality>(packed->getQuality()) ==
          static_cast<Quality>(0xF0));
  REQUIRE(packed->isReadonly());
}

TEST_CASE("C5: forbidden command states", "[information][C5]") {
  for (const auto state : {IEC60870_DOUBLE_POINT_INTERMEDIATE,
                           IEC60870_DOUBLE_POINT_INDETERMINATE}) {
    REQUIRE_THROWS_AS(Object::DoubleCmd::create(state), std::invalid_argument);
  }
  for (const auto step : {IEC60870_STEP_INVALID_0, IEC60870_STEP_INVALID_3}) {
    REQUIRE_THROWS_AS(Object::StepCmd::create(step), std::invalid_argument);
  }
  auto cmd = Object::DoubleCmd::create(IEC60870_DOUBLE_POINT_ON);
  REQUIRE_THROWS_AS(cmd->setValue(IEC60870_DOUBLE_POINT_INTERMEDIATE),
                    std::invalid_argument);
  REQUIRE(cmd->getState() == IEC60870_DOUBLE_POINT_ON);
  REQUIRE_FALSE(cmd->hasForbiddenState());
  auto step = Object::StepCmd::create(IEC60870_STEP_HIGHER);
  REQUIRE_THROWS_AS(step->setValue(IEC60870_STEP_INVALID_3),
                    std::invalid_argument);

  // received states are kept, the server refuses them
  auto received = decode(reinterpret_cast<InformationObject>(
                             DoubleCommand_create(nullptr, 1, 0, false, 0)),
                         C_DC_NA_1);
  auto dc = std::dynamic_pointer_cast<Object::DoubleCmd>(received);
  REQUIRE(dc);
  REQUIRE(dc->hasForbiddenState());
}

TEST_CASE("C5: qualifier of command keeps reserved values",
          "[information][C5]") {
  auto received = decode(reinterpret_cast<InformationObject>(
                             SingleCommand_create(nullptr, 1, true, false, 17)),
                         C_SC_NA_1);
  auto sc = std::dynamic_pointer_cast<Object::SingleCmd>(received);
  REQUIRE(sc);
  REQUIRE(sc->getQualifier() == 17);
  REQUIRE(sc->toString().find("qualifier=17") != std::string::npos);
  // and encodes it unchanged
  auto io = Transformer::asInformationObject(received, 1, C_SC_NA_1,
                                             Object::StationTime{});
  REQUIRE(SingleCommand_getQU(reinterpret_cast<SingleCommand>(io)) == 17);
  InformationObject_destroy(io);

  REQUIRE_THROWS_AS(std::make_shared<Object::SingleCmd>(
                        true, false, std::uint8_t{32}, std::nullopt, false),
                    std::invalid_argument);
  REQUIRE(Object::SingleCmd::create(true, CS101_QualifierOfCommand::LONG_PULSE)
              ->getQualifier() ==
          static_cast<std::uint8_t>(CS101_QualifierOfCommand::LONG_PULSE));
}

TEST_CASE("C5: CP16Time2a durations", "[information][C5]") {
  REQUIRE_NOTHROW(Object::ProtectionEquipmentEventInfo::create(
      IEC60870_EVENTSTATE_ON, LimitedUInt16(59999)));
  REQUIRE_THROWS_AS(Object::ProtectionEquipmentEventInfo::create(
                        IEC60870_EVENTSTATE_ON, LimitedUInt16(60000)),
                    std::overflow_error);
  REQUIRE_THROWS_AS(Object::ProtectionEquipmentStartEventsInfo::create(
                        StartEvents::None, LimitedUInt16(65535)),
                    std::overflow_error);
  REQUIRE_THROWS_AS(Object::ProtectionEquipmentOutputCircuitInfo::create(
                        OutputCircuits::None, LimitedUInt16(60000)),
                    std::overflow_error);
  // received values are kept
  sCP16Time2a elapsed{};
  CP16Time2a_setEplapsedTimeInMs(&elapsed, 65000);
  sCP56Time2a time{};
  CP56Time2a_createFromMsTimestamp(&time, 1711111111000ULL);
  tSingleEvent event = IEC60870_EVENTSTATE_ON;
  auto received = decode(reinterpret_cast<InformationObject>(
                             EventOfProtectionEquipmentWithCP56Time2a_create(
                                 nullptr, 1, &event, &elapsed, &time)),
                         M_EP_TD_1);
  auto ep =
      std::dynamic_pointer_cast<Object::ProtectionEquipmentEventInfo>(received);
  REQUIRE(ep);
  REQUIRE(ep->getElapsed_ms().get() == 65000);
}
