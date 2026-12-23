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
 * @file DateTime.cpp
 * @brief date time with extra flags
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "DateTime.h"
#include "types.h"

#include <cstdio>
#include <ctime>
#include <stdexcept>

using namespace std::chrono_literals;

namespace {

void assertOffset(const std::chrono::seconds offset) {
  if (offset < -Object::DateTime::MAX_OFFSET ||
      offset > Object::DateTime::MAX_OFFSET) {
    throw std::invalid_argument(
        "Timezone offset must be in range -86400..86400 seconds, got " +
        std::to_string(offset.count()));
  }
}

std::chrono::system_clock::duration dstShift(const bool dst) {
  return dst ? std::chrono::hours(1) : std::chrono::hours(0);
}

std::int64_t toMillis(const std::chrono::system_clock::time_point tp) {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             tp.time_since_epoch())
      .count();
}

/// floor division, also for instants before 1970
std::int64_t floorDiv(const std::int64_t a, const std::int64_t b) {
  return a / b - ((a % b != 0) && ((a < 0) != (b < 0)) ? 1 : 0);
}

bool gmtime_safe(const std::time_t *timep, std::tm *result) {
#if defined(_WIN32)
  return gmtime_s(result, timep) == 0;
#else
  return gmtime_r(timep, result) != nullptr;
#endif
}

} // namespace

namespace Object {

DateTime::DateTime(const std::chrono::system_clock::time_point instant,
                   const bool substituted, const bool invalid,
                   const bool daylightSavingTime,
                   const std::chrono::seconds offset)
    : time(instant), offset(offset), substituted(substituted), invalid(invalid),
      dst(daylightSavingTime) {
  assertOffset(offset);
  Assert_CP56Time2a(getWallClock());
}

DateTime::DateTime(CP56Time2a time)
    : DateTime(fromCP56Time2a(*time, 0s, false)) {}

void DateTime::assertTimeZoneOffset(const std::chrono::seconds offset) {
  assertOffset(offset);
}

DateTime DateTime::fromCP56Time2a(const sCP56Time2a &time,
                                  const std::chrono::seconds offset,
                                  const bool readonly,
                                  const bool assumeDaylightSavingTime) {
  assertOffset(offset);
  // CP56Time2a_toMsTimestamp interprets the fields as UTC wall clock
  auto encoded = time;
  const auto wall = std::chrono::system_clock::time_point(
      std::chrono::milliseconds(CP56Time2a_toMsTimestamp(&encoded)));
  DateTime result{Unchecked{}};
  result.dst = CP56Time2a_isSummerTime(&encoded) || assumeDaylightSavingTime;
  result.offset = offset;
  result.time = wall - offset - dstShift(result.dst);
  result.invalid = CP56Time2a_isInvalid(&encoded);
  result.substituted = CP56Time2a_isSubstituted(&encoded);
  result.readonly = readonly;
  return result;
}

DateTime DateTime::now() { return DateTime(std::chrono::system_clock::now()); }

void DateTime::assertWritable() const {
  if (readonly) {
    throw std::logic_error("DateTime is read-only (received from a peer)");
  }
}

void DateTime::setSubstituted(const bool value) {
  assertWritable();
  substituted = value;
}

void DateTime::setInvalid(const bool value) {
  assertWritable();
  invalid = value;
}

void DateTime::setDaylightSavingTime(const bool value) {
  assertWritable();
  dst = value;
}

void DateTime::setTimeZone(const std::chrono::seconds newOffset,
                           const bool daylightSavingTime) {
  assertWritable();
  assertOffset(newOffset);
  offset = newOffset;
  dst = daylightSavingTime;
}

DateTime DateTime::inTimeZone(const std::chrono::seconds newOffset,
                              const bool daylightSavingTime) const {
  assertOffset(newOffset);
  DateTime result = *this;
  result.offset = newOffset;
  result.dst = daylightSavingTime;
  result.readonly = false;
  return result;
}

DateTime StationTime::decode(const sCP56Time2a &time) const {
  return DateTime::fromCP56Time2a(time, offset, true,
                                  daylightSavingTime && !summerBit);
}

void StationTime::encode(const DateTime &value, sCP56Time2a &out,
                         const bool generated) const {
  auto local = value.inTimeZone(offset, daylightSavingTime);
  if (generated && autoSubstituted) {
    local.setSubstituted(true);
  }
  if (forceInvalid) {
    local.setInvalid(true);
  }
  local.encode(out, dayOfWeek, summerBit);
}

std::chrono::system_clock::time_point DateTime::getWallClock() const {
  return time + offset + dstShift(dst);
}

void DateTime::encode(sCP56Time2a &out, const bool dayOfWeek,
                      const bool summerBit) const {
  const auto wall = getWallClock();
  Assert_CP56Time2a(wall);
  const auto millis = toMillis(wall);
  CP56Time2a_createFromMsTimestamp(&out, static_cast<std::uint64_t>(millis));
  if (dayOfWeek) {
    // 1970-01-01 was a Thursday; CP56Time2a: 1 = Monday .. 7 = Sunday
    const auto days = floorDiv(millis, 86400000LL);
    CP56Time2a_setDayOfWeek(&out,
                            static_cast<int>(((days + 3) % 7 + 7) % 7) + 1);
  }
  CP56Time2a_setSummerTime(&out, summerBit && dst);
  CP56Time2a_setInvalid(&out, invalid);
  CP56Time2a_setSubstituted(&out, substituted);
}

std::string DateTime::toString() const {
  const auto millis = toMillis(getWallClock());
  const std::time_t seconds =
      static_cast<std::time_t>(floorDiv(millis, 1000LL));
  const int ms = static_cast<int>(millis - floorDiv(millis, 1000LL) * 1000);
  std::tm tm{};
  if (!gmtime_safe(&seconds, &tm)) {
    return "<DateTime invalid>";
  }
  const auto total =
      std::chrono::duration_cast<std::chrono::minutes>(offset + dstShift(dst))
          .count();
  const char sign = total < 0 ? '-' : '+';
  const auto absMinutes = total < 0 ? -total : total;

  char buffer[64];
  std::snprintf(buffer, sizeof(buffer),
                "%04d-%02d-%02dT%02d:%02d:%02d.%03d%c%02lld:%02lld",
                tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour,
                tm.tm_min, tm.tm_sec, ms, sign,
                static_cast<long long>(absMinutes / 60),
                static_cast<long long>(absMinutes % 60));
  std::string result(buffer);
  if (dst) {
    result += " SU";
  }
  if (invalid) {
    result += " IV";
  }
  if (substituted) {
    result += " SB";
  }
  if (readonly) {
    result += " (read-only)";
  }
  return result;
}

bool DateTime::operator==(const DateTime &other) const {
  return time == other.time && substituted == other.substituted &&
         invalid == other.invalid && dst == other.dst;
}

} // namespace Object
