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

  // destructor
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

protected:
  OutgoingMessage();
  /**
   * @brief Create an outgoing message that should be sent via client or server
   * to a given DataPoint
   * @param point point that defines the receiver and related information of the
   * outgoing message
   * @throws std::invalid_argument if point reference or station reference is
   * invalid
   */
  explicit OutgoingMessage(const std::shared_ptr<Object::DataPoint> &point);

  /**
   * @brief encode the time tag of the information snapshot in the station's
   * timezone (V3 plan DEC-5): recorded_at, else processed_at as module
   * generated time tag
   * @throws std::invalid_argument if the wall clock is outside 2000..2099
   */
  void encodeTime(sCP56Time2a &out) const;

  /// @brief time settings of the receiving station, taken at creation
  Object::StationTime stationTime{};
};

} // namespace Message
} // namespace Remote

#endif // C104_REMOTE_MESSAGE_OUTGOINGMESSAGE_H
