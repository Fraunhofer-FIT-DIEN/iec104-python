/**
 * Copyright 2020-2026 Fraunhofer Institute for Applied Information Technology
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
 * @file StationPy.cpp
 * @brief python bindings of Station
 *
 * @package iec104-python
 * @namespace
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "bindings.h"
#include "module/Tuple.h"
#include "transformer/Type.h"

using namespace pybind11::literals;

namespace {

py::object seconds_toTimedelta(const std::chrono::seconds value) {
  return py::module_::import("datetime")
      .attr("timedelta")("seconds"_a = value.count());
}

std::chrono::seconds timedelta_toSeconds(const py::handle &value) {
  const auto datetime = py::module_::import("datetime");
  if (!py::isinstance(value, datetime.attr("timedelta"))) {
    throw py::type_error("expected datetime.timedelta");
  }
  const auto us = value
                      .attr("__floordiv__")(
                          datetime.attr("timedelta")("microseconds"_a = 1))
                      .cast<long long>();
  if (us % 1000000 != 0) {
    throw std::invalid_argument("Timezone offset must be whole seconds");
  }
  return std::chrono::seconds(us / 1000000);
}

std::optional<std::chrono::microseconds>
optionalTimedelta_toMicroseconds(const py::handle &value) {
  if (value.is_none()) {
    return std::nullopt;
  }
  const auto datetime = py::module_::import("datetime");
  if (!py::isinstance(value, datetime.attr("timedelta"))) {
    throw py::type_error("expected datetime.timedelta or None");
  }
  return std::chrono::microseconds(value
                                       .attr("__floordiv__")(datetime.attr(
                                           "timedelta")("microseconds"_a = 1))
                                       .cast<long long>());
}

} // namespace

void init_station(py::module_ &m) {
  py::class_<Object::Station, std::shared_ptr<Object::Station>>(
      m, "Station",
      "This class represents local or remote stations and provides access to "
      "meta-information and containing points")
      .def_property_readonly("server", &Object::Station::getServer,
                             "c104.Server | None : parent Server of "
                             "local station (read-only)")
      .def_property_readonly("connection", &Object::Station::getConnection,
                             "c104.Connection | None : parent "
                             "Connection of non-local station (read-only)")
      .def_property_readonly(
          "common_address", &Object::Station::getCommonAddress,
          "int: common address of this station (1-65534) (read-only)",
          py::return_value_policy::copy)
      .def_property(
          "timezone_offset",
          [](const Object::Station &self) {
            return seconds_toTimedelta(self.getTimeZoneOffset());
          },
          [](Object::Station &self, const py::handle &value) {
            self.setTimeZoneOffset(timedelta_toSeconds(value));
          },
          "datetime.timedelta: offset of the station's wall clock from UTC, "
          "without summer time (default: 0, UTC). Outgoing time tags are "
          "expressed in this timezone (same instant), incoming time tags are "
          "decoded with it. Raises ValueError outside -24 h..+24 h or for "
          "fractions of a second.")
      .def_property(
          "daylight_saving_time", &Object::Station::isDaylightSavingTime,
          &Object::Station::setDaylightSavingTime,
          "bool: the station's wall clock currently includes summer time "
          "(+1 h); set and reset it at the transitions (default: False)")
      .def_property(
          "auto_time_substituted", &Object::Station::isAutoTimeSubstituted,
          &Object::Station::setAutoTimeSubstituted,
          "bool: time tags the module takes from processed_at because a point "
          "has no recorded_at are flagged substituted (default: False)")
      .def_property(
          "background_scan_ms", &Object::Station::getBackgroundScanInterval_ms,
          &Object::Station::setBackgroundScanInterval_ms,
          "int: interval in milliseconds of the background scan of this "
          "server-sided station, 0 = off (default). Every state and measured "
          "value point without a report_ms of its own and with "
          "interrogation_enabled is sent with cause BACKGROUND_SCAN, without "
          "time tag, with low priority (IEC 60870-5-101 7.4.13). Raises "
          "ValueError for client-sided stations.")
      .def_property(
          "time_day_of_week", &Object::Station::isTimeDayOfWeek,
          &Object::Station::setTimeDayOfWeek,
          "bool: fill the day-of-week field of outgoing time tags, else it "
          "is 0 (not used) (default: False, IEC 60870-5-104 9.6)")
      .def_property(
          "time_summer_bit", &Object::Station::isTimeSummerBit,
          &Object::Station::setTimeSummerBit,
          "bool: send the SU bit of outgoing time tags; when False the SU bit "
          "is 0, summer time is only part of the wall clock, and incoming "
          "wall clocks without SU bit are assumed to include summer time "
          "while daylight_saving_time is set (default: False, IEC 60870-5-104 "
          "9.6)")
      .def_property(
          "clock_sync_timeout",
          [](const Object::Station &self) -> py::object {
            const auto timeout = self.getClockSyncTimeout();
            if (!timeout.has_value()) {
              return py::none();
            }
            return py::module_::import("datetime")
                .attr("timedelta")("microseconds"_a = timeout->count());
          },
          [](Object::Station &self, const py::handle &value) {
            self.setClockSyncTimeout(optionalTimedelta_toMicroseconds(value));
          },
          "datetime.timedelta | None: clock synchronization supervision of a "
          "server station (IEC 60870-5-104 7.6, default: None = not "
          "supervised). While no clock synchronization was accepted since the "
          "server started, or the last one is older than this interval, every "
          "outgoing time tag of the station is flagged invalid. Raises "
          "ValueError if not positive or set on a client station.")
      .def_property_readonly(
          "clock_synchronized", &Object::Station::isClockSynchronized,
          "bool: a clock synchronization was accepted (on_clock_sync returned "
          "SUCCESS) since the server started and, if clock_sync_timeout is "
          "set, not longer ago than clock_sync_timeout (read-only)")
      .def_property_readonly(
          "is_local", &Object::Station::isLocal,
          "bool: test if the station is local (has sever) or "
          "remote (has connection) one (read-only)")
      .def_property_readonly(
          "has_points", &Object::Station::hasPoints,
          "bool: test if the station has at least one point (read-only)")
      .def_property_readonly(
          "points",
          [](const Object::Station &self) {
            return Module::vector_to_tuple(self.getPoints());
          },
          "tuple[c104.Point, ...]: all Point objects (read-only)")
      .def(
          "get_point", &Object::Station::getPoint,
          R"def(get_point(self: c104.Station, io_address: int) -> c104.Point | None

get a point object via information object address

Parameters
----------
io_address: int
    point information object address (value between 0 and 16777215)

Returns
-------
c104.Point, optional
    point object, if found, else None

Example
-------
>>> point_11 = my_station.get_point(io_address=11)
)def",
          "io_address"_a)
      .def(
          "add_point",
          [](Object::Station &self, const std::uint_fast32_t io_address,
             const py::object &info, const std::uint_fast16_t report_ms,
             const std::optional<std::uint_fast32_t> related_io_address,
             const bool related_io_autoreturn,
             const CommandTransmissionMode command_mode, const py::object &type,
             const std::optional<bool> timestamped)
              -> std::shared_ptr<Object::DataPoint> {
            py::object pointInfo = info;
            py::object pointType = type;
            // v2 positional call add_point(ioa, c104.Type.X, report_ms, ...):
            // the second argument is a type, the others keep their v2
            // positions
            if (py::isinstance<IEC60870_5_TypeID>(pointInfo)) {
              if (!pointType.is_none()) {
                throw py::type_error("add_point() got a type as info and "
                                     "type=, pass one of them");
              }
              pointType = pointInfo;
              pointInfo = py::none();
            }
            if (pointInfo.is_none() == pointType.is_none()) {
              throw py::type_error(
                  "add_point() requires exactly one of info and type");
            }
            if (!pointType.is_none()) {
              if (PyErr_WarnEx(PyExc_DeprecationWarning,
                               "Station.add_point(type=...) is deprecated, "
                               "use info=c104.Information.from_type(type) "
                               "and timestamped= instead",
                               1) < 0) {
                throw py::error_already_set();
              }
              const auto typeId = pointType.cast<IEC60870_5_TypeID>();
              return self.addPoint(
                  io_address, Transformer::fromType(typeId),
                  timestamped.has_value()
                      ? timestamped
                      : std::optional<bool>(Transformer::hasTimeTag(typeId)),
                  report_ms, related_io_address, related_io_autoreturn,
                  command_mode);
            }
            if (!py::isinstance<Object::Information>(pointInfo)) {
              throw py::type_error("info must be a c104.Information");
            }
            auto infoObject =
                pointInfo.cast<std::shared_ptr<Object::Information>>();
            return self.addPoint(io_address, std::move(infoObject), timestamped,
                                 report_ms, related_io_address,
                                 related_io_autoreturn, command_mode);
          },
          R"def(add_point(self: c104.Station, io_address: int, info: c104.Information | None = None, report_ms: int = 0, related_io_address: int | None = None, related_io_autoreturn: bool = False, command_mode: c104.CommandMode = c104.CommandMode.DIRECT, type: c104.Type | None = None, timestamped: bool | None = None) -> c104.Point | None

add a point to this station and return the point object

The class of ``info`` defines the point; the point stores a copy of it. Exactly one of ``info`` and ``type`` must be given. A ``c104.Type`` passed as second positional argument (v2 call style) is taken as ``type``.

Parameters
----------
io_address: int
    point information object address (value between 0 and 16777215)
info: c104.Information, optional
    initial information of the point, its class defines the point type
report_ms: int
    automatic reporting interval in milliseconds (monitoring points server-sided only), 0 = disabled
related_io_address: int, optional
    related monitoring point identified by information object address, that should be auto transmitted on incoming client command (for control points server-sided only)
related_io_autoreturn: bool
    transmit the related point automatically after an accepted client command (for control points server-sided only)
command_mode: c104.CommandMode
    command transmission mode (direct or select-and-execute)
type: c104.Type, optional
    **deprecated**, emits a DeprecationWarning: equals ``info=c104.Information.from_type(type)`` with ``timestamped`` True for types with time tag
timestamped: bool, optional
    transmit with time tag by default, see ``c104.Point.timestamped``. None: True if ``info.recorded_at`` is set or the class exists with time tag only, for ``type`` True if the type carries a time tag

Returns
-------
c104.Point, optional
    point object, if point was added, else None

Raises
------
TypeError
    neither or both of info and type are given
ValueError
    io_address, info or type is invalid, or the information class has no form as requested by timestamped
ValueError
    report_ms is set, but the point is client-sided or no state, measured value or counter, or report_ms is not a multiple of tick_rate_ms of the server
ValueError
    related_io_autoreturn is set, but related_io_address is not set
ValueError
    related_io_autoreturn is set, but the point is not a command, or related_io_address is set on a client-sided point
RuntimeError
    the station's server or client no longer exists

Example
-------
>>> point_1 = sv_station_1.add_point(io_address=10, info=c104.ShortInfo(0.0))
>>> point_2 = sv_station_1.add_point(io_address=11, info=c104.ShortInfo(0.0), report_ms=1000)
>>> point_3 = sv_station_1.add_point(io_address=12, info=c104.ShortCmd(0.0), related_io_address=point_2.io_address, related_io_autoreturn=True, command_mode=c104.CommandMode.SELECT_AND_EXECUTE)
>>> point_4 = sv_station_1.add_point(io_address=13, info=c104.SingleInfo(False), timestamped=True)
)def",
          "io_address"_a, "info"_a = py::none(), "report_ms"_a = 0,
          "related_io_address"_a = std::nullopt,
          "related_io_autoreturn"_a = false, "command_mode"_a = DIRECT_COMMAND,
          "type"_a = py::none(), "timestamped"_a = std::nullopt)
      .def(
          "add_magic_point", &Object::Station::addMagicPoint,
          R"def(add_magic_point(self: c104.Station, io_address: int) -> c104.Point | None

add a magic point to this station and return the point object

A magic point has a fixed information object address, but no fixed information class: ``point.info``
accepts every class that can define a point, and ``point.type`` follows it. Before the first assignment
``point.info`` and ``point.type`` are None. A magic point takes no part in interrogation, counter
interrogation, periodic transmission, background scan and batches; ``report_ms``, ``groups``,
``related_io_address``, ``command_mode`` SELECT_AND_EXECUTE and the transmission options are refused.
It is a tool for conformance and security tests, not for regular operation.

Parameters
----------
io_address: int
    point information object address (value between 0 and 16777215)

Returns
-------
c104.Point, optional
    point object, if point was added, otherwise None

Raises
------
ValueError
    io_address is invalid
RuntimeError
    the station's server or client no longer exists

Example
-------
>>> magic = sv_station_1.add_magic_point(io_address=99)
>>> magic.info = c104.SingleInfo(True)
>>> magic.type
<Type.M_SP_NA_1: 1>
>>> magic.info = c104.ShortInfo(1.5, recorded_at=c104.DateTime.now())
>>> magic.type
<Type.M_ME_TF_1: 36>
)def",
          "io_address"_a)
      .def(
          "get_group",
          [](const Object::Station &self, const int group, const bool counter) {
            return Module::vector_to_tuple(self.getGroup(group, counter));
          },
          R"def(get_group(self: c104.Station, group: int, counter: bool = False) -> tuple[c104.Point, ...]

points of an interrogation group or a counter interrogation group

Parameters
----------
group: int
    interrogation group 1..16, or counter interrogation group 1..4 if counter is True
counter: bool
    select a counter interrogation group

Returns
-------
tuple[c104.Point, ...]
    members ascending by information object address

Raises
------
ValueError
    group is out of range

Example
-------
>>> members = sv_station_1.get_group(group=3)
)def",
          "group"_a, "counter"_a = false)
      .def("remove_point", &Object::Station::removePoint,
           R"def(remove_point(self: c104.Station, io_address: int) -> bool

remove an existing point from this station

Parameters
----------
io_address: int
    point information object address (value between 0 and 16777215)

Returns
-------
bool
    True if the point was successfully removed, otherwise False.

Example
-------
>>> sv_station_1.remove_point(io_address=17)
)def",
           "io_address"_a)
      .def(
          "transmit_file_directory",
          [](Object::Station &self,
             const std::vector<std::shared_ptr<Object::FileInfo>> &entries) {
            if (!self.isLocal()) {
              throw std::invalid_argument(
                  "Only server-sided stations send a file directory");
            }
            auto server = self.getServer();
            if (!server) {
              throw std::invalid_argument("Server reference deleted");
            }
            server->transmitFileDirectory(self.getCommonAddress(), entries);
          },
          R"def(transmit_file_directory(self: c104.Station, entries: list[c104.FileInfo]) -> None

send the file directory of this server-sided station spontaneously (F_DR_TA_1, cause SPONTANEOUS) to all clients, for example after a file was created or deleted (IEC 60870-5-101 7.4.11.1.2)

Runs of consecutive information object addresses share an ASDU (sequence flag, 101 7.3.6.7); the module sets LFD on the last entry and FA on files in transfer.

Parameters
----------
entries: list[c104.FileInfo]
    files and subdirectories

Returns
-------
None

Raises
------
ValueError
    the station is client-sided or its server no longer exists

Example
-------
>>> sv_station.transmit_file_directory(entries=[c104.FileInfo(io_address=100, name_of_file=1, length=1234)])
)def",
          "entries"_a)
      .def("signal_initialized", &Object::Station::sendEndOfInitialization,
           R"def(signal_initialized(self: c104.Station, cause: c104.Coi) -> None

signal end of initialization for this station to connected clients

Parameters
----------
cause: c104.Coi
    what caused the (re-)initialization procedure

Returns
-------
None

Raises
------
RuntimeError
    the station is client-sided

Example
-------
>>> my_station.signal_initialized(cause=c104.Coi.REMOTE_RESET)
)def",
           "cause"_a)
      .def("__repr__", &Object::Station::toString);
}
