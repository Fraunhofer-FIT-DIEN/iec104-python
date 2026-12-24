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
 * @file InformationPy.cpp
 * @brief python bindings of the Information classes
 *
 * @package iec104-python
 * @namespace
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "bindings.h"
#include "transformer/Type.h"

using namespace pybind11::literals;

namespace {
/**
 * @brief accept a c104 number object or a plain python number
 * @details a plain number is passed to the python constructor of T, so range
 * errors are reported exactly like c104.Int16(40000) (V3 plan C3)
 */
/**
 * @brief qualifier of command from c104.Qoc or int, checked as integer
 * @details a c104.Qoc may hold any integer, it never becomes a C++ enum
 * value outside its range
 */
std::uint8_t toQualifier(const py::handle &value) {
  long long raw = 0;
  if (py::isinstance<CS101_QualifierOfCommand>(value)) {
    raw = value.attr("value").cast<long long>();
  } else if (py::isinstance<py::int_>(value) &&
             !py::isinstance<py::bool_>(value)) {
    raw = value.cast<long long>();
  } else {
    throw py::type_error("qualifier must be c104.Qoc or int");
  }
  if (raw < 0 || raw > 31) {
    throw std::invalid_argument("Qualifier of command " + std::to_string(raw) +
                                " is out of range 0..31");
  }
  return static_cast<std::uint8_t>(raw);
}

/// @brief c104.Qoc for named values, int for the reserved values 4..31
py::object fromQualifier(const std::uint8_t value) {
  if (value <=
      static_cast<std::uint8_t>(CS101_QualifierOfCommand::PERSISTENT)) {
    return py::cast(static_cast<CS101_QualifierOfCommand>(value));
  }
  return py::int_(value);
}

template <typename T> T toNumber(const py::handle &value) {
  if (py::isinstance<T>(value)) {
    return value.cast<T>();
  }
  return py::type::of<T>()(value).template cast<T>();
}
} // namespace

