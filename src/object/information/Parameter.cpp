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
 * @file Parameter.cpp
 * @brief parameters of measured values (P_ME_NA_1, P_ME_NB_1, P_ME_NC_1)
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */
#include "object/information/Parameter.h"

using namespace Object;

CS101_KindOfParameter Parameter::acceptKind(const CS101_KindOfParameter kind,
                                            const bool readonly) {
  const auto raw = static_cast<int>(kind);
  if (!readonly &&
      (raw < static_cast<int>(CS101_KindOfParameter::THRESHOLD) ||
       raw > static_cast<int>(CS101_KindOfParameter::HIGH_LIMIT))) {
    throw std::invalid_argument(
        "Kind of parameter " + std::to_string(raw) +
        " is not defined, use THRESHOLD, SMOOTHING_FACTOR, LOW_LIMIT or "
        "HIGH_LIMIT (IEC 60870-5-101 7.2.6.24)");
  }
  return kind;
}

Parameter::Parameter(const CS101_KindOfParameter kind, const bool readonly)
    : Information(std::nullopt, readonly), kind(acceptKind(kind, readonly)) {}

std::shared_ptr<Information> Parameter::writableCopy() const {
  auto copy = clone();
  std::static_pointer_cast<Parameter>(copy)->readonly.store(false);
  return copy;
}

std::string Parameter::parameter_toString(const std::string &value) const {
  std::ostringstream oss;
  {
    // value members are written under the state mutex
    std::lock_guard<std::mutex> const lock(stateMutex());
    oss << "<c104." << name() << " value=" << value
        << ", kind=" << KindOfParameter_toString(kind) << ", ";
  }
  oss << Information::base_toString() << ">";
  return oss.str();
}

InfoValue NormalizedParameter::getValueImpl() const { return value; }

void NormalizedParameter::setValueImpl(const InfoValue val) {
  // plain python numbers (V3 plan C3), range checked by NormalizedFloat
  if (const auto *integer = std::get_if<int32_t>(&val)) {
    value = NormalizedFloat(static_cast<int>(*integer));
    return;
  }
  if (const auto *real = std::get_if<float>(&val)) {
    value = NormalizedFloat(*real);
    return;
  }
  value = std::get<NormalizedFloat>(val);
}

std::string NormalizedParameter::toString() const {
  return parameter_toString(std::to_string(getTarget().get()));
}

InfoValue ScaledParameter::getValueImpl() const { return value; }

void ScaledParameter::setValueImpl(const InfoValue val) {
  if (const auto *integer = std::get_if<int32_t>(&val)) {
    value = LimitedInt16(static_cast<int>(*integer));
    return;
  }
  value = std::get<LimitedInt16>(val);
}

std::string ScaledParameter::toString() const {
  return parameter_toString(std::to_string(getTarget().get()));
}

InfoValue ShortParameter::getValueImpl() const { return value; }

void ShortParameter::setValueImpl(const InfoValue val) {
  if (const auto *integer = std::get_if<int32_t>(&val)) {
    value = static_cast<float>(*integer);
    return;
  }
  value = std::get<float>(val);
}

std::string ShortParameter::toString() const {
  return parameter_toString(std::to_string(getTarget()));
}
