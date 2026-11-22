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
 * @file Information.h
 * @brief Information information class
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */
#ifndef C104_OBJECT_INFORMATION_INFORMATION_H
#define C104_OBJECT_INFORMATION_INFORMATION_H

#include <atomic>
#include <mutex>
#include <optional>
#include <variant>

#include <cs101_information_objects.h>

#include "object/DateTime.h"
#include "types.h"

namespace Object {

/**
 * @brief category of an information class (direction and kind of process
 * information)
 */
enum class InfoCategory {
  /// @brief monitoring direction: states and measured values
  MONITORING_STATUS,
  /// @brief monitoring direction: integrated totals (counters)
  MONITORING_COUNTER,
  /// @brief monitoring direction: events of protection equipment
  MONITORING_EVENT,
  /// @brief control direction: commands
  COMMAND,
  /// @brief control direction: parameters
  PARAMETER,
  /// @brief no process information: the clock synchronization command and
  /// the abstract base class
  GENERIC
};

class Information : public std::enable_shared_from_this<Information> {
private:
  mutable std::mutex mtx;

protected:
  /// @brief timestamp of information value generation with its CP56Time2a
  /// flags, optional
  std::optional<Object::DateTime> recorded_at;

  /// @brief timestamp of last local processing (sending or receiving)
  Object::DateTime processed_at;

  /// @brief toggle, if modification is allowed or not
  std::atomic_bool readonly;

  /// @brief retrieve the primary value property - must be implemented by child
  /// classes
  [[nodiscard]] virtual InfoValue getValueImpl() const;
  /// @brief update the primary value property - must be implemented by child
  /// classes
  virtual void setValueImpl(InfoValue val);

  /// @brief retrieve the primary quality property - must be implemented by
  /// child classes
  [[nodiscard]] virtual InfoQuality getQualityImpl() const;
  /// @brief update the primary quality property - must be implemented by child
  /// classes
  virtual void setQualityImpl(InfoQuality val);

  /// @brief converts the common attributes of the current Information instance
  /// to a string representation
  std::string base_toString() const;

  /**
   * @brief mutex guarding the value members of this instance and its child
   * classes: setValue()/setQuality() write them under it, so every getter
   * reads under it as well (encoders run on lib60870 threads while Python
   * assigns values). Never call a locking getter while holding it.
   */
  std::mutex &stateMutex() const { return mtx; }

  /**
   * @brief quality of an information, restricted to the bits of its type
   * @details received (read-only) information is masked silently, local
   * information must not contain other bits (V3 plan C5)
   * @param quality requested quality
   * @param allowed quality bits of the type
   * @param readonly true for received information
   * @param className name of the information class for the error message
   * @throws std::invalid_argument if a local quality has other bits set
   */
  static Quality acceptQuality(Quality quality, Quality allowed, bool readonly,
                               const char *className);

  /**
   * @brief duration of a CP16Time2a, 0..59999 ms (101 7.2.6.20)
   * @details received (read-only) values are kept unchanged
   * @throws std::overflow_error if a local value exceeds 59999
   */
  static LimitedUInt16 acceptCP16Time2a(LimitedUInt16 value, bool readonly);

public:
  // constructor
  explicit Information(
      std::optional<Object::DateTime> recorded_at = std::nullopt,
      bool readonly = false);

  /**
   * @brief copy the state of another instance, used by clone() only
   * @details does not lock other.mtx, clone() holds it during the copy
   */
  Information(const Information &other)
      : std::enable_shared_from_this<Information>(),
        recorded_at(other.recorded_at), processed_at(other.processed_at),
        readonly(other.readonly.load()) {}
  Information &operator=(const Information &) = delete;

  /**
   * @brief create an independent deep copy of the same dynamic type
   * @details used by DataPoint::setInfo(), so one python object assigned to
   * several points never becomes shared mutable state, and normalising the
   * timestamp never modifies the caller's object
   * @return new instance with identical values
   */
  [[nodiscard]] std::shared_ptr<Information> clone() const {
    std::lock_guard<std::mutex> lock(mtx);
    return cloneUnlocked();
  }

  /**
   * @brief copy this instance, caller holds mtx - must be implemented by
   * child classes
   */
  [[nodiscard]] virtual std::shared_ptr<Information> cloneUnlocked() const {
    return std::make_shared<Information>(*this);
  }

  // destructor
  virtual ~Information() = default;

  /// @brief retrieve the primary value property as variant
  [[nodiscard]] virtual InfoValue getValue();
  /// @brief update the primary value property from variant
  virtual void setValue(InfoValue val);

  /// @brief retrieve the primary quality property as variant
  [[nodiscard]] virtual InfoQuality getQuality();
  /// @brief update the primary quality property from variant
  virtual void setQuality(InfoQuality val);

  /// @brief UTC instant of the recorded timestamp, if any
  [[nodiscard]] std::optional<std::chrono::system_clock::time_point>
  getRecordedAt() const {
    std::lock_guard<std::mutex> lock(mtx);
    if (!recorded_at.has_value()) {
      return std::nullopt;
    }
    return recorded_at->getTime();
  }

  /// @brief recorded timestamp including its CP56Time2a flags (copy)
  [[nodiscard]] std::optional<Object::DateTime> getRecordedAtDateTime() const {
    std::lock_guard<std::mutex> lock(mtx);
    return recorded_at;
  }

  /// @brief set or clear the recorded timestamp; a time_point converts
  /// implicitly; no-op for read-only information
  /// @throws std::invalid_argument if it cannot be encoded (2000..2099)
  virtual void setRecordedAt(std::optional<Object::DateTime> val);

  [[nodiscard]] std::chrono::system_clock::time_point getProcessedAt() const {
    std::lock_guard<std::mutex> lock(mtx);
    return processed_at.getTime();
  }

  /// @brief processed timestamp as DateTime (copy)
  [[nodiscard]] Object::DateTime getProcessedAtDateTime() const {
    std::lock_guard<std::mutex> lock(mtx);
    return processed_at;
  }

  /**
   * @brief the timestamp an outgoing message carries: the recorded one if
   * set, else the processed one
   */
  [[nodiscard]] Object::DateTime getReportedAt() const {
    std::lock_guard<std::mutex> lock(mtx);
    return recorded_at.value_or(processed_at);
  }

  void setProcessedAt(Object::DateTime val);

  virtual void setReadonly();
  [[nodiscard]] bool isReadonly() const { return readonly; }

  /// @brief name of the concrete Information type, overridden by every child
  /// class (virtual so diagnostics name the dynamic type)
  [[nodiscard]] virtual std::string name() const { return "Information"; }

  /// @brief category of the concrete Information type
  [[nodiscard]] virtual InfoCategory getCategory() const {
    return InfoCategory::GENERIC;
  }

  /// @brief converts the current Information instance to a string
  /// representation
  virtual std::string toString() const;
};

} // namespace Object

#endif // C104_OBJECT_INFORMATION_INFORMATION_H
