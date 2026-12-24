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
 * @file ScaledInfo.cpp
 * @brief ScaledInfo information class
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */
#include "object/information/ScaledInfo.h"

using namespace Object;

InfoValue ScaledInfo::getValueImpl() const { return actual; }

void ScaledInfo::setValueImpl(const InfoValue val) {
  // plain python numbers (V3 plan C3): an int arrives as int32_t, a float
  // as float; the limited types check the range (OverflowError)
  if (const auto *integer = std::get_if<int32_t>(&val)) {
    actual = LimitedInt16(static_cast<int>(*integer));
    return;
  }
  actual = std::get<LimitedInt16>(val);
}

InfoQuality ScaledInfo::getQualityImpl() const { return quality; }

void ScaledInfo::setQualityImpl(const InfoQuality val) {
  quality = acceptQuality(std::get<Quality>(val), qualityMask(), false,
                          name().c_str());
}

std::string ScaledInfo::toString() const {
  std::ostringstream oss;
  {
    // value members are written under the state mutex
    std::lock_guard<std::mutex> const lock(stateMutex());
    oss << "<c104." << name() << " actual=" << std::to_string(actual.get())
        << ", quality=" << Quality_toString(quality) << ", ";
  }
  oss << Information::base_toString() << ">";
  return oss.str();
}
