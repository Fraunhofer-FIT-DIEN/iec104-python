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
 * @file DateTimePy.cpp
 * @brief python bindings of DateTime
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "bindings.h"

#include <stdexcept>

using namespace pybind11::literals;

namespace {

/// run a DateTime setter, read-only values raise ValueError in python
template <typename Fn> void writeOrValueError(Fn &&fn) {
  try {
    fn();
  } catch (const std::logic_error &e) {
    throw py::value_error(e.what());
  }
}

} // namespace

Object::DateTime DateTime_fromPython(const py::handle &value,
                                     const bool substituted, const bool invalid,
                                     const bool daylightSavingTime) {
  const auto datetime = py::module_::import("datetime");
  if (!py::isinstance(value, datetime.attr("datetime"))) {
    throw py::type_error("expected datetime.datetime");
  }
  // integer microseconds, never a float timestamp (V3 plan DEC-4)
  const py::object naive = value.attr("replace")("tzinfo"_a = py::none());
  const py::object epoch = datetime.attr("datetime")(1970, 1, 1);
  const py::object microsecond =
      datetime.attr("timedelta")("microseconds"_a = 1);
  py::object local = naive.attr("__sub__")(epoch);

  std::chrono::seconds offset{0};
  bool dst = daylightSavingTime;
  const py::object utcOffset = value.attr("utcoffset")();
  if (utcOffset.is_none()) {
    // naive values are local time of this host, as in c104 v2 (DEC-4); the
    // time tag keeps timezone offset 0 (UTC wall clock on the wire, as in v2)
    py::object localOffset;
    try {
      localOffset = value.attr("astimezone")().attr("utcoffset")();
    } catch (py::error_already_set &e) {
      if (!e.matches(PyExc_OverflowError) && !e.matches(PyExc_OSError) &&
          !e.matches(PyExc_ValueError)) {
        throw;
      }
      throw std::invalid_argument(
          "datetime cannot be represented as CP56Time2a, the supported "
          "range is 2000-01-01T00:00:00Z up to 2099-12-31T23:59:59.999Z");
    }
    local = local.attr("__sub__")(localOffset);
  } else {
    // aware: the UTC offset becomes the timezone offset; a summer time part
    // reported by the tzinfo is kept as the SU flag instead (wall clock =
    // instant + offset + 1 h)
    py::object standard = utcOffset;
    const py::object dstPart = value.attr("dst")();
    if (!dstPart.is_none() &&
        dstPart.attr("total_seconds")().cast<double>() != 0.0) {
      dst = true;
      standard = utcOffset.attr("__sub__")(dstPart);
    }
    offset = std::chrono::seconds(
        standard
            .attr("__floordiv__")(datetime.attr("timedelta")("seconds"_a = 1))
            .cast<long long>());
    local = local.attr("__sub__")(utcOffset);
  }
  // a requested SU flag does not move the instant, it only changes the wall
  // clock on the wire
  const auto us = local.attr("__floordiv__")(microsecond).cast<long long>();
  const auto instant = std::chrono::system_clock::time_point(
      std::chrono::duration_cast<std::chrono::system_clock::duration>(
          std::chrono::microseconds(us)));
  return Object::DateTime(instant, substituted, invalid, dst, offset);
}

py::object DateTime_toPython(const Object::DateTime &value) {
  const auto datetime = py::module_::import("datetime");
  const auto us = std::chrono::duration_cast<std::chrono::microseconds>(
                      value.getTime().time_since_epoch())
                      .count();
  const auto total = value.getTimeZoneOffset() +
                     (value.isDaylightSavingTime() ? std::chrono::seconds(3600)
                                                   : std::chrono::seconds(0));
  const py::object utc = datetime.attr("timezone").attr("utc");
  const py::object zone = datetime.attr("timezone")(
      datetime.attr("timedelta")("seconds"_a = total.count()));
  const py::object epoch =
      datetime.attr("datetime")(1970, 1, 1, "tzinfo"_a = utc);
  const py::object instant =
      epoch.attr("__add__")(datetime.attr("timedelta")("microseconds"_a = us));
  return instant.attr("astimezone")(zone);
}

