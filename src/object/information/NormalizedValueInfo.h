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
 * @file NormalizedValueInfo.h
 * @brief NormalizedValueInfo information class (M_ME_ND_1)
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#ifndef C104_OBJECT_INFORMATION_NORMALIZED_VALUE_INFO_H
#define C104_OBJECT_INFORMATION_NORMALIZED_VALUE_INFO_H

#include "object/information/NormalizedInfo.h"

namespace Object {

/**
 * @brief normalized measured value without quality descriptor (M_ME_ND_1)
 * @details a NormalizedInfo whose quality is never transmitted; the type
 * exists without time tag only (IEC 60870-5-101 7.3.1.21). Being a subclass
 * keeps checks for NormalizedInfo working for this type. Setting a quality
 * other than Quality::None raises std::invalid_argument.
 */
class NormalizedValueInfo : public NormalizedInfo {
public:
  [[nodiscard]] static std::shared_ptr<NormalizedValueInfo>
  create(const NormalizedFloat actual) {
    return std::make_shared<NormalizedValueInfo>(actual, Quality::None,
                                                 std::nullopt, false);
  }

  NormalizedValueInfo(const NormalizedFloat actual, const Quality quality,
                      const std::optional<Object::DateTime> recorded_at,
                      bool readonly)
      : NormalizedInfo(actual, quality, recorded_at, readonly) {
    // M_ME_ND_1 carries no quality descriptor
    this->quality =
        acceptQuality(quality, Quality::None, readonly, "NormalizedValueInfo");
  };

  [[nodiscard]] Quality qualityMask() const override { return Quality::None; }

  [[nodiscard]] std::string name() const override {
    return "NormalizedValueInfo";
  }

  [[nodiscard]] std::shared_ptr<Information> cloneUnlocked() const override {
    return std::make_shared<NormalizedValueInfo>(*this);
  }
};

} // namespace Object

#endif // C104_OBJECT_INFORMATION_NORMALIZED_VALUE_INFO_H
