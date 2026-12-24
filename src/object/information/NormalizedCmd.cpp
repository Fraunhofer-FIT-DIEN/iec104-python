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
 * @file NormalizedCmd.cpp
 * @brief NormalizedCmd information class
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */
#include "object/information/NormalizedCmd.h"

using namespace Object;

InfoValue NormalizedCmd::getValueImpl() const { return target; }

void NormalizedCmd::setValueImpl(const InfoValue val) {
  // plain python numbers (V3 plan C3): an int arrives as int32_t, a float
  // as float; the limited types check the range (OverflowError)
  if (const auto *integer = std::get_if<int32_t>(&val)) {
    target = NormalizedFloat(static_cast<int>(*integer));
    return;
  }
  if (const auto *real = std::get_if<float>(&val)) {
    target = NormalizedFloat(*real);
    return;
  }
  target = std::get<NormalizedFloat>(val);
}

std::string NormalizedCmd::toString() const {
  std::ostringstream oss;
  {
    // value members are written under the state mutex
    std::lock_guard<std::mutex> const lock(stateMutex());
    oss << "<c104." << name() << " target=" << std::to_string(target.get())
        << ", qualifier=" << std::to_string(qualifier.get()) << ", ";
  }
  oss << Information::base_toString() << ">";
  return oss.str();
}