void init_information(py::module_ &m) {
  py::enum_<Object::InfoCategory>(
      m, "InfoCategory",
      "This enum contains the categories of the information classes.")
      .value("MONITORING_STATUS", Object::InfoCategory::MONITORING_STATUS,
             "monitoring direction: states and measured values")
      .value("MONITORING_COUNTER", Object::InfoCategory::MONITORING_COUNTER,
             "monitoring direction: integrated totals (counters)")
      .value("MONITORING_EVENT", Object::InfoCategory::MONITORING_EVENT,
             "monitoring direction: events of protection equipment")
      .value("COMMAND", Object::InfoCategory::COMMAND,
             "control direction: commands")
      .value("PARAMETER", Object::InfoCategory::PARAMETER,
             "control direction: parameters")
      .value("GENERIC", Object::InfoCategory::GENERIC,
             "no process information (clock synchronization command)");

  py::class_<Object::Information, std::shared_ptr<Object::Information>>(
      m, "Information",
      "This class represents all specialized kinds of information a specific "
      "point may have")
      .def_property_readonly(
          "value", &Object::Information::getValue,
          R"def(typing.Union[None, bool, c104.Double, c104.Step, c104.Int7, c104.Int16, int, c104.Byte32, c104.NormalizedFloat, float, c104.EventState, c104.StartEvents, c104.OutputCircuits, c104.PackedSingle]: the mapped primary information value property (read-only)

The setter is available via point.value=xyz)def")
      .def_property_readonly(
          "quality", &Object::Information::getQuality,
          R"def(typing.Union[None, c104.Quality, c104.BinaryCounterQuality]: the quality (read-only)

The setter is available via point.quality=xyz)def")
      .def_property_readonly(
          "processed_at", &Object::Information::getProcessedAtDateTime,
          "c104.DateTime: timestamp of last local information processing "
          "(read-only)",
          py::return_value_policy::copy)
      .def_property_readonly(
          "recorded_at", &Object::Information::getRecordedAtDateTime,
          "c104.DateTime | None : timestamp transported with the value itself "
          "including its time quality flags, or None (read-only)",
          py::return_value_policy::copy)
      .def_property_readonly("is_readonly", &Object::Information::isReadonly,
                             "bool: test if the information is read-only")
      .def_property_readonly("category", &Object::Information::getCategory,
                             "c104.InfoCategory: category of the information "
                             "class (read-only)")
      .def_static("from_type", &Transformer::fromType,
                  R"def(from_type(type: c104.Type) -> c104.Information

create the default information of a point type

Information of a type with time tag has ``recorded_at`` set to now.

Parameters
----------
type: c104.Type
    point type identification

Returns
-------
c104.Information
    a new information object of the matching class

Raises
------
ValueError
    the type does not describe a point

Example
-------
>>> info = c104.Information.from_type(c104.Type.M_ME_TF_1)
)def",
                  "type"_a)
      .def(
          "as_type",
          [](const Object::Information &self, const bool timestamp) {
            return Transformer::asType(self, timestamp);
          },
          R"def(as_type(self: c104.Information, timestamp: bool) -> c104.Type

type identification of this information class with or without time tag

Parameters
----------
timestamp: bool
    the form with (True) or without (False) time tag

Returns
-------
c104.Type
    the type identification

Raises
------
ValueError
    the class has no such form, e.g. protection events without time tag

Example
-------
>>> c104.SingleInfo(on=True).as_type(timestamp=True)
<Type.M_SP_TB_1: 30>
)def",
          "timestamp"_a)
      .def("__repr__", &Object::Information::toString);

  py::class_<Object::SingleInfo, Object::Information,
             std::shared_ptr<Object::SingleInfo>>(
      m, "SingleInfo",
      "This class represents all specific single point information")
      .def(
          py::init(&Object::SingleInfo::create),
          R"def(__init__(self: c104.SingleInfo, on: bool, quality: c104.Quality = c104.Quality(), recorded_at: c104.DateTime | datetime.datetime | None = None) -> None

create single information

Parameters
----------
on: bool
    Single status value
quality: c104.Quality
    Quality information
recorded_at: c104.DateTime | datetime.datetime, optional
    Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

Example
-------
>>> single_info = c104.SingleInfo(on=True, quality=c104.Quality.Invalid, recorded_at=datetime.datetime.now(datetime.timezone.utc))
)def",
          "on"_a, "quality"_a = Quality::None, "recorded_at"_a = py::none())
      .def_property_readonly("on", &Object::SingleInfo::isOn,
                             "bool: the value (read-only)")
      .def_property_readonly("value", &Object::SingleInfo::getValue,
                             R"def(bool: references property ``on`` (read-only)

The setter is available via point.value=xyz)def")
      .def_property_readonly("quality", &Object::SingleInfo::getQuality,
                             R"def(c104.Quality: the quality (read-only)

The setter is available via point.quality=xyz)def")
      .def("__repr__", &Object::SingleInfo::toString);

  py::class_<Object::SingleCmd, Object::Information,
             std::shared_ptr<Object::SingleCmd>>(
      m, "SingleCmd",
      "This class represents all specific single command information")
      .def(
          py::init([](const bool on, const py::object &qualifier,
                      const std::optional<Object::DateTime> recorded_at) {
            return std::make_shared<Object::SingleCmd>(
                on, false, toQualifier(qualifier), recorded_at, false);
          }),
          R"def(__init__(self: c104.SingleCmd, on: bool, qualifier: c104.Qoc | int = c104.Qoc.NONE, recorded_at: c104.DateTime | datetime.datetime | None = None) -> None

create a single command

Parameters
----------
on: bool
    Single command value
qualifier: c104.Qoc | int
    Qualifier of command, 0..31 (4..31 are reserved)
recorded_at: c104.DateTime | datetime.datetime, optional
    Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

Example
-------
>>> single_cmd = c104.SingleCmd(on=True, qualifier=c104.Qoc.SHORT_PULSE, recorded_at=datetime.datetime.now(datetime.timezone.utc))
)def",
          "on"_a, "qualifier"_a = CS101_QualifierOfCommand::NONE,
          "recorded_at"_a = py::none())
      .def_property_readonly("on", &Object::SingleCmd::isOn,
                             "bool: the value (read-only)")
      .def_property_readonly("value", &Object::SingleCmd::getValue,
                             R"def(bool: references property ``on`` (read-only)

The setter is available via point.value=xyz)def")
      .def_property_readonly(
          "quality", &Object::SingleCmd::getQuality,
          "None: This information does not contain quality information.")
      .def_property_readonly(
          "qualifier",
          [](const Object::SingleCmd &self) {
            return fromQualifier(self.getQualifier());
          },
          "c104.Qoc | int: the command qualifier information, int for the "
          "reserved values 4..31 (read-only)")
      .def("__repr__", &Object::SingleCmd::toString);

  py::class_<Object::DoubleInfo, Object::Information,
             std::shared_ptr<Object::DoubleInfo>>(
      m, "DoubleInfo",
      "This class represents all specific double point information")
      .def(
          py::init(&Object::DoubleInfo::create),
          R"def(__init__(self: c104.DoubleInfo, state: c104.Double, quality: c104.Quality = c104.Quality(), recorded_at: c104.DateTime | datetime.datetime | None = None) -> None

create double information

Parameters
----------
state: c104.Double
    Double point status value
quality: c104.Quality
    Quality information
recorded_at: c104.DateTime | datetime.datetime, optional
    Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

Example
-------
>>> double_info = c104.DoubleInfo(state=c104.Double.ON, quality=c104.Quality.Invalid, recorded_at=datetime.datetime.now(datetime.timezone.utc))
)def",
          "state"_a, "quality"_a = Quality::None, "recorded_at"_a = py::none())
      .def_property_readonly("state", &Object::DoubleInfo::getState,
                             "c104.Double: the value (read-only)")
      .def_property_readonly(
          "value", &Object::DoubleInfo::getValue,
          R"def(c104.Double: references property ``state`` (read-only)

The setter is available via point.value=xyz)def")
      .def_property_readonly("quality", &Object::DoubleInfo::getQuality,
                             R"def(c104.Quality: the quality (read-only)

The setter is available via point.quality=xyz)def")
      .def("__repr__", &Object::DoubleInfo::toString);

  py::class_<Object::DoubleCmd, Object::Information,
             std::shared_ptr<Object::DoubleCmd>>(
      m, "DoubleCmd",
      "This class represents all specific double command information")
      .def(
          py::init([](const DoublePointValue state, const py::object &qualifier,
                      const std::optional<Object::DateTime> recorded_at) {
            return std::make_shared<Object::DoubleCmd>(
                state, false, toQualifier(qualifier), recorded_at, false);
          }),
          R"def(__init__(self: c104.DoubleCmd, state: c104.Double, qualifier: c104.Qoc | int = c104.Qoc.NONE, recorded_at: c104.DateTime | datetime.datetime | None = None) -> None

create a double command

Parameters
----------
state: c104.Double
    Double command value, OFF or ON (INTERMEDIATE and INDETERMINATE raise ValueError, IEC 60870-5-101 7.2.6.16)
qualifier: c104.Qoc | int
    Qualifier of command, 0..31 (4..31 are reserved)
recorded_at: c104.DateTime | datetime.datetime, optional
    Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

Example
-------
>>> double_cmd = c104.DoubleCmd(state=c104.Double.ON, qualifier=c104.Qoc.SHORT_PULSE, recorded_at=datetime.datetime.now(datetime.timezone.utc))
)def",
          "state"_a, "qualifier"_a = CS101_QualifierOfCommand::NONE,
          "recorded_at"_a = py::none())
      .def_property_readonly("state", &Object::DoubleCmd::getState,
                             "c104.Double: the value (read-only)")
      .def_property_readonly(
          "qualifier",
          [](const Object::DoubleCmd &self) {
            return fromQualifier(self.getQualifier());
          },
          "c104.Qoc | int: the command qualifier information, int for the "
          "reserved values 4..31 (read-only)")
      .def_property_readonly(
          "value", &Object::DoubleCmd::getValue,
          R"def(c104.Double: references property ``state`` (read-only)

The setter is available via point.value=xyz)def")
      .def_property_readonly(
          "quality", &Object::DoubleCmd::getQuality,
          "None: This information does not contain quality information.")
      .def("__repr__", &Object::DoubleCmd::toString);

  py::class_<Object::StepInfo, Object::Information,
             std::shared_ptr<Object::StepInfo>>(
      m, "StepInfo",
      "This class represents all specific step point information")
      .def(
          py::init([](const py::object &position, const bool transient,
                      const Quality quality,
                      const std::optional<Object::DateTime> recorded_at) {
            return Object::StepInfo::create(toNumber<LimitedInt7>(position),
                                            transient, quality, recorded_at);
          }),
          R"def(__init__(self: c104.StepInfo, position: c104.Int7 | int, transient: bool = False, quality: c104.Quality = c104.Quality(), recorded_at: c104.DateTime | datetime.datetime | None = None) -> None

create step information

Parameters
----------
position: c104.Int7
    Current transformer step position value
transient: bool
    Indicator, if transformer is currently in step change procedure
quality: c104.Quality
    Quality information
recorded_at: c104.DateTime | datetime.datetime, optional
    Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

Example
-------
>>> step_info = c104.StepInfo(position=c104.Int7(2), transient=False, quality=c104.Quality.Invalid, recorded_at=datetime.datetime.now(datetime.timezone.utc))
)def",
          "position"_a, "transient"_a = false, "quality"_a = Quality::None,
          "recorded_at"_a = py::none())
      .def_property_readonly("position", &Object::StepInfo::getPosition,
                             "c104.Int7: the value (read-only)")
      .def_property_readonly("transient", &Object::StepInfo::isTransient,
                             "bool: if the position is transient (read-only)")
      .def_property_readonly(
          "value", &Object::StepInfo::getValue,
          R"def(c104.Int7: references property ``position`` (read-only)

The setter is available via point.value=xyz)def")
      .def_property_readonly("quality", &Object::StepInfo::getQuality,
                             R"def(c104.Quality: the quality (read-only)

The setter is available via point.quality=xyz)def")
      .def("__repr__", &Object::StepInfo::toString);

  py::class_<Object::StepCmd, Object::Information,
             std::shared_ptr<Object::StepCmd>>(
      m, "StepCmd",
      "This class represents all specific step command information")
      .def(
          py::init([](const StepCommandValue direction,
                      const py::object &qualifier,
                      const std::optional<Object::DateTime> recorded_at) {
            return std::make_shared<Object::StepCmd>(
                direction, false, toQualifier(qualifier), recorded_at, false);
          }),
          R"def(__init__(self: c104.StepCmd, direction: c104.Step, qualifier: c104.Qoc | int = c104.Qoc.NONE, recorded_at: c104.DateTime | datetime.datetime | None = None) -> None

create a step command

Parameters
----------
direction: c104.Step
    Step command direction value, LOWER or HIGHER (INVALID_0 and INVALID_3 raise ValueError, IEC 60870-5-101 7.2.6.17)
qualifier: c104.Qoc | int
    Qualifier of command, 0..31 (4..31 are reserved)
recorded_at: c104.DateTime | datetime.datetime, optional
    Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

Example
-------
>>> step_cmd = c104.StepCmd(direction=c104.Step.HIGHER, qualifier=c104.Qoc.SHORT_PULSE, recorded_at=datetime.datetime.now(datetime.timezone.utc))
)def",
          "direction"_a, "qualifier"_a = CS101_QualifierOfCommand::NONE,
          "recorded_at"_a = py::none())
      .def_property_readonly("direction", &Object::StepCmd::getStep,
                             "c104.Step: the value (read-only)")
      .def_property_readonly(
          "qualifier",
          [](const Object::StepCmd &self) {
            return fromQualifier(self.getQualifier());
          },
          "c104.Qoc | int: the command qualifier information, int for the "
          "reserved values 4..31 (read-only)")
      .def_property_readonly(
          "value", &Object::DoubleCmd::getValue,
          R"def(c104.Step: references property ``direction`` (read-only)

The setter is available via point.value=xyz)def")
      .def_property_readonly(
          "quality", &Object::DoubleCmd::getQuality,
          "None: This information does not contain quality information.")
      .def("__repr__", &Object::StepCmd::toString);

  py::class_<Object::BinaryInfo, Object::Information,
             std::shared_ptr<Object::BinaryInfo>>(
      m, "BinaryInfo",
      "This class represents all specific binary point information")
      .def(
          py::init([](const py::object &blob, const Quality quality,
                      const std::optional<Object::DateTime> recorded_at) {
            return Object::BinaryInfo::create(toNumber<Byte32>(blob), quality,
                                              recorded_at);
          }),
          R"def(__init__(self: c104.BinaryInfo, blob: c104.Byte32 | int | bytes, quality: c104.Quality = c104.Quality(), recorded_at: c104.DateTime | datetime.datetime | None = None) -> None

create binary information

Parameters
----------
blob: c104.Byte32
    Binary status value
quality: c104.Quality
    Quality information
recorded_at: c104.DateTime | datetime.datetime, optional
    Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

Example
-------
>>> binary_info = c104.BinaryInfo(blob=c104.Byte32(2345), quality=c104.Quality.Invalid, recorded_at=datetime.datetime.now(datetime.timezone.utc))
)def",
          "blob"_a, "quality"_a = Quality::None, "recorded_at"_a = py::none())
      .def_property_readonly("blob", &Object::BinaryInfo::getBlob,
                             "c104.Byte32: the value (read-only)")
      .def_property_readonly(
          "value", &Object::BinaryInfo::getValue,
          R"def(c104.Byte32: references property ``blob`` (read-only)

The setter is available via point.value=xyz)def")
      .def_property_readonly("quality", &Object::BinaryInfo::getQuality,
                             R"def(c104.Quality: the quality (read-only)

The setter is available via point.quality=xyz)def")
      .def("__repr__", &Object::BinaryInfo::toString);

  py::class_<Object::BinaryCmd, Object::Information,
             std::shared_ptr<Object::BinaryCmd>>(
      m, "BinaryCmd",
      "This class represents all specific binary command information")
      .def(
          py::init([](const py::object &blob,
                      const std::optional<Object::DateTime> recorded_at) {
            return Object::BinaryCmd::create(toNumber<Byte32>(blob),
                                             recorded_at);
          }),
          R"def(__init__(self: c104.BinaryCmd, blob: c104.Byte32 | int | bytes, recorded_at: c104.DateTime | datetime.datetime | None = None) -> None

create a binary command

Parameters
----------
blob: c104.Byte32
    Binary command value
recorded_at: c104.DateTime | datetime.datetime, optional
    Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

Example
-------
>>> binary_cmd = c104.BinaryCmd(blob=c104.Byte32(1234), recorded_at=datetime.datetime.now(datetime.timezone.utc))
)def",
          "blob"_a, "recorded_at"_a = py::none())
      .def_property_readonly("blob", &Object::BinaryCmd::getBlob,
                             "c104.Byte32: the value (read-only)")
      .def_property_readonly(
          "value", &Object::BinaryCmd::getValue,
          R"def(c104.Byte32: references property ``blob`` (read-only)

The setter is available via point.value=xyz)def")
      .def_property_readonly(
          "quality", &Object::BinaryCmd::getQuality,
          "None: This information does not contain quality information.")
      .def("__repr__", &Object::BinaryCmd::toString);

  py::class_<Object::NormalizedInfo, Object::Information,
             std::shared_ptr<Object::NormalizedInfo>>(
      m, "NormalizedInfo",
      "This class represents all specific normalized measurement point "
      "information")
      .def(
          py::init([](const py::object &actual, const Quality quality,
                      const std::optional<Object::DateTime> recorded_at) {
            return Object::NormalizedInfo::create(
                toNumber<NormalizedFloat>(actual), quality, recorded_at);
          }),
          R"def(__init__(self: c104.NormalizedInfo, actual: c104.NormalizedFloat | float, quality: c104.Quality = c104.Quality(), recorded_at: c104.DateTime | datetime.datetime | None = None) -> None

create normalized measurement information

Parameters
----------
actual: c104.NormalizedFloat
    Actual measurement value [-1.f, 1.f]
quality: c104.Quality
    Quality information
recorded_at: c104.DateTime | datetime.datetime, optional
    Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

Example
-------
>>> normalized_info = c104.NormalizedInfo(actual=c104.NormalizedFloat(0.2345), quality=c104.Quality.Invalid, recorded_at=datetime.datetime.now(datetime.timezone.utc))
)def",
          "actual"_a, "quality"_a = Quality::None, "recorded_at"_a = py::none())
      .def_property_readonly("actual", &Object::NormalizedInfo::getActual,
                             "c104.NormalizedFloat: the value (read-only)")
      .def_property_readonly(
          "value", &Object::NormalizedInfo::getValue,
          R"def(c104.NormalizedFloat: references property ``actual`` (read-only)

The setter is available via point.value=xyz)def")
      .def_property_readonly("quality", &Object::NormalizedInfo::getQuality,
                             R"def(c104.Quality: the quality (read-only)

The setter is available via point.quality=xyz)def")
      .def("__repr__", &Object::NormalizedInfo::toString);

  py::class_<Object::NormalizedValueInfo, Object::NormalizedInfo,
             std::shared_ptr<Object::NormalizedValueInfo>>(
      m, "NormalizedValueInfo",
      "This class represents normalized measured values without quality "
      "descriptor (M_ME_ND_1). The quality is never transmitted and the type "
      "exists without time tag only.")
      .def(
          py::init([](const py::object &actual) {
            return Object::NormalizedValueInfo::create(
                toNumber<NormalizedFloat>(actual));
          }),
          R"def(__init__(self: c104.NormalizedValueInfo, actual: c104.NormalizedFloat | float) -> None

create normalized measurement information without quality

Parameters
----------
actual: c104.NormalizedFloat | float
    Actual measurement value [-1.f, 1.f]

Example
-------
>>> info = c104.NormalizedValueInfo(actual=0.25)
)def",
          "actual"_a)
      .def("__repr__", &Object::NormalizedValueInfo::toString);

  py::class_<Object::NormalizedCmd, Object::Information,
             std::shared_ptr<Object::NormalizedCmd>>(
      m, "NormalizedCmd",
      "This class represents all specific normalized set point command "
      "information")
      .def(
          py::init([](const py::object &target, const py::object &qualifier,
                      const std::optional<Object::DateTime> recorded_at) {
            return Object::NormalizedCmd::create(
                toNumber<NormalizedFloat>(target),
                toNumber<LimitedUInt7>(qualifier), recorded_at);
          }),
          R"def(__init__(self: c104.NormalizedCmd, target: c104.NormalizedFloat | float, qualifier: c104.UInt7 | int = c104.UInt7(0), recorded_at: c104.DateTime | datetime.datetime | None = None) -> None

create a normalized set point command

Parameters
----------
target: c104.NormalizedFloat
    Target set-point value [-1.f, 1.f]
qualifier: c104.UInt7
    Qualifier of set-point command
recorded_at: c104.DateTime | datetime.datetime, optional
    Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

Example
-------
>>> normalized_cmd = c104.NormalizedCmd(target=c104.NormalizedFloat(0.2345), qualifier=c104.UInt7(123), recorded_at=datetime.datetime.now(datetime.timezone.utc))
)def",
          "target"_a, "qualifier"_a = LimitedUInt7(0),
          "recorded_at"_a = py::none())
      .def_property_readonly("target", &Object::NormalizedCmd::getTarget,
                             "c104.NormalizedFloat: the value (read-only)")
      .def_property_readonly(
          "qualifier", &Object::NormalizedCmd::getQualifier,
          "c104.UInt7: the command qualifier information (read-only)")
      .def_property_readonly(
          "value", &Object::NormalizedCmd::getValue,
          R"def(c104.NormalizedFloat: references property ``target`` (read-only)

The setter is available via point.value=xyz)def")
      .def_property_readonly(
          "quality", &Object::NormalizedCmd::getQuality,
          "None: This information does not contain quality information.")
      .def("__repr__", &Object::NormalizedCmd::toString);

  py::class_<Object::ScaledInfo, Object::Information,
             std::shared_ptr<Object::ScaledInfo>>(
      m, "ScaledInfo",
      "This class represents all specific scaled measurement point information")
      .def(
          py::init([](const py::object &actual, const Quality quality,
                      const std::optional<Object::DateTime> recorded_at) {
            return Object::ScaledInfo::create(toNumber<LimitedInt16>(actual),
                                              quality, recorded_at);
          }),
          R"def(__init__(self: c104.ScaledInfo, actual: c104.Int16 | int, quality: c104.Quality = c104.Quality(), recorded_at: c104.DateTime | datetime.datetime | None = None) -> None

create scaled measurement information

Parameters
----------
actual: c104.Int16
    Actual measurement value [-32768, 32767]
quality: c104.Quality
    Quality information
recorded_at: c104.DateTime | datetime.datetime, optional
    Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

Example
-------
>>> scaled_info = c104.ScaledInfo(actual=c104.Int16(-2345), quality=c104.Quality.Invalid, recorded_at=datetime.datetime.now(datetime.timezone.utc))
)def",
          "actual"_a, "quality"_a = Quality::None, "recorded_at"_a = py::none())
      .def_property_readonly("actual", &Object::ScaledInfo::getActual,
                             "c104.Int16: the value (read-only)")
      .def_property_readonly(
          "value", &Object::ScaledInfo::getValue,
          R"def(c104.Int16: references property ``actual`` (read-only)

The setter is available via point.value=xyz)def")
      .def_property_readonly("quality", &Object::ScaledInfo::getQuality,
                             R"def(c104.Quality: the quality (read-only)

The setter is available via point.quality=xyz)def")
      .def("__repr__", &Object::ScaledInfo::toString);

  py::class_<Object::ScaledCmd, Object::Information,
             std::shared_ptr<Object::ScaledCmd>>(
      m, "ScaledCmd",
      "This class represents all specific scaled set point command information")
      .def(
          py::init([](const py::object &target, const py::object &qualifier,
                      const std::optional<Object::DateTime> recorded_at) {
            return Object::ScaledCmd::create(toNumber<LimitedInt16>(target),
                                             toNumber<LimitedUInt7>(qualifier),
                                             recorded_at);
          }),
          R"def(__init__(self: c104.ScaledCmd, target: c104.Int16 | int, qualifier: c104.UInt7 | int = c104.UInt7(0), recorded_at: c104.DateTime | datetime.datetime | None = None) -> None

create a scaled set point command

Parameters
----------
target: c104.Int16
    Target set-point value [-32768, 32767]
qualifier: c104.UInt7
    Qualifier of set-point command
recorded_at: c104.DateTime | datetime.datetime, optional
    Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

Example
-------
>>> scaled_cmd = c104.ScaledCmd(target=c104.Int16(-2345), qualifier=c104.UInt7(123), recorded_at=datetime.datetime.now(datetime.timezone.utc))
)def",
          "target"_a, "qualifier"_a = LimitedUInt7(0),
          "recorded_at"_a = py::none())
      .def_property_readonly("target", &Object::ScaledCmd::getTarget,
                             "c104.Int16: the value (read-only)")
      .def_property_readonly(
          "qualifier", &Object::ScaledCmd::getQualifier,
          "c104.UInt7: the command qualifier information (read-only)")
      .def_property_readonly(
          "value", &Object::ScaledCmd::getValue,
          R"def(c104.Int16: references property ``target`` (read-only)

The setter is available via point.value=xyz)def")
      .def_property_readonly(
          "quality", &Object::ScaledCmd::getQuality,
          "None: This information does not contain quality information.")
      .def("__repr__", &Object::ScaledCmd::toString);

  py::class_<Object::ShortInfo, Object::Information,
             std::shared_ptr<Object::ShortInfo>>(
      m, "ShortInfo",
      "This class represents all specific short measurement point information")
      .def(
          py::init(&Object::ShortInfo::create),
          R"def(__init__(self: c104.ShortInfo, actual: float, quality: c104.Quality = c104.Quality(), recorded_at: c104.DateTime | datetime.datetime | None = None) -> None

create short measurement information

Parameters
----------
actual: float
    Actual measurement value in 32-bit precision
quality: c104.Quality
    Quality information
recorded_at: c104.DateTime | datetime.datetime, optional
    Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

Example
-------
>>> short_info = c104.ShortInfo(actual=23.45, quality=c104.Quality.Invalid, recorded_at=datetime.datetime.now(datetime.timezone.utc))
)def",
          "actual"_a, "quality"_a = Quality::None, "recorded_at"_a = py::none())
      .def_property_readonly("actual", &Object::ShortInfo::getActual,
                             R"def(float: the value (read-only)

This short float is stored as IEEE-754 single precision (32 bit), so values
that are not exactly representable lose precision (e.g. 23.45 becomes
23.450000762939453). Compare with a tolerance (e.g. assertAlmostEqual),
not with ==.)def")
      .def_property_readonly(
          "value", &Object::ShortInfo::getValue,
          R"def(float: references property ``actual`` (read-only)

The setter is available via point.value=xyz)def")
      .def_property_readonly("quality", &Object::ShortInfo::getQuality,
                             R"def(c104.Quality: the quality (read-only)

The setter is available via point.quality=xyz)def")
      .def("__repr__", &Object::ShortInfo::toString);

  py::class_<Object::ShortCmd, Object::Information,
             std::shared_ptr<Object::ShortCmd>>(
      m, "ShortCmd",
      "This class represents all specific short set point command information")
      .def(
          py::init([](const float target, const py::object &qualifier,
                      const std::optional<Object::DateTime> recorded_at) {
            return Object::ShortCmd::create(
                target, toNumber<LimitedUInt7>(qualifier), recorded_at);
          }),
          R"def(__init__(self: c104.ShortCmd, target: float, qualifier: c104.UInt7 | int = c104.UInt7(0), recorded_at: c104.DateTime | datetime.datetime | None = None) -> None

create a short set point command

Parameters
----------
target: float
    Target set-point value in 32-bit precision
qualifier: c104.UInt7
    Qualifier of set-point command
recorded_at: c104.DateTime | datetime.datetime, optional
    Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

Example
-------
>>> short_cmd = c104.ShortCmd(target=-23.45, qualifier=c104.UInt7(123), recorded_at=datetime.datetime.now(datetime.timezone.utc))
)def",
          "target"_a, "qualifier"_a = LimitedUInt7(0),
          "recorded_at"_a = py::none())
      .def_property_readonly("target", &Object::ShortCmd::getTarget,
                             R"def(float: the value (read-only)

This short float is stored as IEEE-754 single precision (32 bit), so values
that are not exactly representable lose precision (e.g. 23.45 becomes
23.450000762939453). Compare with a tolerance (e.g. assertAlmostEqual),
not with ==.)def")
      .def_property_readonly(
          "qualifier", &Object::ShortCmd::getQualifier,
          "c104.UInt7: the command qualifier information (read-only)")
      .def_property_readonly(
          "value", &Object::ShortCmd::getValue,
          R"def(float: references property ``target`` (read-only)

The setter is available via point.value=xyz)def")
      .def_property_readonly(
          "quality", &Object::ShortCmd::getQuality,
          "None: This information does not contain quality information.")
      .def("__repr__", &Object::ShortCmd::toString);

  py::class_<Object::NormalizedParameter, Object::Information,
             std::shared_ptr<Object::NormalizedParameter>>(
      m, "NormalizedParameter",
      "This class represents a parameter of measured values, normalized value "
      "(P_ME_NA_1)")
      .def(
          py::init(
              [](const py::object &value, const CS101_KindOfParameter kind) {
                return Object::NormalizedParameter::create(
                    toNumber<NormalizedFloat>(value), kind);
              }),
          R"def(__init__(self: c104.NormalizedParameter, value: c104.NormalizedFloat | float, kind: c104.Kpa) -> None

create a parameter of measured values, normalized value (P_ME_NA_1) (IEC 60870-5-101 7.3.5)

A server answers a parameter activation with the value in operation; a parameter has no time tag and no quality.

Parameters
----------
value: c104.NormalizedFloat
    Parameter value [-1.f, 1.f]
kind: c104.Kpa
    Kind of parameter: THRESHOLD, SMOOTHING_FACTOR, LOW_LIMIT or HIGH_LIMIT

Raises
------
ValueError
    kind is NOT_USED or undefined

Example
-------
>>> parameter = c104.NormalizedParameter(value=c104.NormalizedFloat(0.25), kind=c104.Kpa.THRESHOLD)
)def",
          "value"_a, "kind"_a)
      .def_property_readonly(
          "value", &Object::NormalizedParameter::getValue,
          "c104.NormalizedFloat: the parameter value (read-only)\n\n"
          "The setter is available via point.value=xyz")
      .def_property_readonly("kind", &Object::NormalizedParameter::getKind,
                             "c104.Kpa: the kind of parameter (read-only)")
      .def_property_readonly(
          "quality", &Object::NormalizedParameter::getQuality,
          "None: This information does not contain quality information.")
      .def("__repr__", &Object::NormalizedParameter::toString);

  py::class_<Object::ScaledParameter, Object::Information,
             std::shared_ptr<Object::ScaledParameter>>(
      m, "ScaledParameter",
      "This class represents a parameter of measured values, scaled value "
      "(P_ME_NB_1)")
      .def(
          py::init(
              [](const py::object &value, const CS101_KindOfParameter kind) {
                return Object::ScaledParameter::create(
                    toNumber<LimitedInt16>(value), kind);
              }),
          R"def(__init__(self: c104.ScaledParameter, value: c104.Int16 | int, kind: c104.Kpa) -> None

create a parameter of measured values, scaled value (P_ME_NB_1) (IEC 60870-5-101 7.3.5)

A server answers a parameter activation with the value in operation; a parameter has no time tag and no quality.

Parameters
----------
value: c104.Int16
    Parameter value [-32768, 32767]
kind: c104.Kpa
    Kind of parameter: THRESHOLD, SMOOTHING_FACTOR, LOW_LIMIT or HIGH_LIMIT

Raises
------
ValueError
    kind is NOT_USED or undefined

Example
-------
>>> parameter = c104.ScaledParameter(value=c104.Int16(100), kind=c104.Kpa.THRESHOLD)
)def",
          "value"_a, "kind"_a)
      .def_property_readonly("value", &Object::ScaledParameter::getValue,
                             "c104.Int16: the parameter value (read-only)\n\n"
                             "The setter is available via point.value=xyz")
      .def_property_readonly("kind", &Object::ScaledParameter::getKind,
                             "c104.Kpa: the kind of parameter (read-only)")
      .def_property_readonly(
          "quality", &Object::ScaledParameter::getQuality,
          "None: This information does not contain quality information.")
      .def("__repr__", &Object::ScaledParameter::toString);

  py::class_<Object::ShortParameter, Object::Information,
             std::shared_ptr<Object::ShortParameter>>(
      m, "ShortParameter",
      "This class represents a parameter of measured values, short floating "
      "point value (P_ME_NC_1)")
      .def(
          py::init([](const float value, const CS101_KindOfParameter kind) {
            return Object::ShortParameter::create(value, kind);
          }),
          R"def(__init__(self: c104.ShortParameter, value: float, kind: c104.Kpa) -> None

create a parameter of measured values, short floating point value (P_ME_NC_1) (IEC 60870-5-101 7.3.5)

A server answers a parameter activation with the value in operation; a parameter has no time tag and no quality.

Parameters
----------
value: float
    Parameter value in 32-bit precision
kind: c104.Kpa
    Kind of parameter: THRESHOLD, SMOOTHING_FACTOR, LOW_LIMIT or HIGH_LIMIT

Raises
------
ValueError
    kind is NOT_USED or undefined

Example
-------
>>> parameter = c104.ShortParameter(value=0.5, kind=c104.Kpa.THRESHOLD)
)def",
          "value"_a, "kind"_a)
      .def_property_readonly("value", &Object::ShortParameter::getValue,
                             "float: the parameter value (read-only)\n\n"
                             "The setter is available via point.value=xyz")
      .def_property_readonly("kind", &Object::ShortParameter::getKind,
                             "c104.Kpa: the kind of parameter (read-only)")
      .def_property_readonly(
          "quality", &Object::ShortParameter::getQuality,
          "None: This information does not contain quality information.")
      .def("__repr__", &Object::ShortParameter::toString);

  py::class_<Object::BinaryCounterInfo, Object::Information,
             std::shared_ptr<Object::BinaryCounterInfo>>(
      m, "BinaryCounterInfo",
      "This class represents all specific integrated totals of binary counter "
      "information point")
      .def(
          py::init([](const int32_t counter, const py::object &sequence,
                      const BinaryCounterQuality quality,
                      const std::optional<Object::DateTime> recorded_at) {
            return Object::BinaryCounterInfo::create(
                counter, toNumber<LimitedUInt5>(sequence), quality,
                recorded_at);
          }),
          R"def(__init__(self: c104.BinaryCounterInfo, counter: int, sequence: c104.UInt5 | int = c104.UInt5(0), quality: c104.BinaryCounterQuality = c104.BinaryCounterQuality(), recorded_at: c104.DateTime | datetime.datetime | None = None) -> None

create binary counter information

Parameters
----------
counter: int
    Counter value
sequence: c104.UInt5
    Counter info sequence number
quality: c104.BinaryCounterQuality
    Binary counter quality information
recorded_at: c104.DateTime | datetime.datetime, optional
    Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

Example
-------
>>> counter_info = c104.BinaryCounterInfo(counter=2345, sequence=c104.UInt5(5), quality=c104.BinaryCounterQuality.Invalid, recorded_at=datetime.datetime.now(datetime.timezone.utc))
)def",
          "counter"_a, "sequence"_a = LimitedUInt5(0),
          "quality"_a = BinaryCounterQuality::None,
          "recorded_at"_a = py::none())
      .def_property_readonly("counter", &Object::BinaryCounterInfo::getCounter,
                             "int: the value (read-only)")
      .def_property_readonly(
          "sequence", &Object::BinaryCounterInfo::getSequence,
          "c104.UInt5: the counter sequence number (read-only)")
      .def_property_readonly(
          "value", &Object::BinaryCounterInfo::getValue,
          R"def(int: references property ``counter`` (read-only)

The setter is available via point.value=xyz)def")
      .def_property_readonly(
          "frozen_value", &Object::BinaryCounterInfo::getFrozenValue,
          "int | None: counter value of the last freeze, None until the "
          "counter is frozen (read-only). Once frozen, the frozen reading is "
          "transmitted instead of the running value.")
      .def_property_readonly(
          "quality", &Object::BinaryCounterInfo::getQuality,
          R"def(c104.BinaryCounterQuality: the quality (read-only)

The setter is available via point.quality=xyz)def")
      .def("__repr__", &Object::BinaryCounterInfo::toString);

  py::class_<Object::ProtectionEquipmentEventInfo, Object::Information,
             std::shared_ptr<Object::ProtectionEquipmentEventInfo>>(
      m, "ProtectionEventInfo",
      "This class represents all specific protection equipment single event "
      "point information")
      .def(
          py::init([](const EventState state, const py::object &elapsed_ms,
                      const Quality quality,
                      const std::optional<Object::DateTime> recorded_at) {
            return Object::ProtectionEquipmentEventInfo::create(
                state, toNumber<LimitedUInt16>(elapsed_ms), quality,
                recorded_at);
          }),
          R"def(__init__(self: c104.ProtectionEventInfo, state: c104.EventState, elapsed_ms: c104.UInt16 | int = c104.UInt16(0), quality: c104.Quality = c104.Quality(), recorded_at: c104.DateTime | datetime.datetime | None = None) -> None

create event information raised by protection equipment

Parameters
----------
state: c104.EventState
    State of the event
elapsed_ms: c104.UInt16 | int
    Time in milliseconds elapsed, 0..59999
quality: c104.Quality
    Quality information
recorded_at: c104.DateTime | datetime.datetime, optional
    Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

Example
-------
>>> single_event = c104.ProtectionEventInfo(state=c104.EventState.ON, elapsed_ms=c104.UInt16(35000), quality=c104.Quality.Invalid, recorded_at=datetime.datetime.now(datetime.timezone.utc))
)def",
          "state"_a, "elapsed_ms"_a = LimitedUInt16(0),
          "quality"_a = Quality::None, "recorded_at"_a = py::none())
      .def_property_readonly("state",
                             &Object::ProtectionEquipmentEventInfo::getState,
                             "c104.EventState: the state (read-only)")
      .def_property_readonly(
          "value", &Object::ProtectionEquipmentEventInfo::getValue,
          R"def(c104.EventState: references property ``state`` (read-only)

The setter is available via point.value=xyz)def")
      .def_property_readonly("quality",
                             &Object::ProtectionEquipmentEventInfo::getQuality,
                             R"def(c104.Quality: the quality (read-only)

The setter is available via point.quality=xyz)def")
      .def_property_readonly(
          "elapsed_ms", &Object::ProtectionEquipmentEventInfo::getElapsed_ms,
          "c104.UInt16: the elapsed time in milliseconds (read-only)")
      .def("__repr__", &Object::ProtectionEquipmentEventInfo::toString);

  py::class_<Object::ProtectionEquipmentStartEventsInfo, Object::Information,
             std::shared_ptr<Object::ProtectionEquipmentStartEventsInfo>>(
      m, "ProtectionStartInfo",
      "This class represents all specific protection equipment packed start "
      "events point information")
      .def(
          py::init([](const StartEvents events,
                      const py::object &relay_duration_ms,
                      const Quality quality,
                      const std::optional<Object::DateTime> recorded_at) {
            return Object::ProtectionEquipmentStartEventsInfo::create(
                events, toNumber<LimitedUInt16>(relay_duration_ms), quality,
                recorded_at);
          }),
          R"def(__init__(self: c104.ProtectionStartInfo, events: c104.StartEvents, relay_duration_ms: c104.UInt16 | int = c104.UInt16(0), quality: c104.Quality = c104.Quality(), recorded_at: c104.DateTime | datetime.datetime | None = None) -> None

create packed event start information raised by protection equipment

Parameters
----------
events: c104.StartEvents
    Set of start events
relay_duration_ms: c104.UInt16 | int
    Time in milliseconds of relay duration, 0..59999
quality: c104.Quality
    Quality information
recorded_at: c104.DateTime | datetime.datetime, optional
    Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

Example
-------
>>> start_events = c104.ProtectionStartInfo(events=c104.StartEvents.General, relay_duration_ms=c104.UInt16(35000), quality=c104.Quality.Invalid, recorded_at=datetime.datetime.now(datetime.timezone.utc))
)def",
          "events"_a, "relay_duration_ms"_a = LimitedUInt16(0),
          "quality"_a = Quality::None, "recorded_at"_a = py::none())
      .def_property_readonly(
          "events", &Object::ProtectionEquipmentStartEventsInfo::getEvents,
          "c104.StartEvents: the started events (read-only)")
      .def_property_readonly(
          "relay_duration_ms",
          &Object::ProtectionEquipmentStartEventsInfo::getRelayDuration_ms,
          "c104.UInt16: the relay duration information (read-only)")
      .def_property_readonly(
          "value", &Object::ProtectionEquipmentStartEventsInfo::getValue,
          R"def(c104.StartEvents: references property ``events`` (read-only)

The setter is available via point.value=xyz)def")
      .def_property_readonly(
          "quality", &Object::ProtectionEquipmentStartEventsInfo::getQuality,
          R"def(c104.Quality: the quality (read-only)

The setter is available via point.quality=xyz)def")
      .def("__repr__", &Object::ProtectionEquipmentStartEventsInfo::toString);

  py::class_<Object::ProtectionEquipmentOutputCircuitInfo, Object::Information,
             std::shared_ptr<Object::ProtectionEquipmentOutputCircuitInfo>>(
      m, "ProtectionCircuitInfo",
      "This class represents all specific protection equipment output circuit "
      "point information")
      .def(
          py::init([](const OutputCircuits circuits,
                      const py::object &relay_operating_ms,
                      const Quality quality,
                      const std::optional<Object::DateTime> recorded_at) {
            return Object::ProtectionEquipmentOutputCircuitInfo::create(
                circuits, toNumber<LimitedUInt16>(relay_operating_ms), quality,
                recorded_at);
          }),
          R"def(__init__(self: c104.ProtectionCircuitInfo, circuits: c104.OutputCircuits, relay_operating_ms: c104.UInt16 | int = c104.UInt16(0), quality: c104.Quality = c104.Quality(), recorded_at: c104.DateTime | datetime.datetime | None = None) -> None

create output circuits information raised by protection equipment

Parameters
----------
circuits: c104.OutputCircuits
    Set of output circuits
relay_operating_ms: c104.UInt16 | int
    Time in milliseconds of relay operation, 0..59999
quality: c104.Quality
    Quality information
recorded_at: c104.DateTime | datetime.datetime, optional
    Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

Example
-------
>>> output_circuits = c104.ProtectionCircuitInfo(circuits=c104.OutputCircuits.PhaseL1|c104.OutputCircuits.PhaseL2, relay_operating_ms=35000, quality=c104.Quality.Invalid, recorded_at=datetime.datetime.now(datetime.timezone.utc))
)def",
          "circuits"_a, "relay_operating_ms"_a = LimitedUInt16(0),
          "quality"_a = Quality::None, "recorded_at"_a = py::none())
      .def_property_readonly(
          "circuits",
          &Object::ProtectionEquipmentOutputCircuitInfo::getCircuits,
          "c104.OutputCircuits: the output circuits (read-only)")
      .def_property_readonly(
          "relay_operating_ms",
          &Object::ProtectionEquipmentOutputCircuitInfo::getRelayOperating_ms,
          "c104.UInt16: the relay operation duration information (read-only)")
      .def_property_readonly(
          "value", &Object::ProtectionEquipmentOutputCircuitInfo::getValue,
          R"def(c104.OutputCircuits: references property ``circuits`` (read-only)

The setter is available via point.value=xyz)def")
      .def_property_readonly(
          "quality", &Object::ProtectionEquipmentOutputCircuitInfo::getQuality,
          R"def(c104.Quality: the quality (read-only)

The setter is available via point.quality=xyz)def")
      .def("__repr__", &Object::ProtectionEquipmentOutputCircuitInfo::toString);

  py::class_<Object::StatusWithChangeDetection, Object::Information,
             std::shared_ptr<Object::StatusWithChangeDetection>>(
      m, "StatusAndChanged",
      "This class represents all specific packed status point information with "
      "change detection")
      .def(
          py::init(&Object::StatusWithChangeDetection::create),
          R"def(__init__(self: c104.StatusAndChanged, status: c104.PackedSingle, changed: c104.PackedSingle = c104.PackedSingle(), quality: c104.Quality = c104.Quality(), recorded_at: c104.DateTime | datetime.datetime | None = None) -> None

create packed status information with change detection

Parameters
----------
status: c104.PackedSingle
    Set of current single values
changed: c104.PackedSingle
    Set of changed single values
quality: c104.Quality
    Quality information
recorded_at: c104.DateTime | datetime.datetime, optional
    Timestamp contained in the protocol message, or None if the protocol message type does not contain a timestamp.

Example
-------
>>> status_and_changed = c104.StatusAndChanged(status=c104.PackedSingle.I0|c104.PackedSingle.I5, changed=c104.PackedSingle(15), quality=c104.Quality.Invalid, recorded_at=datetime.datetime.now(datetime.timezone.utc))
)def",
          "status"_a, "changed"_a = static_cast<FieldSet16>(0),
          "quality"_a = Quality::None, "recorded_at"_a = py::none())
      .def_property_readonly(
          "status", &Object::StatusWithChangeDetection::getStatus,
          "c104.PackedSingle: the current status (read-only)")
      .def_property_readonly(
          "changed", &Object::StatusWithChangeDetection::getChanged,
          "c104.PackedSingle: the changed information (read-only)")
      .def_property_readonly(
          "value", &Object::StatusWithChangeDetection::getValue,
          R"def(c104.PackedSingle: references property ``status`` (read-only)

The setter is available via point.value=xyz)def")
      .def_property_readonly("quality",
                             &Object::StatusWithChangeDetection::getQuality,
                             R"def(c104.Quality: the quality (read-only)

The setter is available via point.quality=xyz)def")
      .def("__repr__", &Object::StatusWithChangeDetection::toString);
}
