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
 * @file OutgoingMessage.cpp
 * @brief abstract base class for outgoing ASDU messages
 *
 * @package iec104-python
 * @namespace Remote::Message
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "OutgoingMessage.h"

#include "object/DataPoint.h"
#include "object/Station.h"
#include "transformer/Information.h"
#include "transformer/Type.h"

using namespace Remote::Message;

OutgoingMessage::OutgoingMessage() : IMessageInterface() {
  DEBUG_PRINT(Debug::Message,
              "Created (outgoing) at " +
                  std::to_string(reinterpret_cast<std::uintptr_t>(this)));
}

OutgoingMessage::OutgoingMessage(
    const std::shared_ptr<Object::DataPoint> &point, const bool select,
    const std::optional<bool> timestamp)
    : IMessageInterface() {
  if (!point)
    throw std::invalid_argument("Cannot create OutgoingMessage without point");

  io = nullptr;

  causeOfTransmission = CS101_COT_UNKNOWN_COT;

  auto _station = point->getStation();
  if (!_station) {
    throw std::invalid_argument("Cannot get station from point");
  }

  commonAddress = _station->getCommonAddress();
  stationTime = _station->getTimeSettings();

  // updated locally processed timestamp before transmission
  point->setProcessedAt(std::chrono::system_clock::now());

  // encode from a private snapshot: Python may assign the point's value while
  // a lib60870 or run thread encodes it, value, quality and timestamps must
  // come from one consistent state (clone() copies under the info mutex)
  if (auto const current = point->getInfo()) {
    info = current->clone();
  }

  informationObjectAddress = point->getInformationObjectAddress();

  // the type follows the information class and the time tag of this
  // transmission (V3 plan DEC-7)
  type = Transformer::asType(*info, timestamp.value_or(point->isTimestamped()));

  // monitoring direction reports spontaneously, control direction activates
  causeOfTransmission =
      (type < C_SC_NA_1) ? CS101_COT_SPONTANEOUS : CS101_COT_ACTIVATION;
  io = Transformer::asInformationObject(info, informationObjectAddress, type,
                                        stationTime, select);
  DEBUG_PRINT(Debug::Message,
              "Created (outgoing) at " +
                  std::to_string(reinterpret_cast<std::uintptr_t>(this)));
}

OutgoingMessage::~OutgoingMessage() {
  if (io) {
    InformationObject_destroy(io);
  }
  DEBUG_PRINT(Debug::Message,
              "Removed (outgoing) at " +
                  std::to_string(reinterpret_cast<std::uintptr_t>(this)));
}

void OutgoingMessage::setOriginatorAddress(const std::uint_fast8_t address) {
  originatorAddress = address;
}

void OutgoingMessage::setCauseOfTransmission(
    const CS101_CauseOfTransmission cause) {
  std::lock_guard<Module::GilAwareMutex> const lock(access_mutex);

  causeOfTransmission = cause;
}
