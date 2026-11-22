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
