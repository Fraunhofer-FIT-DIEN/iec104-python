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
 * @file test_object_datetime.cpp
 * @brief tests for the Object::DateTime value type (ticket B1)
 *
 * @package iec104-python
 * @namespace tests
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <stdexcept>

#include "object/DateTime.h"
#include "types.h"

using namespace std::chrono_literals;

namespace {

std::chrono::system_clock::time_point fromMs(const long long ms) {
  return std::chrono::system_clock::time_point(std::chrono::milliseconds(ms));
}

// 2024-03-01T12:34:56.789Z, a Friday
constexpr long long T0 = 1709296496789LL;

struct Fields {
  int year, month, day, hour, minute, second, ms, dow;
};

Fields fields(const sCP56Time2a &t) {
  auto c = t;
  return {CP56Time2a_getYear(&c),        CP56Time2a_getMonth(&c),
          CP56Time2a_getDayOfMonth(&c),  CP56Time2a_getHour(&c),
          CP56Time2a_getMinute(&c),      CP56Time2a_getSecond(&c),
          CP56Time2a_getMillisecond(&c), CP56Time2a_getDayOfWeek(&c)};
}

} // namespace

TEST_CASE("B1: DateTime wall clock and CP56Time2a round trip",
          "[object][datetime]") {
  struct Case {
    std::chrono::seconds offset;
    bool dst;
    int hour, minute;
  };
  const Case cases[] = {
      {0s, false, 12, 34},    {3600s, false, 13, 34}, {3600s, true, 14, 34},
      {-12600s, false, 9, 4}, {-12600s, true, 10, 4},
  };
  for (const auto &c : cases) {
    INFO("offset " << c.offset.count() << " dst " << c.dst);
    Object::DateTime dt(fromMs(T0), false, false, c.dst, c.offset);
    REQUIRE(dt.getTime() == fromMs(T0));

    sCP56Time2a encoded{};
    dt.encode(encoded);
    const auto f = fields(encoded);
    REQUIRE(f.year == 24);
    REQUIRE(f.month == 3);
    REQUIRE(f.day == 1);
    REQUIRE(f.hour == c.hour);
    REQUIRE(f.minute == c.minute);
    REQUIRE(f.second == 56);
    REQUIRE(f.ms == 789);
    REQUIRE(f.dow == 0); // not used unless requested
    REQUIRE(CP56Time2a_isSummerTime(&encoded) == c.dst);

    // decoding with the same offset gives the original instant
    auto back = Object::DateTime::fromCP56Time2a(encoded, c.offset, true);
    REQUIRE(back.getTime() == fromMs(T0));
    REQUIRE(back.isDaylightSavingTime() == c.dst);
    REQUIRE(back.getTimeZoneOffset() == c.offset);
    REQUIRE(back.isReadonly());
  }
}

TEST_CASE("B1: DateTime timezone change keeps the instant",
          "[object][datetime]") {
  Object::DateTime dt(fromMs(T0));
  dt.setTimeZone(7200s, true);
  REQUIRE(dt.getTime() == fromMs(T0));
  REQUIRE(dt.getTimeZoneOffset() == 7200s);
  REQUIRE(dt.isDaylightSavingTime());
  REQUIRE(dt.getWallClock() == fromMs(T0) + 3h);
  REQUIRE_THROWS_AS(dt.setTimeZone(86401s, false), std::invalid_argument);
  REQUIRE_THROWS_AS(dt.setTimeZone(-86401s, false), std::invalid_argument);
  REQUIRE_THROWS_AS(Object::DateTime(fromMs(T0), false, false, false, 90000s),
                    std::invalid_argument);
}

TEST_CASE("B1: DateTime flags round trip", "[object][datetime]") {
  for (int bits = 0; bits < 8; ++bits) {
    const bool sb = (bits & 1) != 0;
    const bool iv = (bits & 2) != 0;
    const bool su = (bits & 4) != 0;
    Object::DateTime dt(fromMs(T0), sb, iv, su);
    sCP56Time2a encoded{};
    dt.encode(encoded);
    REQUIRE(CP56Time2a_isSubstituted(&encoded) == sb);
    REQUIRE(CP56Time2a_isInvalid(&encoded) == iv);
    REQUIRE(CP56Time2a_isSummerTime(&encoded) == su);
    auto back = Object::DateTime::fromCP56Time2a(encoded);
    REQUIRE(back == dt);
  }
  // summer bit not used: SU stays 0, summer time is part of the wall clock
  Object::DateTime summer(fromMs(T0), false, false, true);
  sCP56Time2a encoded{};
  summer.encode(encoded, false, false);
  REQUIRE_FALSE(CP56Time2a_isSummerTime(&encoded));
  REQUIRE(fields(encoded).hour == 13);
}

