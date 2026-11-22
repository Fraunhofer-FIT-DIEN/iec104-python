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
 * @file Generic.h
 * @brief information-less types (C_IC, C_CI, C_RD, C_CS, M_EI)
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */
#ifndef C104_OBJECT_INFORMATION_GENERIC_H
#define C104_OBJECT_INFORMATION_GENERIC_H

#include "object/information/Information.h"

namespace Object {

/**
 * @brief information of the types without process value: system commands
 * (interrogation, counter interrogation, read, clock synchronization) and end
 * of initialization; carries only the optional time tag
 */
class Generic : public Information {
public:
  [[nodiscard]] static std::shared_ptr<Generic>
  create(const std::optional<Object::DateTime> recorded_at = std::nullopt) {
    return std::make_shared<Generic>(recorded_at, false);
  }

  explicit Generic(std::optional<Object::DateTime> recorded_at = std::nullopt,
                   bool readonly = false)
      : Information(std::move(recorded_at), readonly) {}

  [[nodiscard]] InfoCategory getCategory() const override {
    return InfoCategory::GENERIC;
  }

  [[nodiscard]] std::string name() const override { return "Generic"; }

  [[nodiscard]] std::string toString() const override;

  [[nodiscard]] std::shared_ptr<Information> cloneUnlocked() const override {
    return std::make_shared<Generic>(*this);
  }
};

} // namespace Object

#endif // C104_OBJECT_INFORMATION_GENERIC_H
