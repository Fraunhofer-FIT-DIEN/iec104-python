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
 * @file numbersPy.cpp
 * @brief python bindings of the fixed-size number classes and Byte32
 *
 * @package iec104-python
 * @namespace
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "bindings.h"

using namespace pybind11::literals;

// Bind Number with Template
template <typename T, bool WITH_FLOAT = false>
void bind_Number(py::module &m, const std::string &name) {
  // a Python number as other operand: exact, a float32 is widened
  using Other = std::conditional_t<WITH_FLOAT, double, long long>;
  auto py_number =
      py::class_<T, std::shared_ptr<T>>(m, name.c_str())
          .def(py::init<int>(), R"def(__init__(self, value: int) -> None

create a fixed-length integer instance

Parameters
----------
value: int
    the value

Raises
------
OverflowError
    cannot convert value to fixed-length integer)def")
          // Overloading operators with different types
          .def(py::self + int())
          .def(py::self - int())
          .def(py::self * int())
          .def(py::self / int())
          .def(py::self += int())
          .def(py::self -= int())
          .def(py::self *= int())
          .def(py::self /= int())
          .def("__int__", [](T &a) { return static_cast<int>(a.get()); })
          .def("__float__", [](T &a) { return static_cast<float>(a.get()); })
          .def("__str__", [name](T &a) { return std::to_string(a.get()); })
          .def("__repr__",
               [name](const T &a) {
                 return "<c104." + name + " value=" + std::to_string(a.get()) +
                        ">";
               })
          // comparison by value: with the own class and with a Python number;
          // is_operator: any other operand yields NotImplemented, so Python
          // answers == with False instead of raising TypeError
          .def(
              "__eq__",
              [](const T &a, const T &b) { return a.get() == b.get(); },
              py::is_operator())
          .def(
              "__eq__", [](const T &a, const Other b) { return a.get() == b; },
              py::is_operator())
          .def(
              "__ne__",
              [](const T &a, const T &b) { return a.get() != b.get(); },
              py::is_operator())
          .def(
              "__ne__", [](const T &a, const Other b) { return a.get() != b; },
              py::is_operator())
          .def(
              "__lt__",
              [](const T &a, const T &b) { return a.get() < b.get(); },
              py::is_operator())
          .def(
              "__lt__", [](const T &a, const Other b) { return a.get() < b; },
              py::is_operator())
          .def(
              "__le__",
              [](const T &a, const T &b) { return a.get() <= b.get(); },
              py::is_operator())
          .def(
              "__le__", [](const T &a, const Other b) { return a.get() <= b; },
              py::is_operator())
          .def(
              "__gt__",
              [](const T &a, const T &b) { return a.get() > b.get(); },
              py::is_operator())
          .def(
              "__gt__", [](const T &a, const Other b) { return a.get() > b; },
              py::is_operator())
          .def(
              "__ge__",
              [](const T &a, const T &b) { return a.get() >= b.get(); },
              py::is_operator())
          .def(
              "__ge__", [](const T &a, const Other b) { return a.get() >= b; },
              py::is_operator())
          // the hash of the equal Python number: equal objects hash equal
          .def("__hash__",
               [](const T &a) {
                 if constexpr (WITH_FLOAT) {
                   return py::hash(py::float_(static_cast<double>(a.get())));
                 } else {
                   return py::hash(py::int_(static_cast<long long>(a.get())));
                 }
               })
          .def_property_readonly(
              "value", [](const T &a) { return a.get(); },
              "the numeric value (read-only)");

  if constexpr (WITH_FLOAT) {
    py_number
        .def(py::init<float>(),
             R"def(__init__(self, value: int | float) -> None

create a fixed-length float instance

Parameters
----------
value: int | float
    the value

Raises
------
ValueError
    cannot convert value to fixed-length float)def")
        .def_property_readonly("min", &T::getMin,
                               "float: minimum value (read-only)")
        .def_property_readonly("max", &T::getMax,
                               "float: maximum value (read-only)")
        .def(py::self + float())
        .def(py::self - float())
        .def(py::self * float())
        .def(py::self / float())
        .def(py::self += float())
        .def(py::self -= float())
        .def(py::self *= float())
        .def(py::self /= float())
        .def(py::self + py::self)
        .def(py::self - py::self)
        .def(py::self * py::self)
        .def(py::self / py::self)
        .def(py::self += py::self)
        .def(py::self -= py::self)
        .def(py::self *= py::self)
        .def(py::self /= py::self);
  } else {
    py_number
        .def_property_readonly("min", &T::getMin,
                               "int: minimum value (read-only)")
        .def_property_readonly("max", &T::getMax,
                               "int: maximum value (read-only)");
  }
}