TEST_CASE("B1: DateTime day of week", "[object][datetime]") {
  sCP56Time2a encoded{};
  Object::DateTime(fromMs(T0)).encode(encoded, true);
  REQUIRE(fields(encoded).dow == 5); // Friday
  // 2024-03-03 is a Sunday
  Object::DateTime(fromMs(T0 + 2 * 86400000LL)).encode(encoded, true);
  REQUIRE(fields(encoded).dow == 7);
  // the wall clock decides: 23:30 UTC on Sunday is Monday in +01:00
  const long long sunday2330 = 1709508600000LL; // 2024-03-03T23:30:00Z
  Object::DateTime(fromMs(sunday2330), false, false, false, 3600s)
      .encode(encoded, true);
  REQUIRE(fields(encoded).dow == 1);
}

TEST_CASE("B1: DateTime copies keep read-only and offset",
          "[object][datetime]") {
  sCP56Time2a encoded{};
  Object::DateTime(fromMs(T0)).encode(encoded);
  const auto received = Object::DateTime::fromCP56Time2a(encoded, 3600s, true);
  Object::DateTime copy = received;
  REQUIRE(copy.isReadonly());
  REQUIRE(copy.getTimeZoneOffset() == 3600s);
  Object::DateTime assigned;
  assigned = received;
  REQUIRE(assigned.isReadonly());
  REQUIRE_THROWS_AS(assigned.setInvalid(true), std::logic_error);
  REQUIRE_THROWS_AS(assigned.setSubstituted(true), std::logic_error);
  REQUIRE_THROWS_AS(assigned.setDaylightSavingTime(true), std::logic_error);
  REQUIRE_THROWS_AS(assigned.setTimeZone(0s, false), std::logic_error);
}

TEST_CASE("B1: DateTime range 2000..2099 on construction and encoding",
          "[object][datetime]") {
  const long long y2000 = 946684800000LL;  // 2000-01-01T00:00:00Z
  const long long y2100 = 4102444800000LL; // 2100-01-01T00:00:00Z
  REQUIRE_NOTHROW(Object::DateTime(fromMs(y2000)));
  REQUIRE_NOTHROW(Object::DateTime(fromMs(y2100 - 1)));
  REQUIRE_THROWS_AS(Object::DateTime(fromMs(y2000 - 1)), std::invalid_argument);
  REQUIRE_THROWS_AS(Object::DateTime(fromMs(y2100)), std::invalid_argument);
  // the wall clock is checked: 23:30 on 2099-12-31 UTC is 2100 in +01:00
  REQUIRE_THROWS_AS(
      Object::DateTime(fromMs(y2100 - 1800000), false, false, false, 3600s),
      std::invalid_argument);

  // decoding never rejects: an all-zero CP56Time2a is peer data
  sCP56Time2a zero{};
  REQUIRE_NOTHROW(Object::DateTime::fromCP56Time2a(zero, 0s, true));
  // but a decoded out-of-range value cannot be encoded again
  sCP56Time2a out{};
  auto decoded = Object::DateTime::fromCP56Time2a(zero, 0s, true);
  REQUIRE_THROWS_AS(decoded.encode(out), std::invalid_argument);
}

TEST_CASE("B1: DateTime toString", "[object][datetime]") {
  REQUIRE(Object::DateTime(fromMs(T0)).toString() ==
          "2024-03-01T12:34:56.789+00:00");
  REQUIRE(Object::DateTime(fromMs(T0), true, true, true, -12600s).toString() ==
          "2024-03-01T10:04:56.789-02:30 SU IV SB");
  sCP56Time2a encoded{};
  Object::DateTime(fromMs(T0)).encode(encoded);
  REQUIRE(Object::DateTime::fromCP56Time2a(encoded, 0s, true).toString() ==
          "2024-03-01T12:34:56.789+00:00 (read-only)");
}

