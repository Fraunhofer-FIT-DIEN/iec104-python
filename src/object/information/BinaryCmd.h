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
 * @file BinaryCmd.h
 * @brief BinaryCmd information class
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */
#ifndef C104_OBJECT_INFORMATION_BINARY_CMD_H
#define C104_OBJECT_INFORMATION_BINARY_CMD_H

#include "object/information/Command.h"

namespace Object {

/**
 * @brief binary value and optional recorded_at timestamp
 */
class BinaryCmd : public Command {
protected:
  /// @brief binary blob
  Byte32 blob;

  [[nodiscard]] InfoValue getValueImpl() const override;
  void setValueImpl(InfoValue val) override;

public:
  [[nodiscard]] static std::shared_ptr<BinaryCmd>
  create(const Byte32 blob,
         const std::optional<Object::DateTime> recorded_at = std::nullopt) {
    return std::make_shared<BinaryCmd>(blob, recorded_at, false);
  };

  BinaryCmd(const Byte32 blob,
            const std::optional<Object::DateTime> recorded_at, bool readonly)
      : Command(recorded_at, readonly), blob(blob){};

  [[nodiscard]] Byte32 getBlob() const {
    std::lock_guard<std::mutex> const lock(stateMutex());
    return blob;
  }

  [[nodiscard]] std::string name() const override { return "BinaryCmd"; }

  [[nodiscard]] std::string toString() const override;

  [[nodiscard]] std::shared_ptr<Information> cloneUnlocked() const override {
    return std::make_shared<BinaryCmd>(*this);
  }
};

} // namespace Object

#endif // C104_OBJECT_INFORMATION_BINARY_CMD_H
