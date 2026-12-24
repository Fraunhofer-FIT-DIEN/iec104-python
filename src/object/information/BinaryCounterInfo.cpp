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
 * @file BinaryCounterInfo.cpp
 * @brief BinaryCounterInfo information class
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */
#include "object/information/BinaryCounterInfo.h"

using namespace Object;

InfoValue BinaryCounterInfo::getValueImpl() const { return counter; }

void BinaryCounterInfo::setValueImpl(const InfoValue val) {
  const auto value = std::get<int32_t>(val);
  // two's complement wrap of an up-counting value (2^31 - 1 -> -2^31):
  // carry in the current period (CY, 101 7.2.6.9)
  if (counter > 0 && value < 0 &&
      static_cast<int64_t>(counter) - static_cast<int64_t>(value) >
          static_cast<int64_t>(INT32_MAX)) {
    carryPending = true;
  }
  counter = value;
}

BinaryCounterInfo::Reading BinaryCounterInfo::getReported() const {
  std::lock_guard<std::mutex> const lock(stateMutex());
  if (frozen.has_value()) {
    return frozen.value();
  }
  return {counter, sequence, quality};
}

std::optional<int32_t> BinaryCounterInfo::getFrozenValue() const {
  std::lock_guard<std::mutex> const lock(stateMutex());
  if (frozen.has_value()) {
    return frozen->value;
  }
  return std::nullopt;
}

void BinaryCounterInfo::freeze(const bool reset) {
  if (isReadonly()) {
    throw std::domain_error("Information is read-only!");
  }
  std::lock_guard<std::mutex> const lock(stateMutex());
  sequence = LimitedUInt5(static_cast<int>((sequence.get() + 1) % 32));
  BinaryCounterQuality flags = quality;
  if (carryPending) {
    flags = flags | BinaryCounterQuality::Carry;
  }
  if (adjustedPending) {
    flags = flags | BinaryCounterQuality::Adjusted;
  }
  // the time tag of a frozen reading is the time of the freeze (D4)
  frozen = Reading{counter, sequence, flags, Object::DateTime::now()};
  carryPending = false;
  adjustedPending = false;
  if (reset) {
    counter = 0;
    adjustedPending = true;
  }
}

void BinaryCounterInfo::reset() {
  if (isReadonly()) {
    throw std::domain_error("Information is read-only!");
  }
  std::lock_guard<std::mutex> const lock(stateMutex());
  counter = 0;
  sequence = LimitedUInt5(static_cast<int>((sequence.get() + 1) % 32));
  adjustedPending = true;
}

void BinaryCounterInfo::adoptFreezeState(const BinaryCounterInfo &previous) {
  Reading previousFrozen{};
  bool hasFrozen = false;
  bool carry = false;
  bool adjusted = false;
  {
    std::lock_guard<std::mutex> const lock(previous.stateMutex());
    if (previous.frozen.has_value()) {
      previousFrozen = previous.frozen.value();
      hasFrozen = true;
    }
    carry = previous.carryPending;
    adjusted = previous.adjustedPending;
  }
  std::lock_guard<std::mutex> const lock(stateMutex());
  if (hasFrozen) {
    frozen = previousFrozen;
  }
  carryPending = carryPending || carry;
  adjustedPending = adjustedPending || adjusted;
}

InfoQuality BinaryCounterInfo::getQualityImpl() const { return quality; }

void BinaryCounterInfo::setQualityImpl(const InfoQuality val) {
  quality = std::get<BinaryCounterQuality>(val);
}

std::string BinaryCounterInfo::toString() const {
  std::ostringstream oss;
  {
    // value members are written under the state mutex, a freeze requested by
    // a master runs on a lib60870 thread
    std::lock_guard<std::mutex> const lock(stateMutex());
    oss << "<c104." << name() << " counter=" << std::to_string(counter)
        << ", sequence=" << std::to_string(sequence.get())
        << ", quality=" << BinaryCounterQuality_toString(quality);
    if (frozen.has_value()) {
      oss << ", frozen=" << std::to_string(frozen->value);
    }
  }
  oss << ", " << Information::base_toString() << ">";
  return oss.str();
}
