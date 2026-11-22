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
 * @file DateTimeCaster.h
 * @brief accept datetime.datetime wherever an optional c104.DateTime is taken
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#ifndef C104_OBJECT_DATETIMECASTER_H
#define C104_OBJECT_DATETIMECASTER_H

#include <optional>

#include <pybind11/pybind11.h>

#include "object/DateTime.h"

/**
 * @brief convert a datetime.datetime into a DateTime (V3 plan DEC-4)
 * @details naive values are local time (as in v2), aware values contribute
 * their UTC offset;
 * integer microseconds, never a float timestamp
 * @throws pybind11::type_error if value is not a datetime.datetime
 * @throws std::invalid_argument (ValueError) outside 2000..2099
 */
Object::DateTime DateTime_fromPython(const pybind11::handle &value,
                                     bool substituted, bool invalid,
                                     bool daylightSavingTime);

/// @brief convert a DateTime into a timezone-aware datetime.datetime
pybind11::object DateTime_toPython(const Object::DateTime &value);

namespace pybind11::detail {

/**
 * Optional DateTime arguments (recorded_at of the Information classes) take
 * None, a c104.DateTime or a datetime.datetime. A custom caster instead of
 * py::implicitly_convertible, because an implicit conversion swallows the
 * ValueError for an out-of-range datetime and reports a TypeError instead.
 */
template <> struct type_caster<std::optional<Object::DateTime>> {
  PYBIND11_TYPE_CASTER(std::optional<Object::DateTime>,
                       const_name("c104.DateTime | datetime.datetime | None"));

  bool load(handle src, bool convert) {
    if (!src || src.is_none()) {
      value = std::nullopt;
      return true;
    }
    make_caster<Object::DateTime> inner;
    if (inner.load(src, convert)) {
      value = cast_op<Object::DateTime &>(inner);
      return true;
    }
    const auto datetime = module_::import("datetime");
    if (isinstance(src, datetime.attr("datetime"))) {
      // raises ValueError for an out-of-range value
      value = DateTime_fromPython(src, false, false, false);
      return true;
    }
    return false;
  }

  static handle cast(const std::optional<Object::DateTime> &src,
                     return_value_policy /* policy */, handle parent) {
    if (!src.has_value()) {
      return none().release();
    }
    return make_caster<Object::DateTime>::cast(*src, return_value_policy::copy,
                                               parent);
  }
};

} // namespace pybind11::detail

#endif // C104_OBJECT_DATETIMECASTER_H