void init_numbers(py::module_ &m) {
  bind_Number<LimitedUInt5>(m, "UInt5");
  bind_Number<LimitedUInt7>(m, "UInt7");
  bind_Number<LimitedUInt16>(m, "UInt16");
  bind_Number<LimitedInt7>(m, "Int7");
  bind_Number<LimitedInt16>(m, "Int16");
  bind_Number<NormalizedFloat, true>(m, "NormalizedFloat");

  py::class_<Byte32>(m, "Byte32",
                     "This object is compatible to native bytes and ensures "
                     "that the length of the bytes is exactly 32 bit.")
      .def(py::init([](const long long &number) {
             if (number < 0) {
               throw std::overflow_error(
                   "can't convert negative int to bytes. The "
                   "accepted range is from 0 to 4294967295.");
             }
             if (number > 4294967295) {
               throw std::overflow_error(
                   "can't convert int to bytes. The accepted "
                   "range is from 0 to 4294967295.");
             }

             return Byte32(static_cast<uint32_t>(number));
           }),
           R"def(__init__(self, value: typing.Union[bytes, int]) -> None

create a fixed-length bytes representation

Parameters
----------
value: typing.Union[bytes, int]
    native byte data

Raises
------
OverflowError
    cannot convert value into 4 bytes representation

Example
-------
>>> fixed_byte32 = c104.Byte32(0b10101010111)
)def")
      .def(py::init([](const py::bytes &byte_obj) {
        py::buffer_info info(py::buffer(byte_obj).request());

        if (info.size != sizeof(uint32_t)) {
          throw std::overflow_error(
              "Invalid size of bytes object. Expected 4 bytes, got " +
              std::to_string(info.size) + ".");
        }
        // Interpret input as little-endian (least significant byte first)
        // to match the IEC 60870-5-4 wire format used by lib60870.
        auto *p = static_cast<const uint8_t *>(info.ptr);
        uint32_t value = static_cast<uint32_t>(p[0]) |
                         (static_cast<uint32_t>(p[1]) << 8) |
                         (static_cast<uint32_t>(p[2]) << 16) |
                         (static_cast<uint32_t>(p[3]) << 24);

        return Byte32(value);
      }))
      .def(
          "__bytes__",
          [](const Byte32 &b) {
            uint32_t value = b.get();
            // Emit little-endian (least significant byte first) to match the
            // IEC 60870-5-4 wire format used by lib60870's
            // BitString32_encode / Bitstring32Command_encode.
            uint8_t out[4] = {static_cast<uint8_t>(value & 0xFF),
                              static_cast<uint8_t>((value >> 8) & 0xFF),
                              static_cast<uint8_t>((value >> 16) & 0xFF),
                              static_cast<uint8_t>((value >> 24) & 0xFF)};
            return py::bytes(reinterpret_cast<const char *>(out), sizeof(out));
          },
          R"def(__bytes__(self: c104.Byte32) -> bytes

convert to native bytes (little-endian, least significant byte first) matching the IEC 60870-5-4 wire format
)def")
      .def("__str__", &Byte32_toString)
      .def("__repr__",
           [](const Byte32 &b) {
             return "<c104.Byte32 value=" + Byte32_toString(b) + ">";
           })
      // comparison by value, with the own class and with a Python int
      .def(
          "__eq__",
          [](const Byte32 &a, const Byte32 &b) { return a.get() == b.get(); },
          py::is_operator())
      .def(
          "__eq__",
          [](const Byte32 &a, const long long b) { return a.get() == b; },
          py::is_operator())
      .def(
          "__ne__",
          [](const Byte32 &a, const Byte32 &b) { return a.get() != b.get(); },
          py::is_operator())
      .def(
          "__ne__",
          [](const Byte32 &a, const long long b) { return a.get() != b; },
          py::is_operator())
      .def("__int__",
           [](const Byte32 &b) { return static_cast<long long>(b.get()); })
      .def("__hash__",
           [](const Byte32 &b) {
             return py::hash(py::int_(static_cast<long long>(b.get())));
           })
      .def_property_readonly("value", &Byte32::get,
                             "int: the numeric value (read-only)");
}
