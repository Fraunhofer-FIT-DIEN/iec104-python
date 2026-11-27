/**
 * Copyright 2020-2025 Fraunhofer Institute for Applied Information Technology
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
 * @file OutgoingMessage.h
 * @brief abstract base class for outgoing ASDU messages
 *
 * @package iec104-python
 * @namespace Remote::Message
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#ifndef C104_REMOTE_MESSAGE_OUTGOINGMESSAGE_H
#define C104_REMOTE_MESSAGE_OUTGOINGMESSAGE_H

#include "IMessageInterface.h"
#include "object/DateTime.h"

namespace Remote {
namespace Message {

/**
 * @brief model to modify and transmit Remote::Command and Remote::Report
 * objects
 * @todo add support for packed messages / multiple IOs in outgoing message
 */
class OutgoingMessage : public IMessageInterface {
public:
  // noncopyable
  OutgoingMessage(const OutgoingMessage &) = delete;
  OutgoingMessage &operator=(const OutgoingMessage &) = delete;

  /**
   * @brief Create the message that reports or commands the information of a
   * point, type identification of the point
   * @param point point whose information is sent
   * @param select select flag of a command in select-and-execute mode
   * @throws std::invalid_argument if point reference, point type or station
   * reference is invalid, or the information cannot be encoded
   */
  [[nodiscard]] static std::shared_ptr<OutgoingMessage>
  create(const std::shared_ptr<Object::DataPoint> &point,
         const bool select = false,
         const std::optional<bool> timestamp = std::nullopt) {
    // Not using std::make_shared because the constructor is protected.
    return std::shared_ptr<OutgoingMessage>(
        new OutgoingMessage(point, select, timestamp));
  }

  // destructor, releases the information object
  ~OutgoingMessage() override;

  /**
   * @brief Setter for originator address of outgoing message
   * @param address address that identifies the client related to this message
   */
  void setOriginatorAddress(uint_fast8_t address);

  // CAUSE OF TRANSMISSION

  /**
   * @brief Setter for cause of transmission: why should this message be send
   * @param cause of transmission as enum
   */
  void setCauseOfTransmission(CS101_CauseOfTransmission cause);

  /// @brief set the P/N bit (negative confirmation)
  void setNegative(bool value) { negative.store(value); }

  /// @brief set the T bit: the message was generated during a test
  /// (101 7.2.3)
  void setTest(bool value) { test.store(value); }

protected:
  OutgoingMessage();
  /**
   * @brief Create an outgoing message that should be sent via client or server
   * to a given DataPoint
   * @param point point that defines the receiver and related information of the
   * outgoing message
   * @param select select flag of a command
   * @throws std::invalid_argument if point reference or station reference is
   * invalid, or the information cannot be encoded
   */
  OutgoingMessage(const std::shared_ptr<Object::DataPoint> &point, bool select,
                  std::optional<bool> timestamp);

  /// @brief time settings of the receiving station, taken at creation
  Object::StationTime stationTime{};
};

} // namespace Message
} // namespace Remote

#endif // C104_REMOTE_MESSAGE_OUTGOINGMESSAGE_H
