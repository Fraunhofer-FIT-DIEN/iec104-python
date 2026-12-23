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
 * @file ScaledCmd.h
 * @brief ScaledCmd information class
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */
#ifndef C104_OBJECT_INFORMATION_SCALED_CMD_H
#define C104_OBJECT_INFORMATION_SCALED_CMD_H

#include "object/information/Command.h"

namespace Object {

/**
 * @brief LimitedInt16 value, select or execute flag, qualifier of set-point
 * command and optional recorded_at timestamp
 */
class ScaledCmd : public Command {
protected:
  /// @brief set-point value
  LimitedInt16 target;
  /// @brief select or execute command
  bool select;
  /// @brief set-point qualifier
  LimitedUInt7 qualifier;

  [[nodiscard]] InfoValue getValueImpl() const override;
  void setValueImpl(InfoValue val) override;

public:
  [[nodiscard]] static std::shared_ptr<ScaledCmd>
  create(const LimitedInt16 target,
         const LimitedUInt7 qualifier = LimitedUInt7{0},
         const std::optional<Object::DateTime> recorded_at = std::nullopt) {
    return std::make_shared<ScaledCmd>(target, false, qualifier, recorded_at,
                                       false);
  };

  ScaledCmd(const LimitedInt16 target, const bool select,
            const LimitedUInt7 qualifier,
            const std::optional<Object::DateTime> recorded_at, bool readonly)
      : Command(recorded_at, readonly), target(target), select(select),
        qualifier(qualifier){};

  [[nodiscard]] LimitedInt16 getTarget() const {
    std::lock_guard<std::mutex> const lock(stateMutex());
    return target;
  }

  [[nodiscard]] bool isSelectable() const override { return true; }

  [[nodiscard]] bool isSelect() const override { return select; }

  [[nodiscard]] LimitedUInt7 getQualifier() const {
    std::lock_guard<std::mutex> const lock(stateMutex());
    return qualifier;
  }

  [[nodiscard]] std::string name() const override { return "ScaledCmd"; }

  [[nodiscard]] std::string toString() const override;

  [[nodiscard]] std::shared_ptr<Information> cloneUnlocked() const override {
    return std::make_shared<ScaledCmd>(*this);
  }
};

} // namespace Object

#endif // C104_OBJECT_INFORMATION_SCALED_CMD_H