TEST_CASE("B4: StationTime encodes in the station timezone",
          "[object::datetime][B4]") {
  // T0 = 2024-03-01T12:34:56.789Z, a Friday
  const Object::DateTime tag(fromMs(T0), false, true, true,
                             std::chrono::hours(-5));
  sCP56Time2a out{};

  SECTION("defaults: UTC, no SU bit, no day of week (bytes of c104 v2)") {
    const Object::StationTime settings{};
    settings.encode(tag, out);
    REQUIRE(CP56Time2a_toMsTimestamp(&out) == static_cast<uint64_t>(T0));
    REQUIRE_FALSE(CP56Time2a_isSummerTime(&out));
    REQUIRE(CP56Time2a_getDayOfWeek(&out) == 0);
    REQUIRE(CP56Time2a_isInvalid(&out)); // flags of the tag are kept
    REQUIRE_FALSE(CP56Time2a_isSubstituted(&out));
  }

  SECTION("+01:00 without summer time") {
    Object::StationTime settings{};
    settings.offset = 1h;
    settings.encode(tag, out);
    REQUIRE(CP56Time2a_toMsTimestamp(&out) ==
            static_cast<uint64_t>(T0 + 3600000));
    REQUIRE_FALSE(CP56Time2a_isSummerTime(&out));
  }

  SECTION("+01:00 with summer time, SU bit option off: folded into the clock") {
    Object::StationTime settings{};
    settings.offset = 1h;
    settings.daylightSavingTime = true;
    settings.encode(tag, out);
    REQUIRE(CP56Time2a_toMsTimestamp(&out) ==
            static_cast<uint64_t>(T0 + 7200000));
    REQUIRE_FALSE(CP56Time2a_isSummerTime(&out));
    // decoding with the same settings gives the original instant
    REQUIRE(settings.decode(out).getTime() == fromMs(T0));
  }

  SECTION("+01:00 with summer time and SU bit option") {
    Object::StationTime settings{};
    settings.offset = 1h;
    settings.daylightSavingTime = true;
    settings.summerBit = true;
    settings.dayOfWeek = true;
    settings.encode(tag, out);
    REQUIRE(CP56Time2a_toMsTimestamp(&out) ==
            static_cast<uint64_t>(T0 + 7200000));
    REQUIRE(CP56Time2a_isSummerTime(&out));
    REQUIRE(CP56Time2a_getDayOfWeek(&out) == 5); // Friday
    const auto decoded = settings.decode(out);
    REQUIRE(decoded.getTime() == fromMs(T0));
    REQUIRE(decoded.isDaylightSavingTime());
    REQUIRE(decoded.getTimeZoneOffset() == 1h);
    REQUIRE(decoded.isReadonly());
  }

  SECTION("module generated time tags can be flagged substituted") {
    Object::StationTime settings{};
    settings.autoSubstituted = true;
    settings.encode(tag, out, false);
    REQUIRE_FALSE(CP56Time2a_isSubstituted(&out));
    settings.encode(tag, out, true);
    REQUIRE(CP56Time2a_isSubstituted(&out));
  }

  SECTION("a read-only tag is re-expressed without modifying it") {
    sCP56Time2a peer{};
    tag.encode(peer);
    const auto received = Object::DateTime::fromCP56Time2a(peer, -5h, true);
    Object::StationTime settings{};
    settings.offset = 2h;
    REQUIRE_NOTHROW(settings.encode(received, out));
    REQUIRE(received.getTimeZoneOffset() == -5h);
    REQUIRE(CP56Time2a_toMsTimestamp(&out) ==
            static_cast<uint64_t>(T0 + 7200000));
  }

  SECTION("wall clock outside 2000..2099 in the station timezone") {
    const Object::DateTime early(fromMs(946684800000LL + 1800000)); // 00:30Z
    Object::StationTime settings{};
    settings.offset = -1h;
    REQUIRE_THROWS_AS(settings.encode(early, out), std::invalid_argument);
  }
}

TEST_CASE("B5: StationTime forceInvalid flags every time tag",
          "[object::datetime][B5]") {
  const Object::DateTime tag(fromMs(T0));
  sCP56Time2a out{};
  Object::StationTime settings{};
  settings.encode(tag, out);
  REQUIRE_FALSE(CP56Time2a_isInvalid(&out));
  settings.forceInvalid = true;
  settings.encode(tag, out);
  REQUIRE(CP56Time2a_isInvalid(&out));
  REQUIRE_FALSE(tag.isInvalid()); // the tag itself is not modified
}
