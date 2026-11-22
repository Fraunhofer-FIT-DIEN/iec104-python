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
 * @file DateTime.h
 * @brief date time with extra flags
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#ifndef C104_OBJECT_DATETIME_H
#define C104_OBJECT_DATETIME_H

#include <chrono>
#include <string>

#include <iec60870_common.h>

namespace Object {

/**
 * @brief Value type for a CP56Time2a time tag (IEC 60870-5-101 7.2.6.18)
 *
 * A DateTime holds the UTC instant of an event plus the information needed to
 * express it as a CP56Time2a wall-clock value: a timezone offset, the summer
 * time (SU) flag and the quality flags invalid (IV) and substituted (RES1).
 *
 * Model (V3-INTEGRATION-PLAN.md DEC-1):
 * - the instant is always UTC and never changes when the timezone changes;
 * - the wall clock on the wire is `instant + offset + (dst ? 1 h : 0)`, so a
 *   time tag with SU set shows the same instant as one with SU reset and a
 *   value one hour earlier;
 * - read-only values (decoded from a peer) reject every mutation.
 *
 * The class is a plain copyable value without internal locking: an owning
 * Information object protects it and hands out copies. Copy and assignment
 * keep every field, including the read-only flag.
 */
class DateTime {
public:
  /// @brief smallest and largest timezone offset accepted (one day)
  static constexpr std::chrono::seconds MAX_OFFSET{86400};

  /**
   * @brief Create a value for an instant
   * @param instant UTC instant
   * @param substituted RES1 flag: time tag was substituted by an intermediate
   * device or the module (not taken at the source)
   * @param invalid IV flag: time is not synchronized / not accurate
   * @param daylightSavingTime SU flag: the wall clock includes summer time
   * @param offset timezone offset of the wall clock, without summer time
   * @throws std::invalid_argument if offset is outside +-MAX_OFFSET or the
   * wall clock cannot be represented as CP56Time2a (years 2000..2099)
   */
  // implicit: a time_point is accepted wherever a DateTime is expected (no
  // flags, offset 0, range checked)
  DateTime(std::chrono::system_clock::time_point instant =
               std::chrono::system_clock::now(),
           bool substituted = false, bool invalid = false,
           bool daylightSavingTime = false,
           std::chrono::seconds offset = std::chrono::seconds(0));

  /**
   * @brief Decode a CP56Time2a value without range check, offset 0
   * @deprecated kept for existing callers, use fromCP56Time2a()
   */
  explicit DateTime(CP56Time2a time);

  /**
   * @brief Decode a CP56Time2a wall-clock value
   * @param time encoded value
   * @param offset timezone offset the sender used, without summer time
   * @param readonly mark the result read-only (peer data)
   * @param assumeDaylightSavingTime the wall clock includes summer time even
   * if the SU bit is not set (peer does not use the SU bit)
   * @return the decoded value; the year is not range checked (peer data must
   * not be rejected for a bad time tag, SECURITY.md L14)
   */
  [[nodiscard]] static DateTime
  fromCP56Time2a(const sCP56Time2a &time,
                 std::chrono::seconds offset = std::chrono::seconds(0),
                 bool readonly = false, bool assumeDaylightSavingTime = false);

  /// @throws std::invalid_argument if offset is outside +-MAX_OFFSET
  static void assertTimeZoneOffset(std::chrono::seconds offset);

  /// @brief current UTC instant, no flags, offset 0
  [[nodiscard]] static DateTime now();

  [[nodiscard]] std::chrono::system_clock::time_point getTime() const {
    return time;
  }

  [[nodiscard]] std::chrono::seconds getTimeZoneOffset() const {
    return offset;
  }

  [[nodiscard]] bool isSubstituted() const { return substituted; }

  [[nodiscard]] bool isInvalid() const { return invalid; }

  [[nodiscard]] bool isDaylightSavingTime() const { return dst; }

  /// @deprecated alias of isDaylightSavingTime()
  [[nodiscard]] bool isSummertime() const { return dst; }

  [[nodiscard]] bool isReadonly() const { return readonly; }

