/**
 * Copyright 2020-2026 Fraunhofer Institute for Applied Information Technology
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
 * @file IncomingMessage.h
 * @brief create a message object from ASDU struct
 *
 * @package iec104-python
 * @namespace Remote::Message
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#ifndef C104_REMOTE_MESSAGE_INCOMINGMESSAGE_H
#define C104_REMOTE_MESSAGE_INCOMINGMESSAGE_H

#include "IMessageInterface.h"
#include "module/GilAwareMutex.h"
#include "object/DateTime.h"
#include "remote/Peer.h"
#include <functional>

namespace Remote {

namespace Message {

/**
 * @brief facade model to read incoming messages (ASDU packages)
 */
/**
 * @brief an ASDU that is refused with a negative mirror (101 7.2.3)
 * @details thrown while an IncomingMessage is created, the receiver answers
 * with the mirrored ASDU, P/N = 1 and the given cause (44 unknown type, 46
 * unknown common address)
 */
class RejectedMessageError : public std::invalid_argument {
public:
  RejectedMessageError(const std::string &what,
                       const CS101_CauseOfTransmission cause)
      : std::invalid_argument(what), cause(cause) {}

  /// @brief cause of transmission of the negative mirror
  const CS101_CauseOfTransmission cause;
};

class IncomingMessage : public IMessageInterface,
                        public std::enable_shared_from_this<IncomingMessage> {
public:
  // noncopyable
  IncomingMessage(const IncomingMessage &) = delete;
  IncomingMessage &operator=(const IncomingMessage &) = delete;

  /**
   * @brief Create an IncomingMessage as facade pattern to access an incoming
   * CS101_ASDU packet via object-oriented methods
   * @param packet internal incoming message
   * @param app_layer_parameters connection parameters
   * @param station_time time settings of the addressed station, used to
   * decode time tags (defaults: UTC)
   * @throws std::invalid_argument if information value is incompatible with
   * information type
   */
  [[nodiscard]] static std::shared_ptr<IncomingMessage>
  create(CS101_ASDU packet, CS101_AppLayerParameters app_layer_parameters,
         const Object::StationTime &station_time = {}) {
    // Not using std::make_shared because the constructor is private.
    return std::shared_ptr<IncomingMessage>(
        new IncomingMessage(packet, app_layer_parameters, station_time));
  }

  /**
   * @brief free extracted information object and ASDU
   */
  ~IncomingMessage() override;

  /**
   * @brief Getter for internal ASDU packet
   * @return ASDU packet
   */
  CS101_ASDU getAsdu() const;

  /**
   * @brief Getter for raw bytes
   * @return bytes
   */
  unsigned char *getRawBytes() const;

  /**
   * @brief Getter for raw bytes text explanation
   * @return string
   */
  std::string getRawMessageString() const;

  /**
   * @brief Get the number of information objects inside this message
   * @return count
   */
  std::uint_fast8_t getNumberOfObjects() const;

  /**
   * @brief Extract the first information object contained in this message
   */
  void first();

  /**
   * @brief Extract the next information object contained in this message
   * @return information on operation success: is a new information object
   * extracted and available
   */
  bool next();

  /**
   * @brief Create an independent copy positioned at the same information
   * object
   * @details Python callbacks receive a snapshot instead of the message that
   * is being iterated internally, so moving the cursor via first() or next()
   * from Python cannot disturb (or endlessly restart) the internal loop.
   * @return new message with its own ASDU copy and cursor
   */
  [[nodiscard]] std::shared_ptr<IncomingMessage> snapshot() const;

  /**
   * @brief test if the cause of transmission is compatible with information
   * type
   * @return if cause is valid
   * @throws std::invalid_argument if the feature is not yet implemented for
   * that information type
   */
  bool isValidCauseOfTransmission() const;

  /**
   * @brief test if the message is a command and requires a confirmation (ACK)
   */
  bool requireConfirmation() const;

  /**
   * @brief test if the message is a command and requires a confirmation (ACK)
   */
  bool isSelectCommand() const;

  std::string toString() const;

  /// @brief sends a mirror of the message with another cause to its sender
  using Responder = std::function<bool(const IncomingMessage &,
                                       CS101_CauseOfTransmission, bool)>;

  /**
   * @brief remember who sent the message and how to answer (V3 plan I8); set
   * by the server before the message is shared
   */
  void setSender(std::shared_ptr<Remote::Peer> sender, Responder respond);

  /**
   * @brief the connection the message was received from
   * @return peer, null on a client
   */
  std::shared_ptr<Remote::Peer> getPeer() const;

  /**
   * @brief answer a received command with its confirmation: ACT_CON for an
   * activation, DEACT_CON for a deactivation
   * @param negative P/N bit of the confirmation
   * @return if the confirmation was queued for the sender
   * @throws std::invalid_argument if the message was not received by a server
   * or its cause is neither activation nor deactivation
   */
  bool confirm(bool negative) const;

  /**
   * @brief end a received activation with its termination (ACT_TERM)
   * @return if the termination was queued for the sender
   * @throws std::invalid_argument if the message was not received by a server
   * or its cause is not activation
   */
  bool terminate() const;

private:
  /**
   * @brief Create an IncomingMessage as facade pattern to access an incoming
   * CS101_ASDU packet via object oriented methods
   * @param packet internal incoming message
   * @param app_layer_parameters connection parameters
   * @param station_time time settings used to decode time tags
   * @throws std::invalid_argument if information value is incompatible with
   * information type
   */
  explicit IncomingMessage(CS101_ASDU packet,
                           CS101_AppLayerParameters app_layer_parameters,
                           const Object::StationTime &station_time);

  /**
   * @brief move the cursor to the given information object position
   * @param pos position, an invalid position marks the cursor as invalid
   */
  void seek(std::uint_fast8_t pos);

  /// @brief IEC60870-5-104 asdu struct
  CS101_ASDU asdu;

  /// @brief the connection the message came from (server side only)
  std::shared_ptr<Remote::Peer> peer{};

  /// @brief how to answer the sender (server side only)
  Responder responder{};

  /// @brief private copy of the application layer parameters, referenced by
  /// the cloned asdu (must not point into the owner)
  sCS101_AppLayerParameters parameters{};

  /// @brief time settings of the addressed station, set before decoding
  Object::StationTime stationTime{};

  ///< @brief MUTEX Lock to change extracted information object position
  mutable Module::GilAwareMutex position_mutex{
      "IncomingMessage::position_mutex"};

  /// @brief currently extracted information object position starting from zero
  std::atomic_uint_fast8_t position{0};

  /// @brief state that describes if position got resetted to first
  std::atomic_bool positionReset{true};

  /// @brief state that describes if current position is a valid position
  /// (0<=positon<number of information objects)
  std::atomic_bool positionValid{false};

  /// @brief number of available information objects inside this message
  std::atomic_uint_fast8_t numberOfObjects{0};

  /**
   * @brief extract meta data from this message: commonAddress,
   * originatorAddress, message identifier and mode, ...
   * @throws std::invalid_argument if information value is incompatible with
   * information type
   */
  void extractMetaData();

  /**
   * @brief extract values of an information object at the current position
   */
  void extractInformation();
};
} // namespace Message
} // namespace Remote

#endif // C104_REMOTE_MESSAGE_INCOMINGMESSAGE_H
