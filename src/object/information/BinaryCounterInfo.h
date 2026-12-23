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
 * @file BinaryCounterInfo.h
 * @brief BinaryCounterInfo information class
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */
#ifndef C104_OBJECT_INFORMATION_BINARY_COUNTER_INFO_H
#define C104_OBJECT_INFORMATION_BINARY_COUNTER_INFO_H

#include "object/information/Information.h"

namespace Object {

/**
 * @brief binary counter value with read sequence number, quality and optional
 * recorded_at timestamp
 */
class BinaryCounterInfo : public Information {
protected:
  /// @brief counter value
  int32_t counter;
  /// @brief measurement sequence
  LimitedUInt5 sequence;
  /// @brief measurement quality
  BinaryCounterQuality quality;

public:
  /// @brief a counter reading as transmitted (BCR, 101 7.2.6.9)
  struct Reading {
    int32_t value;
    LimitedUInt5 sequence;
    BinaryCounterQuality quality;
    /// @brief time of the freeze, empty for the running value (V3 plan D4)
    std::optional<Object::DateTime> frozenAt{};
  };

protected:
  /// @brief frozen reading (V3 plan DEC-9), empty until the first freeze
  std::optional<Reading> frozen{};
  /// @brief the running value wrapped since the last freeze (CY)
  bool carryPending{false};
  /// @brief the counter was reset since the last freeze (CA)
  bool adjustedPending{false};

  [[nodiscard]] InfoValue getValueImpl() const override;
  void setValueImpl(InfoValue val) override;

  [[nodiscard]] InfoQuality getQualityImpl() const override;
  void setQualityImpl(InfoQuality val) override;

public:
  [[nodiscard]] static std::shared_ptr<BinaryCounterInfo>
  create(const int32_t counter, const LimitedUInt5 sequence = LimitedUInt5{0},
         const BinaryCounterQuality quality = BinaryCounterQuality::None,
         const std::optional<Object::DateTime> recorded_at = std::nullopt) {
    return std::make_shared<BinaryCounterInfo>(counter, sequence, quality,
                                               recorded_at, false);
  };

  BinaryCounterInfo(const int32_t counter, const LimitedUInt5 sequence,
                    const BinaryCounterQuality quality,
                    const std::optional<Object::DateTime> recorded_at,
                    bool readonly)
      : Information(recorded_at, readonly), counter(counter),
        sequence(sequence), quality(quality){};

  [[nodiscard]] int32_t getCounter() const {
    std::lock_guard<std::mutex> const lock(stateMutex());
    return counter;
  }

  [[nodiscard]] LimitedUInt5 getSequence() const {
    std::lock_guard<std::mutex> const lock(stateMutex());
    return sequence;
  }

  [[nodiscard]] InfoCategory getCategory() const override {
    return InfoCategory::MONITORING_COUNTER;
  }

  /**
   * @brief the reading to transmit: the frozen one, or the running value if
   * the counter was never frozen (DEC-9)
   */
  [[nodiscard]] Reading getReported() const;

  /// @brief frozen counter value, empty until the first freeze
  [[nodiscard]] std::optional<int32_t> getFrozenValue() const;

  /**
   * @brief copy the running value to the frozen reading
   * @details the sequence number is incremented modulo 32 (DEC-10); the
   * frozen flags are the application's flags OR carry (wrap detected since
   * the last freeze) OR adjusted (counter reset since the last freeze)
   * @param reset set the running value to 0 afterwards
   * @throws std::domain_error for read-only information
   */
  void freeze(bool reset);

  /**
   * @brief set the running value to 0 (counter reset, FRZ 3)
   * @details increments the sequence number, the next frozen reading
   * carries CA
   * @throws std::domain_error for read-only information
   */
  void reset();

  /**
   * @brief take over frozen reading and pending flags of the information
   * this one replaces (DataPoint::setInfo)
   */
  void adoptFreezeState(const BinaryCounterInfo &previous);

  [[nodiscard]] std::string name() const override {
    return "BinaryCounterInfo";
  }

  [[nodiscard]] std::string toString() const override;

  [[nodiscard]] std::shared_ptr<Information> cloneUnlocked() const override {
    return std::make_shared<BinaryCounterInfo>(*this);
  }
};

} // namespace Object

#endif // C104_OBJECT_INFORMATION_BINARY_COUNTER_INFO_H
