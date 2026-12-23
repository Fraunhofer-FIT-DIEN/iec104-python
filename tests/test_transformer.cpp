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
 * @file test_transformer.cpp
 * @brief single codec: byte-exact round trips and error cases (ticket C2)
 *
 * @package iec104-python
 * @namespace tests
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdint>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "object/Information.h"
#include "transformer/Information.h"
#include "transformer/Type.h"

namespace {

sCS101_AppLayerParameters appLayer() {
  return {.sizeOfTypeId = 1,
          .sizeOfVSQ = 1,
          .sizeOfCOT = 2,
          .originatorAddress = 0,
          .sizeOfCA = 2,
          .sizeOfIOA = 3,
          .maxSizeOfASDU = 249};
}

/// ASDU payload bytes (information object incl. IOA) of one encoded object
std::vector<std::uint8_t> payloadOf(sCS101_AppLayerParameters &params,
                                    InformationObject io,
                                    const IEC60870_5_TypeID type) {
  CS101_ASDU asdu = CS101_ASDU_create(&params, false, CS101_COT_SPONTANEOUS, 0,
                                      1, false, false);
  REQUIRE(CS101_ASDU_addInformationObject(asdu, io));
  REQUIRE(CS101_ASDU_getTypeID(asdu) == type);
  const auto *bytes = CS101_ASDU_getPayload(asdu);
  std::vector<std::uint8_t> out(bytes, bytes + CS101_ASDU_getPayloadSize(asdu));
  CS101_ASDU_destroy(asdu);
  return out;
}

/// encode, decode from the ASDU, encode again: identical bytes
void requireRoundTrip(const IEC60870_5_TypeID type, const bool select) {
  INFO(TypeID_toString(type) << (select ? " select" : ""));
  auto params = appLayer();
  const Object::StationTime utc{};
  auto info = Transformer::fromType(type);
  if (info->getRecordedAtDateTime().has_value()) {
    // fixed time tag with flags, 2024-03-22T12:38:31.000Z
    info->setRecordedAt(
        Object::DateTime(std::chrono::system_clock::time_point(
                             std::chrono::milliseconds(1711111111000)),
                         true, true, false));
  }
  InformationObject first =
      Transformer::asInformationObject(info, 4711, type, utc, select);
  const auto bytes = payloadOf(params, first, type);

  CS101_ASDU asdu = CS101_ASDU_create(&params, false, CS101_COT_SPONTANEOUS, 0,
                                      1, false, false);
  REQUIRE(CS101_ASDU_addInformationObject(asdu, first));
  InformationObject_destroy(first);
  InformationObject element = CS101_ASDU_getElement(asdu, 0);
  REQUIRE(element != nullptr);
  REQUIRE(InformationObject_getObjectAddress(element) == 4711);
  auto decoded = Transformer::fromInformationObject(element, type, utc);
  InformationObject_destroy(element);
  CS101_ASDU_destroy(asdu);

  REQUIRE(decoded != nullptr);
  REQUIRE(decoded->isReadonly());
  REQUIRE(decoded->name() == info->name());
  bool decodedSelect = false;
  if (auto cmd = std::dynamic_pointer_cast<Object::Command>(decoded)) {
    decodedSelect = cmd->isSelectable() && cmd->isSelect();
    REQUIRE(decodedSelect == (select && cmd->isSelectable()));
  }

  InformationObject second =
      Transformer::asInformationObject(decoded, 4711, type, utc, decodedSelect);
  const auto again = payloadOf(params, second, type);
  InformationObject_destroy(second);
  REQUIRE(again == bytes);
}

const std::vector<IEC60870_5_TypeID> monitoringTypes = {
    M_SP_NA_1, M_SP_TB_1, M_DP_NA_1, M_DP_TB_1, M_ST_NA_1, M_ST_TB_1,
    M_BO_NA_1, M_BO_TB_1, M_ME_NA_1, M_ME_TD_1, M_ME_NB_1, M_ME_TE_1,
    M_ME_NC_1, M_ME_TF_1, M_IT_NA_1, M_IT_TB_1, M_EP_TD_1, M_EP_TE_1,
    M_EP_TF_1, M_PS_NA_1, M_ME_ND_1};

const std::vector<IEC60870_5_TypeID> commandTypes = {
    C_SC_NA_1, C_SC_TA_1, C_DC_NA_1, C_DC_TA_1, C_RC_NA_1,
    C_RC_TA_1, C_SE_NA_1, C_SE_TA_1, C_SE_NB_1, C_SE_TB_1,
    C_SE_NC_1, C_SE_TC_1, C_BO_NA_1, C_BO_TA_1};

} // namespace

