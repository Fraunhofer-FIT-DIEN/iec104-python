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
 * @file IncomingMessagePy.cpp
 * @brief python bindings of IncomingMessage
 *
 * @package iec104-python
 * @namespace
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "bindings.h"

using namespace pybind11::literals;

/**
 * @brief Retrieves the raw byte data from an IncomingMessage as a Python bytes
 * object.
 *
 * This function accesses the raw byte data from the given IncomingMessage
 * object, calculates the size of the message including the header, and returns
 * the data encapsulated in a Python-compatible bytes object.
 *
 * @param message Pointer to an IncomingMessage object that contains the raw
 * byte data to retrieve.
 * @return py::bytes A Python bytes object containing the raw byte data from the
 * message.
 */
py::bytes
IncomingMessage_getRawBytes(const Remote::Message::IncomingMessage *message) {
  auto msg = message->getRawBytes();
  const auto msgSize = static_cast<size_t>(2 + msg[1]);

  py::bytes result{reinterpret_cast<const char *>(msg), msgSize};
  delete[] msg;
  return result;
}

void init_incoming_message(py::module_ &m) {
  py::class_<Remote::Message::IncomingMessage,
             std::shared_ptr<Remote::Message::IncomingMessage>>(
      m, "IncomingMessage",
      "This class represents incoming messages and provides access to "
      "structured properties interpreted from incoming messages")
      .def_property_readonly(
          "type", &Remote::Message::IncomingMessage::getType,
          "c104.Type: IEC60870 message type identifier (read-only)",
          py::return_value_policy::copy)
      .def_property_readonly(
          "common_address", &Remote::Message::IncomingMessage::getCommonAddress,
          "int: common address (1-65534) (read-only)",
          py::return_value_policy::copy)
      .def_property_readonly(
          "originator_address",
          &Remote::Message::IncomingMessage::getOriginatorAddress,
          "int: originator address (0-255) (read-only)",
          py::return_value_policy::copy)
      .def_property_readonly(
          "io_address", &Remote::Message::IncomingMessage::getIOA,
          "int: information object address (0-16777215) (read-only)",
          py::return_value_policy::copy)
      .def_property_readonly(
          "cot", &Remote::Message::IncomingMessage::getCauseOfTransmission,
          "c104.Cot: cause of transmission (read-only)",
          py::return_value_policy::copy)
      .def_property_readonly("info", &Remote::Message::IncomingMessage::getInfo,
                             "c104.Information: value (read-only)")
      .def_property_readonly("is_test",
                             &Remote::Message::IncomingMessage::isTest,
                             "bool: test if the test flag is set (read-only)")
      .def_property_readonly(
          "is_sequence", &Remote::Message::IncomingMessage::isSequence,
          "bool: test if the sequence flag is set (read-only)")
      .def_property_readonly(
          "is_negative", &Remote::Message::IncomingMessage::isNegative,
          "bool: test if the negative flag is set (read-only)")
      .def_property_readonly(
          "raw", &IncomingMessage_getRawBytes,
          "bytes: the message as APDU: start octet, length, "
          "control field filled with zeros, ASDU (read-only)",
          py::return_value_policy::take_ownership)
      .def_property_readonly(
          "raw_explain", &Remote::Message::IncomingMessage::getRawMessageString,
          "str: ASDU message bytes explained (read-only)",
          py::return_value_policy::copy)
      .def_property_readonly(
          "number_of_object",
          &Remote::Message::IncomingMessage::getNumberOfObjects,
          "int: represents the number of information objects (read-only) "
          "(deprecated, use "
          "``number_of_objects`` instead)",
          py::return_value_policy::copy)
      .def_property_readonly(
          "number_of_objects",
          &Remote::Message::IncomingMessage::getNumberOfObjects,
          "int: represents the number of information objects contained in this "
          "message (read-only)",
          py::return_value_policy::copy)
      .def_property_readonly(
          "is_select_command",
          &Remote::Message::IncomingMessage::isSelectCommand,
          "bool: test if the message is a point command and has "
          "the select flag set (read-only)",
          py::return_value_policy::copy)
      .def_property_readonly(
          "peer", &Remote::Message::IncomingMessage::getPeer,
          "c104.Peer | None: the connection a server received the message "
          "from, None on a client (read-only)")
      .def(
          "confirm", &Remote::Message::IncomingMessage::confirm,
          R"def(confirm(self: c104.IncomingMessage, negative: bool = False) -> bool

answer a command with its confirmation, sent to the sender of the command only

For a command whose **Point.on_receive** returned ``c104.ResponseState.NONE``: the server sent no confirmation, the
application sends it now or later, from any thread. The confirmation mirrors the command (type, addresses,
originator address, test flag, information) with cause ACTIVATION_CON, or DEACTIVATION_CON for a deactivation.

Parameters
----------
negative: bool
    confirm negatively (P/N bit): the command is refused

Returns
-------
bool
    True if the confirmation was queued; False if the server is not running or the sender is no longer connected

Raises
------
ValueError
    the message was not received by a server, or its cause is neither ACTIVATION nor DEACTIVATION

Example
-------
>>> def on_command(point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage) -> c104.ResponseState:
>>>     pending.put(message)  # answered by a worker thread: message.confirm(), then message.terminate()
>>>     return c104.ResponseState.NONE
)def",
          "negative"_a = false)
      .def("terminate", &Remote::Message::IncomingMessage::terminate,
           R"def(terminate(self: c104.IncomingMessage) -> bool

end a command with its activation termination (ACT_TERM), sent to the sender of the command only

Sent by the application after a positive **confirm()** and after the return information, if the command procedure
of the type ends with a termination.

Returns
-------
bool
    True if the termination was queued; False if the server is not running or the sender is no longer connected

Raises
------
ValueError
    the message was not received by a server, or its cause is not ACTIVATION

Example
-------
>>> if message.confirm():
>>>     message.terminate()
)def")
      .def("first", &Remote::Message::IncomingMessage::first,
           R"def(first(self: c104.IncomingMessage) -> None

reset message information element pointer to first position

Returns
-------
None
)def")
      .def("next", &Remote::Message::IncomingMessage::next,
           R"def(next(self: c104.IncomingMessage) -> bool

move message information element pointer to next position, starting by first one

Returns
-------
bool
    True, if another information element exists, otherwise False

Messages passed to callbacks are independent copies: moving their element pointer does not affect message processing.
)def")
      .def("__repr__", &Remote::Message::IncomingMessage::toString);
}
