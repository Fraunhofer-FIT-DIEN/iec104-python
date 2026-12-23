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
#include <optional>

#include "object/Information.h"

/**
 * @brief codec between information objects and lib60870, and the type and
 * cause of transmission rules of IEC 60870-5-101/104 (types, time tags,
 * causes allowed per type)
 */
namespace Transformer {

/**
 * @brief default information of a point of the given type
 * @return writable information; types with time tag get recorded_at = now
 * @throws std::invalid_argument if the type is not supported for points
 */
[[nodiscard]] std::shared_ptr<Object::Information>
fromType(IEC60870_5_TypeID type);

/**
 * @brief return information of a command: the monitoring information that
 * reports the commanded state (V3 plan DEC-I2)
 * @details C_SC -> M_SP, C_DC -> M_DP, C_RC -> M_ST (LOWER = -1, HIGHER = 1),
 * C_BO -> M_BO, C_SE_NA/NB/NC -> M_ME_NA/NB/NC; quality good, recorded_at of
 * the command
 * @return writable information, nullptr if the class is no such command
 */
[[nodiscard]] std::shared_ptr<Object::Information>
returnInformation(const Object::Information &command);

/**
 * @brief type identification of an information with or without time tag
 * @throws std::invalid_argument if the class has no such form
 */
[[nodiscard]] IEC60870_5_TypeID asType(const Object::Information &info,
                                       bool timestamp);

/**
 * @brief test if the class of an information has a form with or without
 * time tag
 */
[[nodiscard]] bool hasForm(const Object::Information &info, bool timestamp);

/**
 * @brief test if a type identification carries a CP56Time2a time tag
 */
[[nodiscard]] bool hasTimeTag(IEC60870_5_TypeID type);

/**
 * @brief the same information class without time tag
 * @details types with time tag map to their form without time tag, all other
 * types (incl. those that exist with time tag only) map to themselves; two
 * types describe the same information class if their results are equal
 */
[[nodiscard]] IEC60870_5_TypeID withoutTimeTag(IEC60870_5_TypeID type);

/**
 * @brief test if a type identification may be sent as a sequence of
 * information elements (SQ = 1)
 * @details IEC 60870-5-101 7.3.1: types 1, 3, 5, 7, 9, 11, 13, 15, 20 and
 * 21; time-tagged types exist only with SQ = 0 (V3 plan E1)
 */
[[nodiscard]] bool sequenceAllowed(IEC60870_5_TypeID type);

/**
 * @brief test if an ASDU of this type carries a single information object
 * @details IEC 60870-5-101 7.3.1.33/34: types 39 and 40
 */
[[nodiscard]] bool singleObjectOnly(IEC60870_5_TypeID type);

/**
 * @brief test if a cause of transmission may carry time-tagged types
 * @details IEC 60870-5-104 clause 9 (type/cause assignment) and 101 7.4.5,
 * 7.4.13: periodic (1), background scan (2) and interrogation responses
 * (20..36) use types without time tag only
 */
[[nodiscard]] bool timeTagAllowed(CS101_CauseOfTransmission cause);

/**
 * @brief resolve the time tag of one transmission
 * @param cause cause of transmission
 * @param requested explicit request, std::nullopt to follow the point
 * @return false if the cause forbids time tags, else requested
 * @throws std::invalid_argument if a time tag is requested explicitly for a
 * cause that forbids it
 */
[[nodiscard]] std::optional<bool>
resolveTimeTag(CS101_CauseOfTransmission cause, std::optional<bool> requested);

/**
 * @brief test if a type identification may be sent with a cause
 * @details IEC 60870-5-104 clause 9 (type/cause assignment table), both
 * directions; used by the receive whitelist and the send paths (V3 plan C6)
 */
[[nodiscard]] bool causeAllowed(IEC60870_5_TypeID type,
                                CS101_CauseOfTransmission cot);

} // namespace Transformer

#endif // C104_TRANSFORMER_TYPE_H
