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
 * @file Type.h
 * @brief mapping between type identifications and Information classes
 *
 * @package iec104-python
 * @namespace transformer
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#ifndef C104_TRANSFORMER_TYPE_H
#define C104_TRANSFORMER_TYPE_H

#include <memory>

#include "object/Information.h"

namespace Transformer {

/**
 * @brief default information of a point of the given type
 * @return writable information; types with time tag get recorded_at = now
 * @throws std::invalid_argument if the type is not supported for points
 */
[[nodiscard]] std::shared_ptr<Object::Information>
fromType(IEC60870_5_TypeID type);

/**
 * @brief type identification of an information with or without time tag
 * @details M_ME_ND_1 (normalized value without quality) is only reachable
 * by an explicit type
 * @throws std::invalid_argument if the class has no such form
 */
[[nodiscard]] IEC60870_5_TypeID asType(const Object::Information &info,
                                       bool timestamp);

} // namespace Transformer

#endif // C104_TRANSFORMER_TYPE_H