void init_date_time(py::module_ &m) {
  py::class_<Object::DateTime>(
      m, "DateTime",
      R"def(This class represents a CP56Time2a time tag: an instant in time with a timezone and the IEC 60870-5 time quality flags.

Two DateTime values are equal if they denote the same instant and carry the same flags (substituted, invalid,
daylight_saving_time); timezone_offset and readonly are not compared. A DateTime is never equal to an object of another
type, including datetime.datetime. To compare with a datetime.datetime, wrap it: c104.DateTime(value) == point.recorded_at
compares instant and flags, so a received time tag with the invalid flag set differs from the wrapped value. To compare
only the instant, compare the value of both: c104.DateTime(value).value == point.recorded_at.value. value is always
timezone-aware, comparing it with a naive datetime.datetime raises TypeError.)def")
      .def(
          py::init(&DateTime_fromPython),
          R"def(__init__(self: c104.DateTime, value: datetime.datetime, substituted: bool = False, invalid: bool = False, daylight_saving_time: bool = False) -> None

create a new time tag

A naive datetime is interpreted as local time of this host (as in c104 v2) and gets timezone_offset 0. A timezone-aware datetime contributes its UTC offset as timezone_offset; a summer
time part reported by its tzinfo sets daylight_saving_time. The instant never changes when the timezone changes, only the
wall clock that is transmitted (CP56Time2a carries local wall-clock time).

Parameters
----------
value: datetime.datetime
    the instant, naive values are local time
substituted: bool
    the time tag was not taken at the source but substituted by an intermediate device (RES1 bit)
invalid: bool
    the clock was not synchronized, the time may be inaccurate (IV bit)
daylight_saving_time: bool
    the wall clock includes summer time (SU bit)

Raises
------
ValueError
    the wall clock is outside the CP56Time2a range 2000..2099

Example
-------
>>> import datetime
>>> tag = c104.DateTime(datetime.datetime.now(datetime.timezone.utc), invalid=True)
)def",
          "value"_a, "substituted"_a = false, "invalid"_a = false,
          "daylight_saving_time"_a = false)
      .def_static(
          "now", []() { return Object::DateTime::now(); },
          R"def(now() -> c104.DateTime

current UTC time without flags

Returns
-------
c104.DateTime
    the current time
)def")
      .def_property_readonly("value", &DateTime_toPython,
                             "datetime.datetime: the instant as timezone-aware "
                             "datetime in the timezone of this time tag "
                             "(read-only)")
      .def_property_readonly(
          "timezone_offset",
          [](const Object::DateTime &self) {
            return py::module_::import("datetime")
                .attr("timedelta")("seconds"_a =
                                       self.getTimeZoneOffset().count());
          },
          "datetime.timedelta: offset of the wall clock from UTC, without "
          "summer time (read-only)")
      .def_property_readonly("readonly", &Object::DateTime::isReadonly,
                             "bool: True for time tags received from a peer, "
                             "they cannot be modified (read-only)")
      .def_property(
          "substituted", &Object::DateTime::isSubstituted,
          [](Object::DateTime &self, const bool value) {
            writeOrValueError([&] { self.setSubstituted(value); });
          },
          "bool: the time tag was substituted by an intermediate device (RES1 "
          "bit), raises ValueError if read-only")
      .def_property(
          "invalid", &Object::DateTime::isInvalid,
          [](Object::DateTime &self, const bool value) {
            writeOrValueError([&] { self.setInvalid(value); });
          },
          "bool: the time may be inaccurate (IV bit), raises ValueError if "
          "read-only")
      .def_property(
          "daylight_saving_time", &Object::DateTime::isDaylightSavingTime,
          [](Object::DateTime &self, const bool value) {
            writeOrValueError([&] { self.setDaylightSavingTime(value); });
          },
          "bool: the wall clock includes summer time (SU bit), raises "
          "ValueError if read-only")
      // is_operator: other types yield NotImplemented, so == None and
      // == datetime.datetime are False instead of raising TypeError
      .def(
          "__eq__",
          [](const Object::DateTime &self, const Object::DateTime &other) {
            return self == other;
          },
          py::is_operator())
      .def(
          "__ne__",
          [](const Object::DateTime &self, const Object::DateTime &other) {
            return self != other;
          },
          py::is_operator())
      .def("__str__", &Object::DateTime::toString)
      .def("__format__",
           [](const Object::DateTime &self, const std::string &spec) {
             // format like the ISO string, so width/alignment specs work
             return py::str(self.toString()).attr("__format__")(spec);
           })
      .def("__repr__", [](const Object::DateTime &self) {
        return "<c104.DateTime " + self.toString() + ">";
      });

  // optional DateTime arguments also accept a datetime.datetime, see
  // object/DateTimeCaster.h
}
