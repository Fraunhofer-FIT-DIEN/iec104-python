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
 * @file test_object_information.cpp
 * @brief information classes: category, name, deep clone (ticket C1)
 *
 * @package iec104-python
 * @namespace tests
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <optional>
#include <string>
#include <vector>

#include "Server.h"
#include "object/DataPoint.h"
#include "object/Information.h"
#include "object/Station.h"

using Object::InfoCategory;

namespace {

struct Expectation {
  IEC60870_5_TypeID type;
  const char *name;
  InfoCategory category;
};

const std::vector<Expectation> expectations = {
    {M_SP_NA_1, "SingleInfo", InfoCategory::MONITORING_STATUS},
    {C_SC_NA_1, "SingleCmd", InfoCategory::COMMAND},
    {M_DP_NA_1, "DoubleInfo", InfoCategory::MONITORING_STATUS},
    {C_DC_NA_1, "DoubleCmd", InfoCategory::COMMAND},
    {M_ST_NA_1, "StepInfo", InfoCategory::MONITORING_STATUS},
    {C_RC_NA_1, "StepCmd", InfoCategory::COMMAND},
    {M_BO_NA_1, "BinaryInfo", InfoCategory::MONITORING_STATUS},
    {C_BO_NA_1, "BinaryCmd", InfoCategory::COMMAND},
    {M_ME_NA_1, "NormalizedInfo", InfoCategory::MONITORING_STATUS},
    {C_SE_NA_1, "NormalizedCmd", InfoCategory::COMMAND},
    {M_ME_NB_1, "ScaledInfo", InfoCategory::MONITORING_STATUS},
    {C_SE_NB_1, "ScaledCmd", InfoCategory::COMMAND},
    {M_ME_NC_1, "ShortInfo", InfoCategory::MONITORING_STATUS},
    {C_SE_NC_1, "ShortCmd", InfoCategory::COMMAND},
    {M_IT_NA_1, "BinaryCounterInfo", InfoCategory::MONITORING_COUNTER},
    {M_EP_TD_1, "ProtectionEventInfo", InfoCategory::MONITORING_EVENT},
    {M_EP_TE_1, "ProtectionStartInfo", InfoCategory::MONITORING_EVENT},
    {M_EP_TF_1, "ProtectionCircuitInfo", InfoCategory::MONITORING_EVENT},
    {M_PS_NA_1, "StatusAndChanged", InfoCategory::MONITORING_STATUS},
};

} // namespace

TEST_CASE("C1: category, name and deep clone of every information class",
          "[object::information][C1]") {
  auto server = Server::create("127.0.0.1", 2404);
  auto station = server->addStation(1);
  std::uint_fast32_t ioa = 1;
  const Object::DateTime when(std::chrono::system_clock::time_point(
      std::chrono::milliseconds(1711111111000)));
  for (const auto &e : expectations) {
    INFO(e.name);
    auto point = station->addPoint(ioa++, e.type);
    auto info = point->getInfo();
    REQUIRE(info != nullptr);
    REQUIRE(info->name() == e.name);
    REQUIRE(info->getCategory() == e.category);

    // clone: same dynamic type and state, independent object
    auto copy = info->clone();
    REQUIRE(copy.get() != info.get());
    REQUIRE(copy->name() == info->name());
    REQUIRE(copy->getCategory() == info->getCategory());
    REQUIRE(copy->getProcessedAtDateTime() == info->getProcessedAtDateTime());
    REQUIRE(copy->getRecordedAtDateTime() == info->getRecordedAtDateTime());
    REQUIRE(copy->isReadonly() == info->isReadonly());
    copy->setRecordedAt(when);
    copy->setReadonly();
    REQUIRE(info->getRecordedAtDateTime() != std::optional(when));
    REQUIRE_FALSE(info->isReadonly());
  }
}

TEST_CASE("C1: base classes and ClockSyncInfo", "[object::information][C1]") {
  const Object::Information base;
  REQUIRE(base.getCategory() == InfoCategory::GENERIC);
  const Object::Command command;
  REQUIRE(command.getCategory() == InfoCategory::COMMAND);

  auto clockSync = Object::ClockSyncInfo::create();
  REQUIRE(clockSync->name() == "ClockSyncInfo");
  REQUIRE(clockSync->getCategory() == InfoCategory::GENERIC);
  REQUIRE_FALSE(clockSync->getRecordedAtDateTime().has_value());
  auto copy = clockSync->clone();
  REQUIRE(copy->name() == "ClockSyncInfo");
  REQUIRE(copy.get() != clockSync.get());
  REQUIRE(copy->toString().rfind("<c104.ClockSyncInfo ", 0) == 0);
}
