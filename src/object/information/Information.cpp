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
 * @file Information.cpp
 * @brief Information information class
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */
#include "object/information/Information.h"

using namespace Object;

Information::Information(const std::optional<Object::DateTime> recorded_at,
                         const bool readonly)
    : recorded_at(recorded_at), readonly(readonly) {
  // Only user-provided timestamps are range checked. Read-only information is
  // decoded from a peer frame: lib60870 yields 1999-11-30 for an all-zero
  // CP56Time2a and 2100+ for a year byte >= 100. Throwing here used to abort
  // the whole ASDU and skip the remaining elements; the value is kept as
  // received instead and only rejected if it is ever encoded again
  // (from_time_point).
  if (recorded_at.has_value() && !readonly) {
    Assert_CP56Time2a(recorded_at->getWallClock());
  }
  processed_at = Object::DateTime::now();
};

InfoValue Information::getValueImpl() const { return std::monostate{}; }

void Information::setValueImpl(const InfoValue val){};

InfoQuality Information::getQualityImpl() const { return std::monostate{}; }

void Information::setQualityImpl(const InfoQuality val){};

InfoValue Information::getValue() {
  std::lock_guard<std::mutex> lock(mtx);
  return getValueImpl();
}

void Information::setValue(const InfoValue val) {
  if (readonly) {
    throw std::domain_error("Information is read-only!");
  }

  try {
    std::lock_guard<std::mutex> lock(mtx);
    setValueImpl(val);
  } catch (const std::bad_variant_access &e) {
    throw std::invalid_argument(
        "Invalid value, please provide an instance of the matching "
        "information object\n - Previous: " +
        InfoValue_toString(getValue()) +
        "\n - Proposed: " + InfoValue_toString(val));
  }
};

InfoQuality Information::getQuality() {
  std::lock_guard<std::mutex> lock(mtx);
  return getQualityImpl();
}

void Information::setQuality(const InfoQuality val) {
  if (readonly) {
    throw std::domain_error("Information is read-only!");
  }

  try {
    std::lock_guard<std::mutex> lock(mtx);
    setQualityImpl(val);
  } catch (const std::bad_variant_access &e) {
    throw std::invalid_argument(
        "Invalid quality, please provide an instance of the matching "
        "information object\n - Previous: " +
        InfoQuality_toString(getQuality()) +
        "\n - Proposed: " + InfoQuality_toString(val));
  }
};

void Information::setReadonly() {
  if (readonly) {
    return;
  }
  std::lock_guard<std::mutex> lock(mtx);
  readonly = true;
};

void Information::setRecordedAt(std::optional<Object::DateTime> val) {
  if (readonly) {
    return;
  }
  if (val.has_value()) {
    Assert_CP56Time2a(val->getWallClock());
  }
  std::lock_guard<std::mutex> lock(mtx);
  recorded_at = val;
}

void Information::setProcessedAt(Object::DateTime val) {
  std::lock_guard<std::mutex> lock(mtx);
  processed_at = val;
}

std::string Information::base_toString() const {
  std::ostringstream oss;
  oss << "recorded_at=" << TimePoint_toString(getRecordedAt())
      << ", processed_at=" << TimePoint_toString(getProcessedAt())
      << ", readonly=" << bool_toString(readonly) << " at " << std::hex
      << std::showbase << reinterpret_cast<std::uintptr_t>(this);
  return oss.str();
}

std::string Information::toString() const {
  std::ostringstream oss;
  oss << "<c104." << name() << " " << Information::base_toString() << ">";
  return oss.str();
}

Quality Information::acceptQuality(const Quality quality, const Quality allowed,
                                   const bool readonly, const char *className) {
  const Quality foreign = quality & ~allowed;
  if (foreign == Quality::None) {
    return quality;
  }
  if (readonly) {
    // peer data: reserved bits and bits of other types are dropped
    return quality & allowed;
  }
  throw std::invalid_argument(std::string(className) +
                              " does not support quality " +
                              Quality_toString(foreign));
}

LimitedUInt16 Information::acceptCP16Time2a(const LimitedUInt16 value,
                                            const bool readonly) {
  if (!readonly && value.get() > 59999) {
    throw std::overflow_error("CP16Time2a duration " +
                              std::to_string(value.get()) +
                              " ms exceeds 59999 ms");
  }
  return value;
}