TEST_CASE("C2: byte-exact round trip of every monitoring type",
          "[transformer][C2]") {
  for (const auto type : monitoringTypes) {
    requireRoundTrip(type, false);
  }
}

TEST_CASE("C2: byte-exact round trip of every command type, select set "
          "and clear",
          "[transformer][C2]") {
  for (const auto type : commandTypes) {
    requireRoundTrip(type, false);
    requireRoundTrip(type, true);
  }
}

TEST_CASE("C2: asType maps classes to their forms", "[transformer][C2]") {
  using Transformer::asType;
  REQUIRE(asType(*Object::SingleInfo::create(true), false) == M_SP_NA_1);
  REQUIRE(asType(*Object::SingleInfo::create(true), true) == M_SP_TB_1);
  REQUIRE(asType(*Transformer::fromType(M_ME_ND_1), false) == M_ME_ND_1);
  REQUIRE(asType(*Transformer::fromType(M_ME_NA_1), false) == M_ME_NA_1);
  REQUIRE(asType(*Transformer::fromType(C_SE_NC_1), true) == C_SE_TC_1);
  REQUIRE(asType(*Transformer::fromType(M_IT_NA_1), true) == M_IT_TB_1);
  // forms that do not exist
  REQUIRE_THROWS_AS(asType(*Transformer::fromType(M_EP_TD_1), false),
                    std::invalid_argument);
  REQUIRE_THROWS_AS(asType(*Transformer::fromType(M_PS_NA_1), true),
                    std::invalid_argument);
  REQUIRE_THROWS_AS(asType(*Object::ClockSyncInfo::create(), false),
                    std::invalid_argument);
  REQUIRE_THROWS_AS(asType(Object::Information(), false),
                    std::invalid_argument);
  // the timestamp overload of the encoder follows asType
  auto io = Transformer::asInformationObject(Object::SingleInfo::create(true),
                                             3, true, Object::StationTime{});
  auto params = appLayer();
  REQUIRE(payloadOf(params, io, M_SP_TB_1).size() == 3 + 1 + 7);
  InformationObject_destroy(io);
}

TEST_CASE("C2: codec error cases", "[transformer][C2]") {
  const Object::StationTime utc{};
  // CP24Time2a types are not part of IEC 60870-5-104
  for (const auto type : {M_SP_TA_1, M_ME_TA_1, M_IT_TA_1, M_EP_TA_1}) {
    REQUIRE_THROWS_AS(Transformer::fromType(type), std::invalid_argument);
    REQUIRE_THROWS_AS(Transformer::asInformationObject(
                          Object::SingleInfo::create(true), 1, type, utc),
                      std::invalid_argument);
  }
  // the class must match the type
  REQUIRE_THROWS_AS(Transformer::asInformationObject(
                        Object::SingleInfo::create(true), 1, M_DP_NA_1, utc),
                    std::invalid_argument);
  REQUIRE_THROWS_AS(
      Transformer::asInformationObject(nullptr, 1, M_SP_NA_1, utc),
      std::invalid_argument);
  // system types carry no point information
  REQUIRE_THROWS_AS(Transformer::asInformationObject(
                        Object::SingleInfo::create(true), 1, M_EI_NA_1, utc),
                    std::invalid_argument);
  REQUIRE(Transformer::fromInformationObject(nullptr, M_SP_NA_1, utc) ==
          nullptr);
}
