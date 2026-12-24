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
 * @file DoubleInfo.cpp
 * @brief DoubleInfo information class
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */
#include "object/information/DoubleInfo.h"

using namespace Object;

InfoValue DoubleInfo::getValueImpl() const { return state; }

void DoubleInfo::setValueImpl(const InfoValue val) {
  state = std::get<DoublePointValue>(val);
}

InfoQuality DoubleInfo::getQualityImpl() const { return quality; }

void DoubleInfo::setQualityImpl(const InfoQuality val) {
  quality = acceptQuality(std::get<Quality>(val), qualityMask(), false,
                          name().c_str());
}

std::string DoubleInfo::toString() const {
  std::ostringstream oss;
  {
    // value members are written under the state mutex
    std::lock_guard<std::mutex> const lock(stateMutex());
    oss << "<c104." << name() << " state=" << DoublePointValue_toString(state)
        << ", quality=" << Quality_toString(quality) << ", ";
  }
  oss << Information::base_toString() << ">";
  return oss.str();
}
