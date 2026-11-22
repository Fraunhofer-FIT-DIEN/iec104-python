/**
 * Copyright 2024-2026 Fraunhofer Institute for Applied Information Technology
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
 * @file StepInfo.h
 * @brief StepInfo information class
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */
#ifndef C104_OBJECT_INFORMATION_STEP_INFO_H
#define C104_OBJECT_INFORMATION_STEP_INFO_H

#include "object/information/Information.h"

namespace Object {

/**
 * @brief step position value with transition info, quality and optional
 * recorded_at timestamp
 */
class StepInfo : public Information {
protected:
  /// @brief step position value
  LimitedInt7 position;
  /// @brief step is in transition
  bool transient;
  /// @brief step position quality
  Quality quality;

  [[nodiscard]] InfoValue getValueImpl() const override;
  void setValueImpl(InfoValue val) override;

  [[nodiscard]] InfoQuality getQualityImpl() const override;
  void setQualityImpl(InfoQuality val) override;

public:
  [[nodiscard]] static std::shared_ptr<StepInfo>
  create(const LimitedInt7 position, const bool transient = false,
         const Quality quality = Quality::None,
         const std::optional<Object::DateTime> recorded_at = std::nullopt) {
    return std::make_shared<StepInfo>(position, transient, quality, recorded_at,
                                      false);
  };

  StepInfo(const LimitedInt7 position, const bool transient,
           const Quality quality,
           const std::optional<Object::DateTime> recorded_at, bool readonly)
      : Information(recorded_at, readonly), position(position),
        transient(transient), quality(acceptQuality(quality, QUALITY_MASK_QDS,
                                                    readonly, "StepInfo")){};

  [[nodiscard]] LimitedInt7 getPosition() const {
    std::lock_guard<std::mutex> const lock(stateMutex());
    return position;
  }

  [[nodiscard]] bool isTransient() const {
    std::lock_guard<std::mutex> const lock(stateMutex());
    return transient;
  }

  [[nodiscard]] InfoCategory getCategory() const override {
    return InfoCategory::MONITORING_STATUS;
  }

  /// @brief quality bits of this type
  [[nodiscard]] virtual Quality qualityMask() const { return QUALITY_MASK_QDS; }

  [[nodiscard]] std::string name() const override { return "StepInfo"; }

  [[nodiscard]] std::string toString() const override;

  [[nodiscard]] std::shared_ptr<Information> cloneUnlocked() const override {
    return std::make_shared<StepInfo>(*this);
  }
};

} // namespace Object

#endif // C104_OBJECT_INFORMATION_STEP_INFO_H
