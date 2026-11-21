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
 * @file Tuple.h
 * @brief convert C++ containers to immutable python tuples
 *
 * @package iec104-python
 * @namespace module
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#ifndef C104_MODULE_TUPLE_H
#define C104_MODULE_TUPLE_H

#include <cstddef>
#include <vector>

#include <pybind11/pybind11.h>

namespace Module {

/**
 * @brief Convert a vector into an immutable python tuple
 * @param data elements, each convertible by pybind11
 * @return a tuple with the elements in order
 */
template <typename T>
inline pybind11::tuple vector_to_tuple(const std::vector<T> &data) {
  pybind11::tuple result(data.size());
  std::size_t i = 0;
  for (const auto &item : data) {
    result[i++] = pybind11::cast(item);
  }
  return result;
}

} // namespace Module

#endif // C104_MODULE_TUPLE_H
