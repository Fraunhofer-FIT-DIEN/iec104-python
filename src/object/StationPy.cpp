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

using namespace pybind11::literals;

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
      .def_property_readonly(
          "is_local", &Object::Station::isLocal,
          "bool: test if the station is local (has sever) or "
          "remote (has connection) one (read-only)")
      .def_property_readonly(
          "has_points", &Object::Station::hasPoints,
          "bool: test if the station has at least one point (read-only)")
      .def_property_readonly(
          "points", &Object::Station::getPoints,
          "list[c104.Point]: list of all Point objects (read-only)")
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
          "add_point", &Object::Station::addPoint,
          R"def(add_point(self: c104.Station, io_address: int, type: c104.Type, report_ms: int = 0, related_io_address: int = None, related_io_autoreturn: bool = False, command_mode: c104.CommandMode = c104.CommandMode.DIRECT) -> c104.Point | None

add a point to this station and return the point object

Parameters
----------
io_address: int
    point information object address (value between 0 and 16777215)
type: c104.Type
    point information type
report_ms: int
    automatic reporting interval in milliseconds (monitoring points server-sided only), 0 = disabled
related_io_address: int, optional
    related monitoring point identified by information object address, that should be auto transmitted on incoming client command (for control points server-sided only)
related_io_autoreturn: bool
    automatic reporting interval in milliseconds (for control points server-sided only)
command_mode: c104.CommandMode
    command transmission mode (direct or select-and-execute)

Returns
-------
c104.Station, optional
    station object, if station was added, else None

Raises
------
ValueError
    io_address or type is invalid
ValueError
    report_ms, related_io_address or related_auto_return is set, but type is not a monitoring type
ValueError
    related_auto_return is set, but related_io_address is not set
ValueError
    related_auto_return is set, but type is not a control type
RuntimeError
    the station's server or client no longer exists

Example
-------
>>> point_1 = sv_station_1.add_point(common_address=15, type=c104.Type.M_ME_NC_1)
>>> point_2 = sv_station_1.add_point(io_address=11, type=c104.Type.M_ME_NC_1, report_ms=1000)
>>> point_3 = sv_station_1.add_point(io_address=12, type=c104.Type.C_SE_NC_1, report_ms=0, related_io_address=point_2.io_address, related_io_autoreturn=True, command_mode=c104.CommandMode.SELECT_AND_EXECUTE)
)def",
          "io_address"_a, "type"_a, "report_ms"_a = 0,
          "related_io_address"_a = std::nullopt,
          "related_io_autoreturn"_a = false, "command_mode"_a = DIRECT_COMMAND)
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

Example
-------
>>> my_station.signal_initialized(cause=c104.Coi.REMOTE_RESET)
)def",
           "cause"_a)
      .def("__repr__", &Object::Station::toString);
}
