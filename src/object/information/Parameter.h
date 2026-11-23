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
 * @file Parameter.h
 * @brief parameters of measured values (P_ME_NA_1, P_ME_NB_1, P_ME_NC_1)
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */
#ifndef C104_OBJECT_INFORMATION_PARAMETER_H
#define C104_OBJECT_INFORMATION_PARAMETER_H

#include "object/information/Information.h"

namespace Object {

/**
 * @brief parameter of measured values: value and kind of parameter
 * (IEC 60870-5-101 7.2.6.24, 7.3.5, V3 plan E2)
 * @details the qualifier of parameter of measured values carries the kind
 * (bits 1..6); LPC and POP are not used and always 0. Parameters have no
 * time tag and no quality.
 */
class Parameter : public Information {
protected:
  /// @brief kind of parameter (KPA), the raw value for received information
  CS101_KindOfParameter kind;

  /**
   * @brief accept a kind of parameter
   * @details received (read-only) values are kept, local values must be one
   * of the defined kinds 1..4
   * @throws std::invalid_argument for other local values
   */
  static CS101_KindOfParameter acceptKind(CS101_KindOfParameter kind,
                                          bool readonly);

public:
  Parameter(CS101_KindOfParameter kind, bool readonly);

  [[nodiscard]] CS101_KindOfParameter getKind() const {
    std::lock_guard<std::mutex> const lock(stateMutex());
    return kind;
  }

  [[nodiscard]] std::string name() const override { return "Parameter"; }

  /**
   * @brief a copy that the local application may modify
   * @details a server stores the parameter loaded by a master as its own
   * value in operation, which the application can change later
   */
  [[nodiscard]] std::shared_ptr<Information> writableCopy() const;

  [[nodiscard]] InfoCategory getCategory() const override {
    return InfoCategory::PARAMETER;
  }

protected:
  /// @brief common part of toString() of the child classes
  std::string parameter_toString(const std::string &value) const;
};

/// @brief parameter of measured values, normalized value (P_ME_NA_1)
class NormalizedParameter : public Parameter {
protected:
  NormalizedFloat value;

  [[nodiscard]] InfoValue getValueImpl() const override;
  void setValueImpl(InfoValue val) override;

public:
  [[nodiscard]] static std::shared_ptr<NormalizedParameter>
  create(const NormalizedFloat value, const CS101_KindOfParameter kind) {
    return std::make_shared<NormalizedParameter>(value, kind, false);
  }

  NormalizedParameter(const NormalizedFloat value,
                      const CS101_KindOfParameter kind, const bool readonly)
      : Parameter(kind, readonly), value(value) {}

  [[nodiscard]] NormalizedFloat getTarget() const {
    std::lock_guard<std::mutex> const lock(stateMutex());
    return value;
  }

  [[nodiscard]] std::string name() const override {
    return "NormalizedParameter";
  }

  [[nodiscard]] std::string toString() const override;

  [[nodiscard]] std::shared_ptr<Information> cloneUnlocked() const override {
    return std::make_shared<NormalizedParameter>(*this);
  }
};

/// @brief parameter of measured values, scaled value (P_ME_NB_1)
class ScaledParameter : public Parameter {
protected:
  LimitedInt16 value;

  [[nodiscard]] InfoValue getValueImpl() const override;
  void setValueImpl(InfoValue val) override;

public:
  [[nodiscard]] static std::shared_ptr<ScaledParameter>
  create(const LimitedInt16 value, const CS101_KindOfParameter kind) {
    return std::make_shared<ScaledParameter>(value, kind, false);
  }

  ScaledParameter(const LimitedInt16 value, const CS101_KindOfParameter kind,
                  const bool readonly)
      : Parameter(kind, readonly), value(value) {}

  [[nodiscard]] LimitedInt16 getTarget() const {
    std::lock_guard<std::mutex> const lock(stateMutex());
    return value;
  }

  [[nodiscard]] std::string name() const override { return "ScaledParameter"; }

  [[nodiscard]] std::string toString() const override;

  [[nodiscard]] std::shared_ptr<Information> cloneUnlocked() const override {
    return std::make_shared<ScaledParameter>(*this);
  }
};

/// @brief parameter of measured values, short floating point (P_ME_NC_1)
class ShortParameter : public Parameter {
protected:
  float value;

  [[nodiscard]] InfoValue getValueImpl() const override;
  void setValueImpl(InfoValue val) override;

public:
  [[nodiscard]] static std::shared_ptr<ShortParameter>
  create(const float value, const CS101_KindOfParameter kind) {
    return std::make_shared<ShortParameter>(value, kind, false);
  }

  ShortParameter(const float value, const CS101_KindOfParameter kind,
                 const bool readonly)
      : Parameter(kind, readonly), value(value) {}

  [[nodiscard]] float getTarget() const {
    std::lock_guard<std::mutex> const lock(stateMutex());
    return value;
  }

  [[nodiscard]] std::string name() const override { return "ShortParameter"; }

  [[nodiscard]] std::string toString() const override;

  [[nodiscard]] std::shared_ptr<Information> cloneUnlocked() const override {
    return std::make_shared<ShortParameter>(*this);
  }
};

} // namespace Object

#endif // C104_OBJECT_INFORMATION_PARAMETER_H
