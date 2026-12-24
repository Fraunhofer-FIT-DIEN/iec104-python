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
 * @file DataPointPy.cpp
 * @brief python bindings of Point
 *
 * @package iec104-python
 * @namespace
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "bindings.h"

using namespace pybind11::literals;

void init_data_point(py::module_ &m) {
  py::class_<Object::DataPoint, std::shared_ptr<Object::DataPoint>>(
      m, "Point",
      "This class represents command and measurement data point of a station "
      "and provides access to structured properties of points")
      .def_property_readonly(
          "station", &Object::DataPoint::getStation,
          "c104.Station | None : parent Station object (read-only)")
      .def_property_readonly("io_address",
                             &Object::DataPoint::getInformationObjectAddress,
                             "int : information object address (read-only)")
      .def_property_readonly(
          "type",
          [](const Object::DataPoint &self)
              -> std::optional<IEC60870_5_TypeID> {
            if (!self.hasInfo()) {
              return std::nullopt;
            }
            return self.getType();
          },
          "c104.Type | None : IEC60870 type identifier of the point's "
          "information class, in the form with time tag if ``timestamped`` is "
          "True, else without; None for a magic point without information "
          "(read-only)")
      .def_property_readonly(
          "is_magic", &Object::DataPoint::isMagic,
          "bool : the information class of this point is not fixed, see "
          "``c104.Station.add_magic_point`` (read-only)")
      .def_property(
          "groups",
          [](Object::DataPoint &self) {
            const auto groups = self.getGroups();
            py::tuple result(groups.size());
            for (std::size_t i = 0; i < groups.size(); ++i) {
              result[i] = py::int_(groups[i]);
            }
            return result;
          },
          [](Object::DataPoint &self, const std::vector<int> &groups) {
            self.setGroups(groups);
          },
          "tuple[int, ...] : interrogation groups 1..16 (states, measured "
          "values and parameters of measured values) or counter interrogation "
          "groups 1..4 (counters) of this "
          "server-sided point, ascending; assign a list or tuple of int. "
          "Raises "
          "ValueError for other points or groups out of range.")
      .def_property(
          "interrogation_enabled", &Object::DataPoint::isInterrogationEnabled,
          &Object::DataPoint::setInterrogationEnabled,
          "bool : include the point in interrogation responses (default True). "
          "Objects that are only transmitted periodically need not be part of "
          "them (IEC 60870-5-101 7.4.5).")
      .def_property_readonly(
          "periodic_transmission", &Object::DataPoint::isPeriodicTransmission,
          "bool : the periodic transmission (report_ms) of this server-sided "
          "point is activated, default True. A client deactivates or activates "
          "it with Point.set_periodic_transmission() (P_AC_NA_1, IEC "
          "60870-5-101 7.4.9) if Server.on_parameter_activation accepts it. "
          "Raises ValueError for client-sided points.")
      .def_property(
          "spontaneous_on_change", &Object::DataPoint::isSpontaneousOnChange,
          &Object::DataPoint::setSpontaneousOnChange,
          "bool : assigning a different value or quality (Point.value, "
          "Point.quality, Point.info) sends this server-sided state or "
          "measured value point with cause SPONTANEOUS (default False). A "
          "measured value with parameter points (related_io_address = this "
          "point) is sent only when the change since its last spontaneous "
          "transmission reaches the THRESHOLD parameter or the value crosses a "
          "LOW_LIMIT or HIGH_LIMIT parameter (IEC 60870-5-101 7.2.6.24); a "
          "quality change is always sent. Raises ValueError for other points.")
      .def_property(
          "double_transmission", &Object::DataPoint::isDoubleTransmission,
          &Object::DataPoint::setDoubleTransmission,
          "bool : every spontaneous transmission of this server-sided point is "
          "sent twice, first without and then with time tag (double "
          "transmission, IEC 60870-5-104 9.6), default False. Raises "
          "ValueError for points other than single, double and step position "
          "information, bitstrings and the measured values that exist with and "
          "without time tag.")
      .def_property(
          "transmit_on_freeze", &Object::DataPoint::isTransmitOnFreeze,
          &Object::DataPoint::setTransmitOnFreeze,
          "bool : transmit the frozen reading with cause SPONTANEOUS after "
          "every freeze, local (Point.freeze) or by counter interrogation "
          "command (default False, IEC 60870-5-101 7.4.8 modes A and D). The "
          "time tag follows ``timestamped`` and is the time of the freeze. "
          "Raises ValueError for points other than server-sided counters.")
      .def_property(
          "timestamped", &Object::DataPoint::isTimestamped,
          &Object::DataPoint::setTimestamped,
          "bool : transmit with time tag (CP56Time2a) unless a transmission "
          "says otherwise. Periodic and background transmissions and "
          "responses to a station or group interrogation never carry one, "
          "responses to a counter interrogation follow this setting. Raises "
          "ValueError if the "
          "information class has no such form, e.g. "
          "c104.StatusWithChangeDetection "
          "with time tag.")
      .def_property("related_io_address",
                    &Object::DataPoint::getRelatedInformationObjectAddress,
                    &Object::DataPoint::setRelatedInformationObjectAddress,
                    "int | None : io_address of a related monitoring "
                    "point or None. Raises ValueError for a client-sided or "
                    "magic point and for an address above 16777215.")
      .def_property(
          "related_io_autoreturn",
          &Object::DataPoint::getRelatedInformationObjectAutoReturn,
          &Object::DataPoint::setRelatedInformationObjectAutoReturn,
          "bool: automatic transmission of return info remote messages for "
          "related point on incoming client command (only for control "
          "points). The related point is sent with RETURN_INFO_REMOTE if it is "
          "a single, double or step position point, else with SPONTANEOUS (IEC "
          "60870-5-104 clause 9).")
      .def_property("command_mode", &Object::DataPoint::getCommandMode,
                    &Object::DataPoint::setCommandMode,
                    "c104.CommandMode : command transmission mode (direct or "
                    "select-and-execute). Raises ValueError if "
                    "SELECT_AND_EXECUTE is set for a point that is no command, "
                    "for a bitstring command or a magic point.",
                    py::return_value_policy::copy)
      .def_property_readonly("selected_by",
                             &Object::DataPoint::getSelectedByOriginatorAddress,
                             "int | None : originator address (0-255) or None")
      .def_property(
          "report_ms", &Object::DataPoint::getReportInterval_ms,
          &Object::DataPoint::setReportInterval_ms,
          "int : interval in milliseconds between periodic "
          "transmission, 0 = no periodic transmission. Measured values are "
          "sent with PERIODIC, states with BACKGROUND_SCAN and counters with "
          "SPONTANEOUS (IEC 60870-5-104 clause 9). Raises ValueError if the "
          "value is no multiple of tick_rate_ms of the server, and for a point "
          "that is client-sided, magic or no state, measured value or counter.")
      .def_property_readonly("timer_ms",
                             &Object::DataPoint::getTimerInterval_ms,
                             "int : interval in milliseconds between timer "
                             "callbacks, 0 = no timer callback")
      .def_property(
          "info",
          [](const Object::DataPoint &self)
              -> std::shared_ptr<Object::Information> {
            if (!self.hasInfo()) {
              return nullptr;
            }
            return self.getInfo();
          },
          &Object::DataPoint::setInfo,
          "c104.Information | None : current information; assigning "
          "requires the information class of the point, a magic point "
          "accepts every class and is None before the first assignment",
          py::return_value_policy::automatic)
      .def_property(
          "value", &Object::DataPoint::getValue, &Object::DataPoint::setValue,
          "typing.Union[None, bool, c104.Double, c104.Step, c104.Int7, "
          "c104.Int16, int, c104.Byte32, c104.NormalizedFloat, float, "
          "c104.EventState, c104.StartEvents, c104.OutputCircuits, "
          "c104.PackedSingle] : the primary information value (this is just a "
          "shortcut to "
          "point.info.value)",
          py::return_value_policy::copy)
      .def_property(
          "quality", &Object::DataPoint::getQuality,
          &Object::DataPoint::setQuality,
          "typing.Union[None, c104.Quality, c104.BinaryCounterQuality] : "
          "the primary quality value (this is just a shortcut to "
          "point.info.quality)",
          py::return_value_policy::copy)
      .def_property_readonly(
          "processed_at",
          [](const Object::DataPoint &self) {
            return self.getInfo()->getProcessedAtDateTime();
          },
          "c104.DateTime : timestamp of last local information processing "
          "(read-only)",
          py::return_value_policy::copy)
      .def_property_readonly(
          "recorded_at",
          [](const Object::DataPoint &self) {
            return self.getInfo()->getRecordedAtDateTime();
          },
          "c104.DateTime | None : timestamp transported with the value itself "
          "including its time quality flags, or None (read-only)",
          py::return_value_policy::copy)
      .def(
          "on_receive", &Object::DataPoint::setOnReceiveCallback,
          R"def(on_receive(self: c104.Point, callable: collections.abc.Callable[[c104.Point, c104.Information, c104.IncomingMessage], c104.ResponseState]) -> None

set python callback that will be executed on every incoming message
this can be either a command or a monitoring message

Parameters
----------
callable: collections.abc.Callable[[c104.Point, c104.Information, c104.IncomingMessage], c104.ResponseState]
    callback function reference

Returns
-------
None

Raises
------
ValueError
    callable signature does not match exactly

**Callable signature**

Callable Parameters
-------------------
point: c104.Point
    point instance
previous_info: c104.Information
    Information object containing the state of the point before the command took effect
message: c104.IncomingMessage
    new command message

Callable Returns
----------------
c104.ResponseState
    send command SUCCESS or FAILURE response

If the callable returns FAILURE, raises an exception or returns an invalid value, the previous information is restored in the point afterwards and the callable stays registered.
SUCCESS and NONE keep the received value. Exceptions are passed to **sys.unraisablehook** with the callable as object.

A magic point (**Station.add_magic_point**) takes the information of every command it receives. On a server it confirms in the type of the request and, after a positive execute, sends the commanded state in the matching monitoring type at the same address: with cause RETURN_INFO_REMOTE for single, double and step position, else SPONTANEOUS. A select is confirmed without keeping a selection. On a client it takes every monitoring type and every parameter of measured values that arrives at its address, also the return information of a command it sent itself. **previous_info** is None while the point had no information.

The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
**Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
**Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
thread after the call returned.

Example
-------
>>> def on_setpoint_command(point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage) -> c104.ResponseState:
>>>     print("SV] {0} SETPOINT COMMAND on IOA: {1}, new: {2}, prev: {3}, cot: {4}, quality: {5}".format(point.type, point.io_address, point.value, previous_info, message.cot, point.quality))
>>>     if point.related_io_address:
>>>         print("SV] -> RELATED IO ADDRESS: {}".format(point.related_io_address))
>>>         related_point = sv_station_2.get_point(point.related_io_address)
>>>         if related_point:
>>>             print("SV] -> RELATED POINT VALUE UPDATE")
>>>             related_point.value = point.value
>>>         else:
>>>             print("SV] -> RELATED POINT NOT FOUND!")
>>>     return c104.ResponseState.SUCCESS
>>>
>>> sv_measurement_point = sv_station_2.add_point(io_address=11, info=c104.ShortInfo(0.0), report_ms=1000)
>>> sv_measurement_point.value = 12.34
>>> sv_command_point = sv_station_2.add_point(io_address=12, info=c104.ShortCmd(0.0), related_io_address=sv_measurement_point.io_address, related_io_autoreturn=True, command_mode=c104.CommandMode.SELECT_AND_EXECUTE)
>>> sv_command_point.on_receive(callable=on_setpoint_command)
)def",
          "callable"_a)
      .def(
          "on_before_read", &Object::DataPoint::setOnBeforeReadCallback,
          R"def(on_before_read(self: c104.Point, callable: collections.abc.Callable[[c104.Point], None]) -> None

set python callback that will be called right before the point is sent as answer to an interrogation, a counter interrogation
or a read command, or in a batch, to support polling

Parameters
----------
callable: collections.abc.Callable[[c104.Point], None]
    callback function reference

Returns
-------
None

Raises
------
ValueError
    callable signature does not match exactly, or the point is client-sided

**Callable signature**

Callable Parameters
-------------------
point: c104.Point
    point instance

Callable Returns
----------------
None

The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
**Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
**Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
thread after the call returned.

Example
-------
>>> def on_before_read_steppoint(point: c104.Point) -> None:
>>>     print("SV] {0} READ COMMAND on IOA: {1}".format(point.type, point.io_address))
>>>     point.value = random.randint(-64,63)  # import random
>>>
>>> step_point = sv_station_2.add_point(io_address=31, info=c104.StepInfo(c104.Int7(0)), timestamped=True, report_ms=2000)
>>> step_point.on_before_read(callable=on_before_read_steppoint)
)def",
          "callable"_a)
      .def(
          "on_before_auto_transmit",
          &Object::DataPoint::setOnBeforeAutoTransmitCallback,
          R"def(on_before_auto_transmit(self: c104.Point, callable: collections.abc.Callable[[c104.Point], None]) -> None

set python callback that will be called right before a periodic report (report_ms) or a background scan of the point

Parameters
----------
callable: collections.abc.Callable[[c104.Point], None]
    callback function reference

Returns
-------
None

Raises
------
ValueError
    callable signature does not match exactly, or the point is client-sided

**Callable signature**

Callable Parameters
-------------------
point: c104.Point
    point instance

Callable Returns
----------------
None

Warning
-------
The difference between **on_before_read** and **on_before_auto_transmit** is the calling context.
**on_before_read** is called when a client sends a command to report a point (interrogation or read).
**on_before_auto_transmit** is called when the server reports a measured value interval-based.

Note
----
Interval-based (``report_ms``-driven) dispatch only happens while the server has at least one active
client connection. With no connected client the periodic timers do not fire and this callback is not
called until a client is connected again.

The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
**Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
**Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
thread after the call returned.

Example
-------
>>> def on_before_auto_transmit_step(point: c104.Point) -> None:
>>>     print("SV] {0} PERIODIC TRANSMIT on IOA: {1}".format(point.type, point.io_address))
>>>     point.value = c104.Int7(random.randint(-64,63))  # import random
>>>
>>> step_point = sv_station_2.add_point(io_address=31, info=c104.StepInfo(c104.Int7(0)), timestamped=True, report_ms=2000)
>>> step_point.on_before_auto_transmit(callable=on_before_auto_transmit_step)
)def",
          "callable"_a)
      .def(
          "on_timer", &Object::DataPoint::setOnTimerCallback,
          R"def(on_timer(self: c104.Point, callable: collections.abc.Callable[[c104.Point], None], interval_ms: int) -> None

set python callback that will be called in a fixed delay (timer_ms)

Parameters
----------
callable: collections.abc.Callable[[c104.Point], None]
    callback function reference
interval_ms: int
    interval between two callback executions in milliseconds, a positive multiple of tick_rate_ms of the server or client

Returns
-------
None

Raises
------
ValueError
    callable signature does not match exactly, or interval_ms is not a positive multiple of tick_rate_ms

**Callable signature**

Callable Parameters
-------------------
point: c104.Point
    point instance

Callable Returns
----------------
None

Note
----
The timer callback only fires while the server has at least one active client connection. With no
connected client the periodic timer is not dispatched and this callback is not called until a client
is connected again.

The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
**Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
**Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
thread after the call returned.

Example
-------
>>> def on_timer(point: c104.Point) -> None:
>>>     print("SV] {0} TIMER on IOA: {1}".format(point.type, point.io_address))
>>>     point.value = random.uniform(-1.0, 1.0)  # import random
>>>
>>> nv_point = sv_station_2.add_point(io_address=31, info=c104.NormalizedInfo(c104.NormalizedFloat(0.0)), timestamped=True)
>>> nv_point.on_timer(callable=on_timer, interval_ms=1000)
)def",
          "callable"_a, "interval_ms"_a)
      .def("read", &Object::DataPoint::read,
           R"def(read(self: c104.Point) -> bool

send read command

Returns
-------
bool
    True if the command was successfully accepted by the server, otherwise False

Raises
------
ValueError
    parent station or connection reference is invalid or called from remote terminal unit (server) context
RuntimeError
    called in a callback, which blocks the thread that called it until the response; call it from another thread
RuntimeError
    the same command is waiting for its response in another thread

Example
-------
>>> if cl_step_point.read():
>>>     print("read command successful")
)def",
           py::return_value_policy::copy)
      .def(
          "transmit", &Object::DataPoint::transmit,
          R"def(transmit(self: c104.Point, cause: c104.Cot, originator: int = 0, timestamp: bool | None = None, strict: bool = True, test: bool = False) -> bool

**Server-side point**
report a measurement value to connected clients

**Client-side point**
send the command point to the server

Parameters
----------
cause: c104.Cot
    cause of the transmission
originator: int
    server context: originator address written into the message, which still goes to every client; client context: an originator address other than 0 replaces that of the connection for this command
timestamp: bool, optional
    send with (True) or without (False) time tag, None follows ``timestamped``. Causes PERIODIC, BACKGROUND_SCAN and the interrogation causes never carry a time tag (IEC 60870-5-104 clause 9).
strict: bool
    reject a cause that the type does not allow (IEC 60870-5-104 clause 9); commands of a client allow ACTIVATION and DEACTIVATION only. False only for test tools.
test: bool
    server only: set the test bit (T), the data was generated during a test and must not affect the process (IEC 60870-5-101 7.2.3)

Raises
------
ValueError
    parent station, server or connection reference is invalid
ValueError
    timestamp is True for a cause that forbids a time tag, or the information class has no form with time tag
ValueError
    strict is True and the cause is not allowed for the type
ValueError
    test is True for a client-sided point (a server refuses commands with the test bit)
RuntimeError
    called in a callback, which blocks the thread that called it until the response; call it from another thread
ValueError
    the point is a magic point without information
RuntimeError
    the same command is waiting for its response in another thread

Returns
-------
bool
    True if the command was successfully send (server-side) or accepted by the server (client-side), otherwise False

Example
-------
>>> sv_measurement_point.transmit(cause=c104.Cot.SPONTANEOUS)
>>> sv_measurement_point.transmit(cause=c104.Cot.SPONTANEOUS, timestamp=True)
>>> cl_single_command_point.transmit(cause=c104.Cot.ACTIVATION)
)def",
          "cause"_a, "originator"_a = 0, "timestamp"_a = std::nullopt,
          "strict"_a = true, "test"_a = false, py::return_value_policy::copy)
      .def(
          "set_periodic_transmission",
          &Object::DataPoint::setPeriodicTransmission,
          R"def(set_periodic_transmission(self: c104.Point, enabled: bool, wait_for_response: bool = True) -> bool

activate or deactivate the periodic transmission (report_ms) of a state, measured value or counter point (IEC 60870-5-101 7.4.9, P_AC_NA_1 with QPA 3)

A client-sided point sends the parameter activation with cause ACTIVATION or DEACTIVATION to the server. A server-sided point switches its own periodic transmission for all clients.

Parameters
----------
enabled: bool
    True activates, False deactivates the periodic transmission
wait_for_response: bool
    client only: wait for the confirmation (ACT_CON or DEACT_CON)

Returns
-------
bool
    True if the server confirmed positively (client) or the transmission was switched (server)

Raises
------
ValueError
    the point is no state, measured value or counter point, or the connection reference is invalid
RuntimeError
    wait_for_response is True in a callback, or the same command is waiting for its response in another thread

Example
-------
>>> cl_measurement_point.set_periodic_transmission(enabled=False)
)def",
          "enabled"_a, "wait_for_response"_a = true)
      .def("cancel_selection", &Object::DataPoint::cancelSelection,
           R"def(cancel_selection(self: c104.Point) -> bool

cancel the selection of a client command point in SELECT_AND_EXECUTE mode: send the command with cause DEACTIVATION and wait for the DEACTIVATION_CON (IEC 60870-5-101 7.4.7)

A server answers positively only if this connection holds a valid selection of the point; the selected command can then no longer be executed.

Returns
-------
bool
    True if the server confirmed the cancel positively, False otherwise (no selection, foreign or expired selection, timeout)

Raises
------
ValueError
    the point is server-sided, no command point, not in SELECT_AND_EXECUTE mode, or the connection reference is invalid
RuntimeError
    called in a callback, which blocks the thread that called it until the response; call it from another thread
RuntimeError
    the same command is waiting for its response in another thread

Example
-------
>>> cl_single_command_point.cancel_selection()
)def",
           py::return_value_policy::copy)
      .def("freeze", &Object::DataPoint::freeze,
           R"def(freeze(self: c104.Point, reset: bool = False) -> None

freeze a server-sided counter point locally: copy the running value to the frozen reading, which is transmitted from now on in counter interrogation responses and reports (IEC 60870-5-101 7.4.8)

The sequence number is incremented, carry and adjusted flags are computed since the previous freeze. With ``transmit_on_freeze`` the frozen reading is sent to all clients with cause SPONTANEOUS (mode A), otherwise clients read it by counter interrogation (mode B).

Parameters
----------
reset: bool
    set the running value to 0 after the freeze

Raises
------
ValueError
    the point is no server-sided counter

Example
-------
>>> sv_counter_point.transmit_on_freeze = True
>>> sv_counter_point.freeze(reset=True)
)def",
           "reset"_a = false)
      .def("__repr__", &Object::DataPoint::toString);
}