  /// @throws std::logic_error if read-only
  void setSubstituted(bool value);

  /// @throws std::logic_error if read-only
  void setInvalid(bool value);

  /// @throws std::logic_error if read-only
  void setDaylightSavingTime(bool value);

  /**
   * @brief Express the same instant in another timezone
   * @throws std::logic_error if read-only
   * @throws std::invalid_argument if offset is outside +-MAX_OFFSET
   */
  void setTimeZone(std::chrono::seconds offset, bool daylightSavingTime);

  /// @brief mark the value read-only (cannot be undone)
  void setReadonly() { readonly = true; }

  /**
   * @brief Writable copy of the same instant and flags in another timezone
   * @details also for read-only values (forwarding a received time tag)
   * @throws std::invalid_argument if offset is outside +-MAX_OFFSET
   */
  [[nodiscard]] DateTime inTimeZone(std::chrono::seconds offset,
                                    bool daylightSavingTime) const;

  /// @brief the wall clock shown on the wire, as a UTC-based time point
  [[nodiscard]] std::chrono::system_clock::time_point getWallClock() const;

  /**
   * @brief Encode as CP56Time2a
   * @param out target
   * @param dayOfWeek fill the day-of-week field (else 0 = not used)
   * @param summerBit write the SU flag; when false the SU bit is 0 and summer
   * time is only part of the wall clock
   * @throws std::invalid_argument if the wall clock is outside 2000..2099
   */
  void encode(sCP56Time2a &out, bool dayOfWeek = false,
              bool summerBit = true) const;

  /// @brief ISO 8601 wall clock with offset and flags, for repr and logs
  [[nodiscard]] std::string toString() const;

  /// @brief same instant and same flags (the offset is not compared)
  bool operator==(const DateTime &other) const;
  bool operator!=(const DateTime &other) const { return !(*this == other); }

private:
  /// @brief tag for the unchecked constructor used by decoding
  struct Unchecked {};
  explicit DateTime(Unchecked) {}

  void assertWritable() const;

  std::chrono::system_clock::time_point time;
  std::chrono::seconds offset{0};
  bool substituted{false};
  bool invalid{false};
  bool dst{false};
  bool readonly{false};
};

/**
 * @brief Time settings of a station (V3 plan DEC-5)
 * @details Outgoing time tags are re-expressed in the station's timezone
 * (same instant) and encoded with its interoperability options
 * (IEC 60870-5-104 9.6); incoming time tags are decoded with them. The
 * defaults (UTC, no summer time, no day of week, no SU bit) produce the same
 * bytes as c104 v2.
 */
struct StationTime {
  /// @brief offset of the station's wall clock from UTC, without summer time
  std::chrono::seconds offset{0};
  /// @brief the station's wall clock currently includes summer time
  bool daylightSavingTime{false};
  /// @brief time tags taken from processed_at (no recorded_at given) are
  /// flagged substituted
  bool autoSubstituted{false};
  /// @brief fill the day-of-week field (else 0 = not used)
  bool dayOfWeek{false};
  /// @brief send the SU bit; when false summer time is only part of the wall
  /// clock and incoming wall clocks are assumed to include it while
  /// daylightSavingTime is set
  bool summerBit{false};
  /// @brief clock synchronization supervision of the station expired: every
  /// outgoing time tag is flagged invalid (IEC 60870-5-104 7.6)
  bool forceInvalid{false};

  /// @brief decode a peer time tag (read-only, not range checked)
  [[nodiscard]] DateTime decode(const sCP56Time2a &time) const;

  /**
   * @brief encode a time tag in this timezone
   * @param value instant and flags
   * @param out target
   * @param generated the module took the time (no recorded_at), applies
   * autoSubstituted
   * @throws std::invalid_argument if the wall clock is outside 2000..2099
   */
  void encode(const DateTime &value, sCP56Time2a &out,
              bool generated = false) const;
};

} // namespace Object

/// @brief compatibility alias for code that used the global name
using DateTime = Object::DateTime;

#endif // C104_OBJECT_DATETIME_H
