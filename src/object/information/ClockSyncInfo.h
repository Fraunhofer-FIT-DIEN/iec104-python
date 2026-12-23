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
 * @file ClockSyncInfo.h
 * @brief time of a clock synchronization command (C_CS_NA_1)
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */
#ifndef C104_OBJECT_INFORMATION_CLOCK_SYNC_INFO_H
#define C104_OBJECT_INFORMATION_CLOCK_SYNC_INFO_H

#include "object/information/Information.h"

namespace Object {

/**
 * @brief information of a clock synchronization command (C_CS_NA_1): the
 * transmitted time is the recorded_at time tag; no process value, category
 * GENERIC
 */
class ClockSyncInfo : public Information {
public:
  [[nodiscard]] static std::shared_ptr<ClockSyncInfo>
  create(const std::optional<Object::DateTime> recorded_at = std::nullopt) {
    return std::make_shared<ClockSyncInfo>(recorded_at, false);
  }

  explicit ClockSyncInfo(
      std::optional<Object::DateTime> recorded_at = std::nullopt,
      bool readonly = false)
      : Information(std::move(recorded_at), readonly) {}

  [[nodiscard]] InfoCategory getCategory() const override {
    return InfoCategory::GENERIC;
  }

  [[nodiscard]] std::string name() const override { return "ClockSyncInfo"; }

  [[nodiscard]] std::string toString() const override;

  [[nodiscard]] std::shared_ptr<Information> cloneUnlocked() const override {
    return std::make_shared<ClockSyncInfo>(*this);
  }
};

} // namespace Object

#endif // C104_OBJECT_INFORMATION_CLOCK_SYNC_INFO_H
