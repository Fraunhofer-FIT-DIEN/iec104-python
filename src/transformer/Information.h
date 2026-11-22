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
 * @file Information.h
 * @brief single codec between Information objects and lib60870 information
 * objects
 *
 * @package iec104-python
 * @namespace transformer
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#ifndef C104_TRANSFORMER_INFORMATION_H
#define C104_TRANSFORMER_INFORMATION_H

#include <cstdint>
#include <memory>

#include <cs101_information_objects.h>

#include "object/DateTime.h"
#include "object/Information.h"

namespace Transformer {

/**
 * @brief decode a received information object
 * @param io information object of a received ASDU
 * @param type type identification of the ASDU
 * @param stationTime time settings of the addressed station
 * @return read-only information, nullptr for the types without information
 * object (C_IC, C_CI, C_RD, C_TS, M_EI) and for unsupported types
 */
[[nodiscard]] std::shared_ptr<Object::Information>
fromInformationObject(InformationObject io, IEC60870_5_TypeID type,
                      const Object::StationTime &stationTime);

/**
 * @brief encode an information as information object of the given type
 * @param info information to encode, its class must match type
 * @param informationObjectAddress information object address
 * @param type type identification
 * @param stationTime time settings of the receiving station
 * @param select select flag of a command (ignored for other types)
 * @return owned information object, release with InformationObject_destroy
 * @throws std::invalid_argument if the class does not match type, the type is
 * not supported or the time tag cannot be encoded
 */
[[nodiscard]] InformationObject asInformationObject(
    const std::shared_ptr<Object::Information> &info,
    std::uint_fast32_t informationObjectAddress, IEC60870_5_TypeID type,
    const Object::StationTime &stationTime, bool select = false);

/**
 * @brief encode an information with or without time tag
 * @details the type is asType(*info, timestamp)
 * @throws std::invalid_argument see asInformationObject() and asType()
 */
[[nodiscard]] InformationObject
asInformationObject(const std::shared_ptr<Object::Information> &info,
                    std::uint_fast32_t informationObjectAddress, bool timestamp,
                    const Object::StationTime &stationTime,
                    bool select = false);

} // namespace Transformer

#endif // C104_TRANSFORMER_INFORMATION_H
