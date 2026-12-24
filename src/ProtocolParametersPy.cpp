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
 * @file ProtocolParametersPy.cpp
 * @brief python bindings of ProtocolParameters
 *
 * @package iec104-python
 * @namespace
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "bindings.h"

using namespace pybind11::literals;

void init_protocol_parameters(py::module_ &m) {
  py::class_<ProtocolParameters, std::shared_ptr<ProtocolParameters>>(
      m, "ProtocolParameters",
      "This class is used to configure protocol parameters for server and "
      "client. Values are validated against the IEC 60870-5-104 ranges and "
      "can only be modified while the owning server is stopped or the owning "
      "connection is closed: a value outside its range raises ValueError, a "
      "change while running raises RuntimeError.")
      .def_property(
          "send_window_size", &ProtocolParameters::getSendWindowSize,
          &ProtocolParameters::setSendWindowSize,
          "int: threshold of unconfirmed outgoing messages, before waiting "
          "for acknowledgments (property name: k), range 1..32767 and not "
          "smaller than receive_window_size, default 12; on a connection it "
          "can "
          "be changed only before the first connect")
      .def_property(
          "receive_window_size", &ProtocolParameters::getReceiveWindowSize,
          &ProtocolParameters::setReceiveWindowSize,
          "int: threshold of unconfirmed incoming messages to send "
          "acknowledgments (property name: w), range 1..32767 and not larger "
          "than send_window_size, default 8; IEC 60870-5-104 recommends at "
          "most two thirds of send_window_size")
      .def_property("connection_timeout",
                    &ProtocolParameters::getConnectionTimeout,
                    &ProtocolParameters::setConnectionTimeout,
                    "int: socket connection timeout (seconds) (property name: "
                    "t0), range 1..255, default 30")
      .def_property("message_timeout", &ProtocolParameters::getMessageTimeout,
                    &ProtocolParameters::setMessageTimeout,
                    "int: timeout for sent messages to be acknowledged by "
                    "counterparty (seconds) (property name: t1), range 1..255, "
                    "larger than confirm_interval, default 15")
      .def_property("confirm_interval", &ProtocolParameters::getConfirmInterval,
                    &ProtocolParameters::setConfirmInterval,
                    "int: maximum interval to acknowledge received messages "
                    "(seconds) (property name: t2), range 1..255, smaller than "
                    "message_timeout, default 10")
      .def_property(
          "keep_alive_interval", &ProtocolParameters::getKeepAliveInterval,
          &ProtocolParameters::setKeepAliveInterval,
          "int: maximum interval without communication, send test frame "
          "messages to prove liveness (seconds) (property name: t3), range "
          "1..172800, default 20")
      .def("__str__", &ProtocolParameters::toString)
      .def("__repr__", &ProtocolParameters::toRepr);
}
