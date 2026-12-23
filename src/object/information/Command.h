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
 * @file Command.h
 * @brief Command information class
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */
#ifndef C104_OBJECT_INFORMATION_COMMAND_H
#define C104_OBJECT_INFORMATION_COMMAND_H

#include "object/information/Information.h"

namespace Object {

class Command : public Information {
protected:
  /**
   * @brief qualifier of command QU (101 7.2.6.26): 5 bits
   * @throws std::invalid_argument if value exceeds 31
   */
  static std::uint8_t acceptQualifier(unsigned value) {
    if (value > 31) {
      throw std::invalid_argument("Qualifier of command " +
                                  std::to_string(value) +
                                  " exceeds 31 (5 bits)");
    }
    return static_cast<std::uint8_t>(value);
  }

  /**
   * @brief reject command states that are not permitted (101 7.2.6.16/17)
   * @details local information only, received states are kept so that the
   * server can refuse the command
   */
  static void assertCommandState(int state, bool readonly,
                                 const char *className) {
    if (!readonly && (state == 0 || state == 3)) {
      throw std::invalid_argument(std::string(className) + " state " +
                                  std::to_string(state) +
                                  " is not permitted (IEC 60870-5-101 "
                                  "7.2.6.16/17), use OFF/ON or LOWER/HIGHER");
    }
  }

public:
public:
  explicit Command(std::optional<Object::DateTime> recorded_at = std::nullopt,
                   bool readonly = false);

  [[nodiscard]] virtual bool isSelectable() const { return false; }
  [[nodiscard]] virtual bool isSelect() const { return false; }

  [[nodiscard]] std::string name() const override { return "Command"; }

  [[nodiscard]] InfoCategory getCategory() const override {
    return InfoCategory::COMMAND;
  }

  [[nodiscard]] std::string toString() const override;
};

} // namespace Object

#endif // C104_OBJECT_INFORMATION_COMMAND_H
