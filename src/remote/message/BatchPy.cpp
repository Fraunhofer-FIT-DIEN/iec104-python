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
 * @file BatchPy.cpp
 * @brief python bindings of Batch
 *
 * @package iec104-python
 * @namespace
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "bindings.h"
#include "module/Tuple.h"

using namespace pybind11::literals;

void init_batch(py::module_ &m) {
  py::class_<Remote::Message::Batch, std::shared_ptr<Remote::Message::Batch>>(
      m, "Batch",
      "This class represents a batch of outgoing monitoring messages of the "
      "same station "
      "and type")
      .def(
          py::init(&Remote::Message::Batch::create),
          R"def(__init__(self, cause: c104.Cot, points: list[c104.Point] | None = None, strict: bool = True, test: bool = False) -> None

create a batch of monitoring messages of the same station and the same type

Parameters
----------
cause: c104.Cot
    what caused the transmission of the monitoring data
points: list[c104.Point], optional
    initial list of points
strict: bool
    reject points whose type does not allow the cause (IEC 60870-5-104 clause 9), False only for test tools
test: bool
    set the test bit (T): the data was generated during a test and must not affect the process (IEC 60870-5-101 7.2.3)

Raises
------
ValueError
    if one point in the list is not compatible with the others or with the cause

Example
-------
>>> batch = c104.Batch(cause=c104.Cot.SPONTANEOUS, points=[point1, point2, point3])
)def",
          "cause"_a, "points"_a = py::none(), "strict"_a = true,
          "test"_a = false)
      .def_property_readonly(
          "type", &Remote::Message::Batch::getType,
          "c104.Type: IEC60870 message type identifier (read-only)",
          py::return_value_policy::copy)
      .def_property_readonly("common_address",
                             &Remote::Message::Batch::getCommonAddress,
                             "int: common address (1-65534) (read-only)",
                             py::return_value_policy::copy)
      .def_property(
          "originator_address", &Remote::Message::Batch::getOriginatorAddress,
          &Remote::Message::Batch::setOriginatorAddress,
          "int: originator address (0-255)", py::return_value_policy::copy)
      .def_property_readonly("cot",
                             &Remote::Message::Batch::getCauseOfTransmission,
                             "c104.Cot: cause of transmission (read-only)",
                             py::return_value_policy::copy)
      .def_property_readonly("is_test", &Remote::Message::Batch::isTest,
                             "bool: test if the test flag is set (read-only)")
      .def_property_readonly(
          "is_sequence", &Remote::Message::Batch::isSequence,
          "bool: the batch is sent with the sequence flag (SQ = 1): two or "
          "more objects with consecutive information object addresses of a "
          "type that defines the sequence form (IEC 60870-5-101 7.3.1: types "
          "1, 3, 5, 7, 9, 11, 13, 15, 20, 21), never for time-tagged types "
          "(read-only)")
      .def_property_readonly(
          "is_negative", &Remote::Message::Batch::isNegative,
          "bool: test if the negative flag is set (read-only)")
      .def_property_readonly(
          "number_of_objects", &Remote::Message::Batch::getNumberOfObjects,
          "int: represents the number of information objects (read-only)",
          py::return_value_policy::copy)
      .def_property_readonly(
          "has_points", &Remote::Message::Batch::hasPoints,
          "bool: test if the batch contains points (read-only)")
      .def_property_readonly(
          "points",
          [](const Remote::Message::Batch &self) {
            return Module::vector_to_tuple(self.getPoints());
          },
          "tuple[c104.Point, ...]: contained points (read-only)")
      .def("add_point", &Remote::Message::Batch::addPoint,
           R"def(add_point(self: c104.Batch, point: c104.Point) -> None

add a point to this Batch

Parameters
----------
point: c104.Point
    to be added point

Returns
-------
None

Raises
------
ValueError
    if point is not compatible with the batch or if it is already in the batch

Example
-------
>>> my_batch.add_point(my_point)
)def",
           "point"_a)
      .def("__repr__", &Remote::Message::Batch::toString);
  ;
}
