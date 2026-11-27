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
 * @file ServerPy.cpp
 * @brief python bindings of Server
 *
 * @package iec104-python
 * @namespace
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "bindings.h"
#include "module/Tuple.h"

using namespace pybind11::literals;

void init_server(py::module_ &m) {
  py::class_<Server, std::shared_ptr<Server>>(
      m, "Server",
      "This class represents a local server and provides access to meta "
      "information and containing stations")
      .def(
          py::init(&Server::create),
          R"def(__init__(self: c104.Server, ip: str = "0.0.0.0", port: int = 2404, tick_rate_ms: int = 100, select_timeout_ms = 10000, max_connections: int = 0, transport_security: c104.TransportSecurity = None) -> None

create a c104 communication server

Parameters
----------
ip: str
    listening server ip address
port:int
    listening server port
tick_rate_ms: int
    server thread update interval
select_timeout_ms: int
    execution for points in SELECT_AND_EXECUTE mode must arrive within this interval to succeed
max_connections: int
    maximum number of clients allowed to connect
transport_security: c104.TransportSecurity, optional
    TLS configuration object

Example
-------
>>> my_server = c104.Server(ip="0.0.0.0", port=2404, tick_rate_ms=100, select_timeout_ms=10000, max_connections=0)
)def",
          "ip"_a = "0.0.0.0", "port"_a = IEC_60870_5_104_DEFAULT_PORT,
          "tick_rate_ms"_a = 100, "select_timeout_ms"_a = 10000,
          "max_connections"_a = 0, "transport_security"_a = nullptr)
      .def_property_readonly(
          "tick_rate_ms", &Server::getTickRate_ms,
          "int: the servers tick rate in milliseconds (read-only)")
      .def_property(
          "counter_freeze_enabled", &Server::isCounterFreezeEnabled,
          &Server::setCounterFreezeEnabled,
          "bool: accept counter interrogation commands that freeze or reset "
          "counters (FRZ 1..3), default False. **Any connected master can then "
          "freeze and reset the counters of this server.** Reading counters "
          "(FRZ 0) is always accepted.")
      .def_property(
          "send_activation_termination", &Server::isSendActivationTermination,
          &Server::setSendActivationTermination,
          "bool: send the activation termination (ACT_TERM) after the "
          "positive ACT_CON of executed direct commands too, default True "
          "(IEC 60870-5-101 7.4.7). False restores the behaviour before c104 "
          "3.0: ACT_TERM for select-and-execute commands only. ACT_TERM is "
          "built from the EXECUTE command and follows the ACT_CON and the "
          "return information; it is never sent after a negative ACT_CON, a "
          "SELECT or a select timeout, and not when on_receive returned "
          "c104.ResponseState.NONE.")
      .def_property(
          "setpoint_activation_termination",
          &Server::isSetpointActivationTermination,
          &Server::setSetpointActivationTermination,
          "bool: set-point commands get an activation termination, default "
          "True (optional in IEC 60870-5-101 7.4.7)")
      .def_property(
          "bitstring_activation_termination",
          &Server::isBitstringActivationTermination,
          &Server::setBitstringActivationTermination,
          "bool: bitstring commands (C_BO) get an activation termination, "
          "default False")
      .def_property(
          "max_command_delay", &Server::getMaxCommandDelay,
          &Server::setMaxCommandDelay,
          "datetime.timedelta | None: maximum allowed delay of time-tagged "
          "commands (C_SC_TA_1 .. C_BO_TA_1), default None = no check as "
          "before c104 3.0. A command whose time tag is older than the server "
          "clock minus this value, lies further in the future than this value, "
          "or is flagged invalid (IV) is dropped without any answer (IEC "
          "60870-5-104 clause 8): no confirmation, no selection is created or "
          "consumed, on_receive is not called, only on_late_command is "
          "notified. Clock synchronization commands are not checked. Must be "
          "positive.")
      .def_property(
          "require_command_time_tag", &Server::isRequireCommandTimeTag,
          &Server::setRequireCommandTimeTag,
          "bool: refuse commands without time tag (C_SC_NA_1 .. C_BO_NA_1) "
          "with a negative mirror, cause UNKNOWN_TYPE_ID (44), default False. "
          "IEC 60870-5-104 9.5: towards a station either the commands without "
          "or with time tag are used, not both.")
      .def_property(
          "auto_end_of_initialization", &Server::isAutoEndOfInitialization,
          &Server::setAutoEndOfInitialization,
          "bool: every station sends an end of initialization (M_EI_NA_1, "
          "cause LOCAL_POWER_ON) when the first connection is started after "
          "start(), default True (IEC 60870-5-101 7.4.1, IEC 60870-5-104 "
          "10.3). Stations announcing a remote reset send REMOTE_RESET "
          "instead. False restores the behaviour before c104 3.0: only "
          "Station.signal_initialized() sends it.")
      .def_property_readonly("ip", &Server::getIP,
                             "str: ip address the server will accept "
                             "connections on, \"0.0.0.0\" = any (read-only)")
      .def_property_readonly(
          "port", &Server::getPort,
          "int: port number the server will accept connections on (read-only)")
      .def_property_readonly("is_running", &Server::isRunning,
                             "bool: test if the server is running (read-only)")
      .def_property_readonly("has_open_connections",
                             &Server::hasOpenConnections,
                             "bool: test if the server has open connections to "
                             "clients (read-only)")
      .def_property_readonly("open_connection_count",
                             &Server::getOpenConnectionCount,
                             "int: represents the number of open connections "
                             "to clients (read-only)")
      .def_property_readonly(
          "has_active_connections", &Server::hasActiveConnections,
          "bool: test if the server has active (open and not "
          "muted) connections to clients (read-only)")
      .def_property_readonly("active_connection_count",
                             &Server::getActiveConnectionCount,
                             "int: get number of active (open and not muted) "
                             "connections to clients (read-only)")
      .def_property_readonly(
          "has_stations", &Server::hasStations,
          "bool: test if the server has at least one station (read-only)")
      .def_property_readonly(
          "stations",
          [](const Server &self) {
            return Module::vector_to_tuple(self.getStations());
          },
          "tuple[c104.Station, ...]: all local Station objects (read-only)")
      .def_property_readonly(
          "protocol_parameters",
          // the view keeps the C++ server alive via shared_ptr; keep_alive
          // additionally ties the python wrapper's lifetime to the view
          py::cpp_function(&Server::getParameters, py::keep_alive<0, 1>()),
          "c104.ProtocolParameters: read and update protocol parameters "
          "(writes are only allowed while the server is stopped)")
      .def_property("max_connections", &Server::getMaxOpenConnections,
                    &Server::setMaxOpenConnections,
                    "int: maximum number of open connections, 0 = no limit. "
                    "While the server is running, a lower limit applies to new "
                    "connections immediately, a higher limit takes effect at "
                    "the next start()",
                    py::return_value_policy::copy)
      .def("start", &Server::start, R"def(start(self: c104.Server) -> None

open local server socket for incoming connections

Raises
------
RuntimeError
    server thread failed to start

Example
-------
>>> my_server.start()
)def")
      .def("stop", &Server::stop, R"def(stop(self: c104.Server) -> None

stop local server socket

Raises
------
RuntimeError
    if called from a callback of this server, stop() would wait for the thread the callback is running on

Example
-------
>>> my_server.stop()
)def")
      .def(
          "add_station", &Server::addStation,
          R"def(add_station(self: c104.Server, common_address: int) -> c104.Station | None

add a station to this server and return the station object

Parameters
----------
common_address: int
    station common address (value between 1 and 65534)

Returns
-------
c104.Station, optional
    station object, if station was added, else None

Example
-------
>>> station_1 = my_server.add_station(common_address=15)
)def",
          "common_address"_a)
      .def(
          "get_station", &Server::getStation,
          R"def(get_station(self: c104.Server, common_address: int) -> c104.Station | None

get a station object via common address

Parameters
----------
common_address: int
    station common address (value between 1 and 65534)

Returns
-------
c104.Station, optional
    station object, if found, else None

Example
-------
>>> station_2 = my_server.get_connection(common_address=14)
)def",
          "common_address"_a)
      .def("remove_station", &Server::removeStation,
           R"def(remove_station(self: c104.Server, common_address: int) -> bool

removes an existing station from this server

Parameters
----------
common_address: int
    station common address (value between 1 and 65534)

Returns
-------
bool
    True if the station was successfully removed, otherwise False.

Example
-------
>>> station_3.remove_station(common_address=12)
)def",
           "common_address"_a)
      .def(
          "transmit_batch",
          [](Server &server, std::shared_ptr<Remote::Message::Batch> batch) {
            return server.sendBatch(std::move(batch));
          },
          R"def(transmit_batch(self: c104.Server, batch: c104.Batch) -> bool

transmit a batch object

Parameters
----------
batch: c104.Batch
    batch object to transmit

Returns
-------
bool
    send success

Example
-------
>>> success = my_server.transmit_batch(c104.Batch([point1, point2, point3]))
)def",
          "batch"_a)
      .def(
          "on_receive_raw", &Server::setOnReceiveRawCallback,
          R"def(on_receive_raw(self: c104.Server, callable: collections.abc.Callable[[c104.Server, bytes], None]) -> None

set python callback that will be executed on incoming messages

Parameters
----------
callable: collections.abc.Callable[[c104.Server, bytes], None]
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
server: c104.Server
    server instance
data: bytes
    raw message bytes

Callable Returns
----------------
None

The callable runs on an internal communication thread. **Server.stop()** and **Client.stop()** of the owning instance wait for that thread and
raise a **RuntimeError** when called from within the callable; call them from another thread instead.
**Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
**Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
thread after the call returned.

Notifications are delivered in order by an internal thread. If the callable cannot keep up and 10000 notifications
of this server are pending (on_receive_raw, on_send_raw and on_unexpected_message combined), further notifications
are dropped and a warning is printed to stderr at most every 10 seconds.

Example
-------
>>> def sv_on_receive_raw(server: c104.Server, data: bytes) -> None:
>>>     print("-->| {1} [{0}] | SERVER {2}:{3}".format(data.hex(), c104.explain_bytes(apdu=data), server.ip, server.port))
>>>
>>> my_server.on_receive_raw(callable=sv_on_receive_raw)
)def",
          "callable"_a)
      .def(
          "on_send_raw", &Server::setOnSendRawCallback,
          R"def(on_send_raw(self: c104.Server, callable: collections.abc.Callable[[c104.Server, bytes], None]) -> None

set python callback that will be executed on outgoing message

Parameters
----------
callable: collections.abc.Callable[[c104.Server, bytes], None]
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
server: c104.Server
    server instance
data: bytes
    raw message bytes

Callable Returns
----------------
None

The callable runs on an internal communication thread. **Server.stop()** and **Client.stop()** of the owning instance wait for that thread and
raise a **RuntimeError** when called from within the callable; call them from another thread instead.
**Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
**Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
thread after the call returned.

Notifications are delivered in order by an internal thread. If the callable cannot keep up and 10000 notifications
of this server are pending (on_receive_raw, on_send_raw and on_unexpected_message combined), further notifications
are dropped and a warning is printed to stderr at most every 10 seconds.

Example
-------
>>> def sv_on_send_raw(server: c104.Server, data: bytes) -> None:
>>>     print("<--| {1} [{0}] | SERVER {2}:{3}".format(data.hex(), c104.explain_bytes(apdu=data), server.ip, server.port))
>>>
>>> my_server.on_send_raw(callable=sv_on_send_raw)
)def",
          "callable"_a)
      .def(
          "on_connect", &Server::setOnConnectCallback,
          R"def(on_connect(self: c104.Server, callable: collections.abc.Callable[[c104.Server, ip], bool]) -> None

set python callback that will be executed on incoming connection requests

Parameters
----------
callable: collections.abc.Callable[[c104.Server, ip], bool]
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
server: c104.Server
    server instance
ip: str
    client connection request ip

Callable Returns
----------------
bool
    accept or reject the connection request

If the callable raises an exception or returns a non-bool value, the connection request is rejected and the callable stays registered.
The exception is passed to **sys.unraisablehook** with the callable as object.

The callable runs on an internal communication thread. **Server.stop()** and **Client.stop()** of the owning instance wait for that thread and
raise a **RuntimeError** when called from within the callable; call them from another thread instead.
**Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
**Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
thread after the call returned.

Example
-------
>>> def sv_on_connect(server: c104.Server, ip: str) -> bool:
>>>     print("<->| {0} | SERVER {1}:{2}".format(ip, server.ip, server.port))
>>>     return ip == "127.0.0.1"
>>>
>>> my_server.on_connect(callable=sv_on_connect)
)def",
          "callable"_a)
      .def(
          "on_clock_sync", &Server::setOnClockSyncCallback,
          R"def(on_clock_sync(self: c104.Server, callable: collections.abc.Callable[[c104.Server, str, c104.DateTime], c104.ResponseState]) -> None

set python callback that will be executed on incoming clock sync command

Parameters
----------
callable: collections.abc.Callable[[c104.Server, str, c104.DateTime], c104.ResponseState]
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
server: c104.Server
    server instance
ip: str
    client connection request ip
date_time: c104.DateTime
    clients current clock time (time tag of the clock synchronization command, read-only)

Callable Returns
----------------
c104.ResponseState
    success or failure of clock sync command

If the callable raises an exception or returns an invalid value, the clock sync command is answered with a negative confirmation and the callable stays registered.
The exception is passed to **sys.unraisablehook** with the callable as object.

Without a registered callable every clock synchronization command is answered with a negative confirmation, because
nothing synchronizes the clock. The confirmation carries the server's clock reading taken before the callable ran, in
the timezone of the addressed station (one confirmation per station for the global common address). Returning
c104.ResponseState.NONE sends no confirmation. A command with an information object address other than 0 is rejected
(negative confirmation and COT 47). date_time is decoded in the timezone of the addressed station, UTC for the global
common address.

The callable runs on an internal communication thread. **Server.stop()** and **Client.stop()** of the owning instance wait for that thread and
raise a **RuntimeError** when called from within the callable; call them from another thread instead.
**Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
**Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
thread after the call returned.

Example
-------
>>> def sv_on_clock_sync(server: c104.Server, ip: str, date_time: c104.DateTime) -> c104.ResponseState:
>>>     print("->@| Time {0} from {1} | SERVER {2}:{3}".format(date_time.value, ip, server.ip, server.port))
>>>     return c104.ResponseState.SUCCESS
>>>
>>> my_server.on_clock_sync(callable=sv_on_clock_sync)
)def",
          "callable"_a)
      .def(
          "on_parameter_activation", &Server::setOnParameterActivationCallback,
          R"def(on_parameter_activation(self: c104.Server, callable: collections.abc.Callable[[c104.Server, c104.Point, bool], c104.ResponseState]) -> None

set python callback that decides on parameter activations (P_AC_NA_1): a client activates or deactivates the periodic transmission (report_ms) of a state, measured value or counter point (IEC 60870-5-101 7.4.9, QPA 3)

Parameters
----------
callable: collections.abc.Callable[[c104.Server, c104.Point, bool], c104.ResponseState]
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
server: c104.Server
    server instance
point: c104.Point
    addressed point
enabled: bool
    True for an activation, False for a deactivation

Callable Returns
----------------
c104.ResponseState
    SUCCESS switches the periodic transmission of the point for all clients (Point.periodic_transmission) and confirms positively, FAILURE confirms negatively, NONE sends no confirmation

If the callable raises an exception or returns an invalid value, the activation is answered with a negative confirmation and the callable stays registered.
The exception is passed to **sys.unraisablehook** with the callable as object.

Without a registered callable every parameter activation is answered with a negative confirmation, as are the
qualifiers other than 3 and points other than states, measured values and counters; the callable is not called for them.

The callable runs on an internal communication thread. **Server.stop()** and **Client.stop()** of the owning instance wait for that thread and
raise a **RuntimeError** when called from within the callable; call them from another thread instead.

Example
-------
>>> def sv_on_parameter_activation(server: c104.Server, point: c104.Point, enabled: bool) -> c104.ResponseState:
>>>     print("->@| Periodic transmission of IOA {0}: {1}".format(point.io_address, enabled))
>>>     return c104.ResponseState.SUCCESS
>>>
>>> my_server.on_parameter_activation(callable=sv_on_parameter_activation)
)def",
          "callable"_a)
      .def(
          "on_reset_process", &Server::setOnResetProcessCallback,
          R"def(on_reset_process(self: c104.Server, callable: collections.abc.Callable[[c104.Server, c104.Station | None, c104.Qrp], c104.ResponseState]) -> None

set python callback that will be executed on incoming reset process commands (C_RP_NA_1)

Parameters
----------
callable: collections.abc.Callable[[c104.Server, c104.Station | None, c104.Qrp], c104.ResponseState]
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
server: c104.Server
    server instance
station: c104.Station | None
    addressed station, None for the global common address (all stations)
qualifier: c104.Qrp
    GENERAL_RESET or RESET_PENDING_INFO_WITH_TIME_TAG

Callable Returns
----------------
c104.ResponseState
    success or failure of the reset process command

If the callable raises an exception or returns an invalid value, the command is answered with a negative confirmation and the callable stays registered.
The exception is passed to **sys.unraisablehook** with the callable as object.

Without a registered callable every reset process command is answered with a negative confirmation, as are the
qualifiers NOT_USED and 3..255. The confirmation goes to the requesting client only (one per station for the global
common address). Returning c104.ResponseState.NONE sends no confirmation. A command with an information object address
other than 0 is rejected (negative confirmation and COT 47).

Resetting the application state is the job of the callable. After a positive confirmation of GENERAL_RESET the server
closes the requesting connection and sends an end of initialization (c104.Coi.REMOTE_RESET) for the reset station(s)
on the next started connection (IEC 60870-5-104 7.1). RESET_PENDING_INFO_WITH_TIME_TAG has no effect besides the
callable: messages already queued for transmission are not dropped.

The callable runs on an internal communication thread. **Server.stop()** and **Client.stop()** of the owning instance wait for that thread and
raise a **RuntimeError** when called from within the callable; call them from another thread instead.

Example
-------
>>> def sv_on_reset_process(server: c104.Server, station: c104.Station | None, qualifier: c104.Qrp) -> c104.ResponseState:
>>>     print("->@| Reset process {0} for {1}".format(qualifier, station))
>>>     return c104.ResponseState.SUCCESS
>>>
>>> my_server.on_reset_process(callable=sv_on_reset_process)
)def",
          "callable"_a)
      .def(
          "on_late_command", &Server::setOnLateCommandCallback,
          R"def(on_late_command(self: c104.Server, callable: collections.abc.Callable[[c104.Server, c104.IncomingMessage, datetime.timedelta], None]) -> None

set python callback that will be executed when a time-tagged command (C_SC_TA_1 .. C_BO_TA_1) is dropped because its time tag lies outside **Server.max_command_delay** (IEC 60870-5-104 clause 8)

The command is never executed and no protocol answer is sent; this callback is the only trace of it.

Parameters
----------
callable: collections.abc.Callable[[c104.Server, c104.IncomingMessage, datetime.timedelta], None]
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
server: c104.Server
    server instance
message: c104.IncomingMessage
    the dropped command
delay: datetime.timedelta
    server clock minus the time tag of the command; negative if the time tag lies in the future

Callable Returns
----------------
None

The callable runs on an internal communication thread. **Server.stop()** and **Client.stop()** of the owning instance wait for that thread and
raise a **RuntimeError** when called from within the callable; call them from another thread instead.

Notifications are delivered in order by an internal thread. If the callable cannot keep up and 10000 notifications
of this server are pending (on_receive_raw, on_send_raw, on_unexpected_message and on_late_command combined), further
notifications are dropped and a warning is printed to stderr at most every 10 seconds.

Example
-------
>>> def sv_on_late_command(server: c104.Server, message: c104.IncomingMessage, delay: datetime.timedelta) -> None:
>>>     print("->!| late command {0} at IOA {1}, delay {2}".format(message.type, message.io_address, delay))
>>>
>>> my_server.on_late_command(callable=sv_on_late_command)
)def",
          "callable"_a)
      .def(
          "on_unexpected_message", &Server::setOnUnexpectedMessageCallback,
          R"def(on_unexpected_message(self: c104.Server, callable: collections.abc.Callable[[c104.Server, c104.IncomingMessage, c104.Umc], None]) -> None

set python callback that will be executed on unexpected incoming messages

Parameters
----------
callable: collections.abc.Callable[[c104.Server, c104.IncomingMessage, c104.Umc], None]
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
server: c104.Server
    server instance
message: c104.IncomingMessage
    incoming message
cause: c104.Umc
    unexpected message cause

Callable Returns
----------------
None

The callable runs on an internal communication thread. **Server.stop()** and **Client.stop()** of the owning instance wait for that thread and
raise a **RuntimeError** when called from within the callable; call them from another thread instead.
**Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
**Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
thread after the call returned.

Notifications are delivered in order by an internal thread. If the callable cannot keep up and 10000 notifications
of this server are pending (on_receive_raw, on_send_raw and on_unexpected_message combined), further notifications
are dropped and a warning is printed to stderr at most every 10 seconds.

Example
-------
>>> def sv_on_unexpected_message(server: c104.Server, message: c104.IncomingMessage, cause: c104.Umc) -> None:
>>>     print("->?| {1} from CLIENT OA {0} | SERVER {2}:{3}".format(message.originator_address, cause, server.ip, server.port))
>>>
>>> my_server.on_unexpected_message(callable=sv_on_unexpected_message)
)def",
          "callable"_a)
      .def("__repr__", &Server::toString);
}
