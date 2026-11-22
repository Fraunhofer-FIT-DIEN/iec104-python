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
 * @file StatusWithChangeDetection.h
 * @brief StatusWithChangeDetection information class
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */
#ifndef C104_OBJECT_INFORMATION_STATUS_WITH_CHANGE_DETECTION_H
#define C104_OBJECT_INFORMATION_STATUS_WITH_CHANGE_DETECTION_H

#include "object/information/Information.h"

namespace Object {

/**
 * @brief 16 packed bool values with change indicator, quality and optional
 * recorded_at timestamp
 */
class StatusWithChangeDetection : public Information {
protected:
  /// @brief status value
  FieldSet16 status;
  /// @brief change detection indication
  FieldSet16 changed;
  /// @brief status quality
  Quality quality;

  [[nodiscard]] InfoValue getValueImpl() const override;
  void setValueImpl(InfoValue val) override;

  [[nodiscard]] InfoQuality getQualityImpl() const override;
  void setQualityImpl(InfoQuality val) override;

public:
  [[nodiscard]] static std::shared_ptr<StatusWithChangeDetection>
  create(const FieldSet16 status, const FieldSet16 changed = FieldSet16{},
         const Quality quality = Quality::None,
         const std::optional<Object::DateTime> recorded_at = std::nullopt) {
    return std::make_shared<StatusWithChangeDetection>(status, changed, quality,
                                                       recorded_at, false);
  };

  StatusWithChangeDetection(const FieldSet16 status, const FieldSet16 changed,
                            const Quality quality,
                            const std::optional<Object::DateTime> recorded_at,
                            bool readonly)
      : Information(recorded_at, readonly), status(status), changed(changed),
        quality(acceptQuality(quality, QUALITY_MASK_QDS_NO_OV, readonly,
                              "StatusWithChangeDetection")){};

  [[nodiscard]] FieldSet16 getStatus() const {
    std::lock_guard<std::mutex> const lock(stateMutex());
    return status;
  }

  [[nodiscard]] FieldSet16 getChanged() const {
    std::lock_guard<std::mutex> const lock(stateMutex());
    return changed;
  }

  [[nodiscard]] InfoCategory getCategory() const override {
    return InfoCategory::MONITORING_STATUS;
  }

  /// @brief quality bits of this type
  [[nodiscard]] virtual Quality qualityMask() const {
    return QUALITY_MASK_QDS_NO_OV;
  }

  [[nodiscard]] std::string name() const override { return "StatusAndChanged"; }

  [[nodiscard]] std::string toString() const override;

  [[nodiscard]] std::shared_ptr<Information> cloneUnlocked() const override {
    return std::make_shared<StatusWithChangeDetection>(*this);
  }
};

} // namespace Object

#endif // C104_OBJECT_INFORMATION_STATUS_WITH_CHANGE_DETECTION_H
