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
 * @file SingleCmd.h
 * @brief SingleCmd information class
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */
#ifndef C104_OBJECT_INFORMATION_SINGLE_CMD_H
#define C104_OBJECT_INFORMATION_SINGLE_CMD_H

#include "object/information/Command.h"

namespace Object {

/**
 * @brief bool value, select or execute flag, qualifier of command and optional
 * recorded_at timestamp
 */
class SingleCmd : public Command {
protected:
  /// @brief single value
  bool on;
  /// @brief select or execute command
  bool select;
  /// @brief qualifier of command QU, 0..31 (101 7.2.6.26), values without
  /// a CS101_QualifierOfCommand name are kept
  std::uint8_t qualifier;

  [[nodiscard]] InfoValue getValueImpl() const override;
  void setValueImpl(InfoValue val) override;

public:
  /// @brief constructor with a named qualifier of command
  SingleCmd(const bool on, const bool select,
            const CS101_QualifierOfCommand qualifier,
            const std::optional<Object::DateTime> recorded_at, bool readonly)
      : SingleCmd(on, select, static_cast<std::uint8_t>(qualifier), recorded_at,
                  readonly) {}

  [[nodiscard]] static std::shared_ptr<SingleCmd> create(
      const bool on,
      const CS101_QualifierOfCommand qualifier = CS101_QualifierOfCommand::NONE,
      const std::optional<Object::DateTime> recorded_at = std::nullopt) {
    return std::make_shared<SingleCmd>(on, false, qualifier, recorded_at,
                                       false);
  };

  SingleCmd(const bool on, const bool select, const std::uint8_t qualifier,
            const std::optional<Object::DateTime> recorded_at, bool readonly)
      : Command(recorded_at, readonly), on(on), select(select),
        qualifier(acceptQualifier(qualifier)){};

  [[nodiscard]] bool isOn() const {
    std::lock_guard<std::mutex> const lock(stateMutex());
    return on;
  }

  [[nodiscard]] bool isSelectable() const override { return true; }

  [[nodiscard]] bool isSelect() const override { return select; }

  /// @brief qualifier of command QU 0..31, see QualifierOfCommand_toString
  [[nodiscard]] std::uint8_t getQualifier() const {
    std::lock_guard<std::mutex> const lock(stateMutex());
    return qualifier;
  }

  [[nodiscard]] std::string name() const override { return "SingleCmd"; }

  [[nodiscard]] std::string toString() const override;

  [[nodiscard]] std::shared_ptr<Information> cloneUnlocked() const override {
    return std::make_shared<SingleCmd>(*this);
  }
};

} // namespace Object

#endif // C104_OBJECT_INFORMATION_SINGLE_CMD_H
