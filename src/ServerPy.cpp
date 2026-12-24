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
  py::class_<Object::FileInfo, std::shared_ptr<Object::FileInfo>>(
      m, "FileInfo",
      "This class represents an entry of a file directory (file or "
      "subdirectory)")
      .def(
          py::init([](const std::uint32_t ioa, const std::uint16_t nof,
                      const std::uint32_t length,
                      std::optional<Object::DateTime> createdAt,
                      const bool isDirectory, const std::uint8_t status) {
            return std::make_shared<Object::FileInfo>(
                ioa, nof, length, std::move(createdAt), isDirectory, status);
          }),
          R"def(__init__(self: c104.FileInfo, io_address: int, name_of_file: int, length: int = 0, created_at: c104.DateTime | datetime.datetime | None = None, is_directory: bool = False, status: int = 0) -> None

create an entry of a file directory (F_DR_TA_1, IEC 60870-5-101 7.3.6.7)

Parameters
----------
io_address: int
    information object address of the file
name_of_file: int
    name of file, 1..65535 (1 transparent, 2 disturbance data, 3 sequences of events, 4 sequences of recorded analogue values, 128..255 private)
length: int
    length of the file in octets, 0..16777215
created_at: c104.DateTime | datetime.datetime, optional
    time of creation, None: now
is_directory: bool
    the name defines a subdirectory (FOR bit)
status: int
    status of file, 0..31 (passed through)

Raises
------
ValueError
    a value is out of range
TypeError
    a value is negative, name_of_file is above 65535 or status is above 255

Example
-------
>>> entry = c104.FileInfo(io_address=100, name_of_file=1, length=1234)
)def",
          "io_address"_a, "name_of_file"_a, "length"_a = 0,
          "created_at"_a = py::none(), "is_directory"_a = false, "status"_a = 0)
      .def_property_readonly("io_address", &Object::FileInfo::getIOA,
                             "int: information object address (read-only)")
      .def_property_readonly("name_of_file", &Object::FileInfo::getNameOfFile,
                             "int: name of file (read-only)")
      .def_property_readonly("length", &Object::FileInfo::getLength,
                             "int: length of the file in octets (read-only)")
      .def_property_readonly(
          "created_at", &Object::FileInfo::getCreatedAt,
          "c104.DateTime | None: time of creation, None: now (read-only)")
      .def_property_readonly(
          "is_directory", &Object::FileInfo::isDirectory,
          "bool: the name defines a subdirectory (read-only)")
      .def_property_readonly("status", &Object::FileInfo::getStatus,
                             "int: status of file, 0..31 (read-only)")
      .def("__repr__", &Object::FileInfo::toString);

  py::class_<Remote::Peer, std::shared_ptr<Remote::Peer>>(
      m, "Peer",
      "This class represents one open connection of a client to a server. The "
      "server creates it; it is passed to **Server.on_receive_asdu**, listed "
      "in **Server.peers** and accepted by **Server.send_asdu** and "
      "**Server.send_raw**. After the connection ended it stays readable, but "
      "nothing is sent through it anymore.")
      .def_property_readonly("ip", &Remote::Peer::getIp,
                             "str: ip address of the client (read-only)")
      .def_property_readonly("port", &Remote::Peer::getPort,
                             "int: tcp port of the client (read-only)")
      .def_property_readonly("is_open", &Remote::Peer::isOpen,
                             "bool: the connection is still open (read-only)")
      .def("__repr__", &Remote::Peer::toString);

  py::class_<Server, std::shared_ptr<Server>>(
      m, "Server",
      "This class represents a local server and provides access to meta "
      "information and containing stations")
      .def(
          py::init(&Server::create),
          R"def(__init__(self: c104.Server, ip: str = "0.0.0.0", port: int = 2404, tick_rate_ms: int = 100, select_timeout_ms: int = 10000, max_connections: int = 0, transport_security: c104.TransportSecurity | None = None, mode: c104.ServerMode = c104.ServerMode.CONNECTION_IS_REDUNDANCY_GROUP) -> None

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
    maximum number of clients allowed to connect, 0 and 101..255 = 100, the limit of lib60870
transport_security: c104.TransportSecurity, optional
    TLS configuration object
mode: c104.ServerMode
    redundancy mode (IEC 60870-5-104 clause 10), fixed for the lifetime of the server:
    CONNECTION_IS_REDUNDANCY_GROUP (default) gives every connection its own event buffer, events raised while no
    connection is started are not sent and unconfirmed events are lost with the connection;
    SINGLE_REDUNDANCY_GROUP shares one process image and one event buffer between all connections, only the
    connection that received STARTDT last carries user data;
    MULTIPLE_REDUNDANCY_GROUPS does the same per redundancy group, see add_redundancy_group

Raises
------
ValueError
    ip is no IPv4 address, port is not in 1..65535, tick_rate_ms is below 50
TypeError
    a number is negative or max_connections is above 255

Example
-------
>>> my_server = c104.Server(ip="0.0.0.0", port=2404, tick_rate_ms=100, select_timeout_ms=10000, max_connections=0)
)def",
          "ip"_a = "0.0.0.0", "port"_a = IEC_60870_5_104_DEFAULT_PORT,
          "tick_rate_ms"_a = 100, "select_timeout_ms"_a = 10000,
          "max_connections"_a = 0, "transport_security"_a = nullptr,
          "mode"_a = CS104_MODE_CONNECTION_IS_REDUNDANCY_GROUP)
      .def_property_readonly(
          "mode", &Server::getMode,
          "c104.ServerMode: redundancy mode (IEC 60870-5-104 clause 10), "
          "fixed at construction (read-only)")
      .def_property_readonly(
          "redundancy_groups", &Server::getRedundancyGroups,
          "list[str]: names of the redundancy groups added by "
          "add_redundancy_group (read-only)")
      .def_property_readonly(
          "queued_message_count", &Server::getQueuedMessageCount,
          "int: number of ASDUs waiting in the event buffers of the "
          "redundancy groups, summed over all groups; always 0 in mode "
          "CONNECTION_IS_REDUNDANCY_GROUP and before the first start "
          "(read-only)")
      .def(
          "add_redundancy_group", &Server::addRedundancyGroup,
          R"def(add_redundancy_group(self: c104.Server, name: str, allowed_clients: list[str]) -> None

add a redundancy group (IEC 60870-5-104 clause 10), only in mode MULTIPLE_REDUNDANCY_GROUPS and only while the server is stopped

The connections of a client whose IP address is listed join the group. They share one event buffer; only the connection that received STARTDT last carries user data. A group without addresses takes every client that no other group lists. Without any group, all clients form one group. A client that matches no group is refused. Add the groups before the first start: a server that was started without a group keeps the group for all clients.

Parameters
----------
name: str
    name of the group, 1..64 characters, unique
allowed_clients: list[str]
    IPv4 addresses of the clients of this group, empty: every other client

Returns
-------
None

Raises
------
ValueError
    wrong mode, invalid or duplicate name, invalid address, an address in two groups or a second group without addresses
RuntimeError
    the server is running

Example
-------
>>> my_server = c104.Server(mode=c104.ServerMode.MULTIPLE_REDUNDANCY_GROUPS)
>>> my_server.add_redundancy_group(name="scada-a", allowed_clients=["192.168.1.10", "192.168.1.11"])
>>> my_server.add_redundancy_group(name="scada-b", allowed_clients=["192.168.2.10"])
)def",
          "name"_a, "allowed_clients"_a)
      .def_property_readonly(
          "tick_rate_ms", &Server::getTickRate_ms,
          "int: the servers tick rate in milliseconds (read-only)")
      .def_property_readonly(
          "select_timeout_ms", &Server::getSelectTimeout_ms,
          "int: how long the selection of a select-and-execute command stays "
          "valid, in milliseconds, fixed at construction (read-only)")
      .def(
          "get_redundancy_group_clients", &Server::getRedundancyGroupClients,
          R"def(get_redundancy_group_clients(self: c104.Server, name: str) -> list[str]

the client addresses a redundancy group was added with

Parameters
----------
name: str
    name of the redundancy group, as in ``redundancy_groups``

Returns
-------
list[str]
    the allowed client addresses, empty for the group that takes every other client

Raises
------
ValueError
    no redundancy group has this name

Example
-------
>>> my_server.get_redundancy_group_clients(name="control-centre")
)def",
          "name"_a)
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
          "positive, otherwise ValueError is raised.")
      .def_property(
          "require_command_time_tag", &Server::isRequireCommandTimeTag,
          &Server::setRequireCommandTimeTag,
          "bool: refuse commands without time tag (C_SC_NA_1 .. C_BO_NA_1) "
          "with a negative mirror, cause UNKNOWN_TYPE_ID (44), default False. "
          "IEC 60870-5-104 9.5: towards a station either the commands without "
          "or with time tag are used, not both.")
      .def_property(
          "file_transfer_enabled", &Server::isFileTransferEnabled,
          &Server::setFileTransferEnabled,
          "bool: handle file transfer requests (types 120..127, IEC "
          "60870-5-101 7.4.11), default False: they are answered with cause "
          "UNKNOWN_TYPE_ID (44) as before c104 3.0. One transfer at a time per "
          "connection, in either direction; frames of a transfer are accepted "
          "only from the connection that owns it.")
      .def_property("max_file_size", &Server::getMaxFileSize,
                    &Server::setMaxFileSize,
                    "int: largest file in octets that is sent or received, "
                    "default 1048576 (1 MiB), 1..16777215. Received data is "
                    "bounded while it arrives. Raises ValueError outside the "
                    "range.")
      .def_property(
          "max_file_sections", &Server::getMaxFileSections,
          &Server::setMaxFileSections,
          "int: largest number of sections of a file, default 255, 1..255. "
          "Raises ValueError outside the range.")
      .def_property(
          "file_transfer_timeout_ms", &Server::getFileTransferTimeout_ms,
          &Server::setFileTransferTimeout_ms,
          "int: supervision time of a file transfer step in "
          "milliseconds, default 3000; when it elapses the server "
          "aborts the transfer (as sender with LSQ 2, as receiver "
          "with SCQ 3, IEC 60870-5-101 7.4.11.2.7). Raises ValueError "
          "for 0.")
      .def_property(
          "auto_end_of_initialization", &Server::isAutoEndOfInitialization,
          &Server::setAutoEndOfInitialization,
          "bool: every station sends an end of initialization (M_EI_NA_1, "
          "cause LOCAL_POWER_ON) when the first connection is started after "
          "start(), default True (IEC 60870-5-101 7.4.1, IEC 60870-5-104 "
          "10.3). Stations announcing a remote reset send REMOTE_RESET "
          "instead. False: LOCAL_POWER_ON is not sent, as before c104 3.0; "
          "REMOTE_RESET after a reset process command is still sent.")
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
                    "int: maximum number of open connections, 0 and "
                    "101..255 = 100, the limit of lib60870. "
                    "While the server is running, a lower limit applies to new "
                    "connections immediately, a higher limit takes effect at "
                    "the next start(). Raises TypeError above 255.",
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
    if called from a callback, of this server or of another object: stop() waits for threads, and a callback must not wait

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
    station object, if station was added, else None (a station with this common address exists)

Raises
------
ValueError
    common address 0 (not used) or 65535 (global address)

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
>>> station_2 = my_server.get_station(common_address=14)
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
>>> my_server.remove_station(common_address=12)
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
    True if the batch was queued; False if it is empty, the server is not running, or no connection is started and the mode has no event buffer

Example
-------
>>> success = my_server.transmit_batch(c104.Batch(cause=c104.Cot.SPONTANEOUS, points=[point1, point2, point3]))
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

The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
**Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
**Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
thread after the call returned.

Notifications are delivered in order by an internal thread. If the callable cannot keep up and 10000 notifications
of this server are pending (on_receive_raw, on_send_raw, on_unexpected_message, on_late_command and the on_file_*
notifications combined), further notifications are dropped and a warning is printed to stderr at most every 10 seconds.

Example
-------
>>> def sv_on_receive_raw(server: c104.Server, data: bytes) -> None:
>>>     print("-->| {1} [{0}] | SERVER {2}:{3}".format(data.hex(), c104.explain_bytes(apdu=data), server.ip, server.port))
>>>
>>> my_server.on_receive_raw(callable=sv_on_receive_raw)
)def",
          "callable"_a)
      .def(
          "on_receive_asdu", &Server::setOnReceiveAsduCallback,
          R"def(on_receive_asdu(self: c104.Server, callable: collections.abc.Callable[[c104.Server, c104.Peer, bytes], bool]) -> None

set python callback that sees every received ASDU before the server handles it

The callable gets the octets of the ASDU, from the type identification to the last information object, and the
connection they arrived on. If it returns True it claims the ASDU: the server does nothing with it, sends no
confirmation and no negative reply, calls no point callback and no **on_unexpected_message**. The answer, if any, is the
caller's business (**Server.send_asdu**). If it returns False, raises or returns anything else, the server handles the
ASDU as without callback.

This covers every type identification, also those without information class (interrogation, clock synchronization,
test command, file transfer, the private range). Two answers are given before the callable is asked: a test command
C_TS_TA_1 to an unknown common address or with another cause than activation is answered negative. Frames without
ASDU (S and U format) are not shown, see **on_receive_raw**. The sequence numbers are counted and acknowledged as
for every I frame.

Parameters
----------
callable: collections.abc.Callable[[c104.Server, c104.Peer, bytes], bool]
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
peer: c104.Peer
    connection the ASDU arrived on
asdu: bytes
    octets of the ASDU

Callable Returns
----------------
bool
    True claims the ASDU, False leaves it to the server

The callable runs on the communication thread of the connection and blocks it until it returns: no further message
of this connection is handled meanwhile. **Server.stop()**, **Client.stop()** and every call that waits for a response
of the remote side raise a **RuntimeError** in a callable.

Example
-------
>>> def sv_on_receive_asdu(server: c104.Server, peer: c104.Peer, asdu: bytes) -> bool:
>>>     if asdu[0] == c104.Type.C_IC_NA_1.value:
>>>         # answer the interrogation with an ASDU of our own
>>>         server.send_asdu(asdu=my_reply, peer=peer)
>>>         return True
>>>     return False
>>>
>>> my_server.on_receive_asdu(callable=sv_on_receive_asdu)
)def",
          "callable"_a)
      .def(
          "send_asdu",
          [](Server &self, const py::bytes &asdu,
             const std::shared_ptr<Remote::Peer> &peer) {
            return self.sendAsdu(static_cast<std::string>(asdu), peer);
          },
          R"def(send_asdu(self: c104.Server, asdu: bytes, peer: c104.Peer | None = None) -> bool

send the octets of an ASDU as they are

Only the length is checked. Type identification, number of objects, cause of transmission, addresses and the
information objects are sent unchanged, valid or not: this is a tool for conformance and security tests and for
gateways. The server wraps the ASDU into an I frame and counts the sequence numbers.

Parameters
----------
asdu: bytes
    octets of the ASDU, from the type identification on
peer: c104.Peer, optional
    send to this connection only (high priority queue). Without peer the ASDU is queued for every master like a spontaneous message (low priority queue)

Returns
-------
bool
    True if the ASDU was queued; False if the server is not running; with peer: it is closed or not started or its queue is full; without peer: no connection is started and the mode has no event buffer. A full event buffer drops its oldest entries, the call returns True

Raises
------
ValueError
    the length is below the ASDU header (6 octets with the standard address sizes) or above 249 octets

Example
-------
>>> # single point information ON at IOA 11, common address 47, spontaneous
>>> my_server.send_asdu(asdu=bytes.fromhex("01 01 03 00 2f 00 0b 00 00 01"))
)def",
          "asdu"_a, "peer"_a = nullptr)
      .def(
          "send_raw",
          [](Server &self, const py::bytes &frame,
             const std::shared_ptr<Remote::Peer> &peer) {
            return self.sendRaw(static_cast<std::string>(frame), peer);
          },
          R"def(send_raw(self: c104.Server, frame: bytes, peer: c104.Peer) -> bool

write octets to the socket of one connection as they are

Nothing is checked and nothing is counted: start octet, length, control field and ASDU are the caller's business, and
the octets may hold a part of an APDU or several of them. They pass through TLS if the connection uses it and are
shown by **on_send_raw**. This is a tool for conformance and security tests.

Warning
-------
The server does not count the frame. An I format frame leaves both sides with different sequence numbers, the
client then closes the connection (wrong send sequence number) or does so once t1 expired for a frame the server
never acknowledges. Use **send_asdu** to send an ASDU within the sequence.

Parameters
----------
frame: bytes
    octets to write, 1 to 65535
peer: c104.Peer
    the connection to write to

Returns
-------
bool
    True if all octets were written; False if the server is not running or the peer is closed

Raises
------
ValueError
    the frame is empty or longer than 65535 octets

Example
-------
>>> # test frame activation (U format, TESTFR act)
>>> my_server.send_raw(frame=bytes.fromhex("68 04 43 00 00 00"), peer=my_server.peers[0])
)def",
          "frame"_a, py::arg("peer").none(false))
      .def_property_readonly(
          "peers",
          [](const Server &self) {
            return py::tuple(py::cast(self.getPeers()));
          },
          "tuple[c104.Peer, ...]: the open connections of clients (read-only)")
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

The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
**Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
**Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
thread after the call returned.

Notifications are delivered in order by an internal thread. If the callable cannot keep up and 10000 notifications
of this server are pending (on_receive_raw, on_send_raw, on_unexpected_message, on_late_command and the on_file_*
notifications combined), further notifications are dropped and a warning is printed to stderr at most every 10 seconds.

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
          R"def(on_connect(self: c104.Server, callable: collections.abc.Callable[[c104.Server, str], bool]) -> None

set python callback that will be executed on incoming connection requests

Parameters
----------
callable: collections.abc.Callable[[c104.Server, str], bool]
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
    ip address of the client, without port

Callable Returns
----------------
bool
    accept or reject the connection request

If the callable raises an exception or returns a non-bool value, the connection request is rejected and the callable stays registered.
The exception is passed to **sys.unraisablehook** with the callable as object.

The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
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
    ip address of the client, without port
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

The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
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
          "on_file_directory", &Server::setOnFileDirectoryCallback,
          R"def(on_file_directory(self: c104.Server, callable: collections.abc.Callable[[c104.Server, c104.Station, int], list[c104.FileInfo]]) -> None

set python callback that answers a call of the file directory (F_SC_NA_1 with cause REQUEST, IEC 60870-5-101 7.4.11)

Parameters
----------
callable: collections.abc.Callable[[c104.Server, c104.Station, int], list[c104.FileInfo]]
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
station: c104.Station
    addressed station
io_address: int
    information object address of the call

Callable Returns
----------------
list[c104.FileInfo]
    the directory; the module sets LFD on the last entry and FA on files in transfer

Without a registered callable, if it raises or returns another type, the call is answered negatively.
File transfer must be enabled with **Server.file_transfer_enabled**.

The callable runs on the server's internal run thread, never on a communication thread, and must not wait: **Server.stop()**, **Client.stop()**
and every call that waits for a response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.

Example
-------
>>> def sv_on_file_directory(server: c104.Server, station: c104.Station, io_address: int) -> list[c104.FileInfo]:
>>>     return [c104.FileInfo(io_address=100, name_of_file=1, length=1234)]
>>>
>>> my_server.on_file_directory(callable=sv_on_file_directory)
)def",
          "callable"_a)
      .def(
          "on_file_request", &Server::setOnFileRequestCallback,
          R"def(on_file_request(self: c104.Server, callable: collections.abc.Callable[[c104.Server, c104.Station, int, int], list[bytes] | None]) -> None

set python callback that hands over a file a client selects (F_SC_NA_1 SCQ 1, monitor direction, IEC 60870-5-101 7.4.11.2.6)

Parameters
----------
callable: collections.abc.Callable[[c104.Server, c104.Station, int, int], list[bytes] | None]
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
station: c104.Station
    addressed station
io_address: int
    information object address of the file
name_of_file: int
    name of file (1..65535)

Callable Returns
----------------
list[bytes] | None
    the file as sections (each 1..16777215 octets, at most max_file_sections, together at most max_file_size), or None to refuse

Without a registered callable, if it raises, returns None, an empty section or more than the limits allow, the selection is answered with a negative file ready (F_FR_NA_1). The module splits the sections into segments, computes the checksums and serves section and file requests until the client acknowledges the file.
File transfer must be enabled with **Server.file_transfer_enabled**.

The callable runs on the server's internal run thread, never on a communication thread, and must not wait: **Server.stop()**, **Client.stop()**
and every call that waits for a response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.

Example
-------
>>> def sv_on_file_request(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int) -> list[bytes] | None:
>>>     return [b"first section", b"second section"]
>>>
>>> my_server.on_file_request(callable=sv_on_file_request)
)def",
          "callable"_a)
      .def(
          "on_file_announced", &Server::setOnFileAnnouncedCallback,
          R"def(on_file_announced(self: c104.Server, callable: collections.abc.Callable[[c104.Server, c104.Station, int, int, int], bool]) -> None

set python callback that decides on a file a client announces (F_FR_NA_1, control direction, IEC 60870-5-104 7.11)

Parameters
----------
callable: collections.abc.Callable[[c104.Server, c104.Station, int, int, int], bool]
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
station: c104.Station
    addressed station
io_address: int
    information object address of the file
name_of_file: int
    name of file
length: int
    announced length of the file in octets

Callable Returns
----------------
bool
    True to receive the file

Without a registered callable every upload is refused (negative F_FR_NA_1), as is a file longer than max_file_size, without calling the callable. Received sections are bounded by the announced length, max_file_size and max_file_sections while they arrive.
File transfer must be enabled with **Server.file_transfer_enabled**.

The callable runs on the server's internal run thread, never on a communication thread, and must not wait: **Server.stop()**, **Client.stop()**
and every call that waits for a response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.

Example
-------
>>> def sv_on_file_announced(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int, length: int) -> bool:
>>>     return length < 100000
>>>
>>> my_server.on_file_announced(callable=sv_on_file_announced)
)def",
          "callable"_a)
      .def(
          "on_file_received", &Server::setOnFileReceivedCallback,
          R"def(on_file_received(self: c104.Server, callable: collections.abc.Callable[[c104.Server, c104.Station, int, int, list[bytes]], c104.ResponseState]) -> None

set python callback that receives an uploaded file after all sections arrived and every checksum matched

Parameters
----------
callable: collections.abc.Callable[[c104.Server, c104.Station, int, int, list[bytes]], c104.ResponseState]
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
station: c104.Station
    addressed station
io_address: int
    information object address of the file
name_of_file: int
    name of file
sections: list[bytes]
    the received sections

Callable Returns
----------------
c104.ResponseState
    SUCCESS acknowledges the file positively, anything else negatively

Without a registered callable or if it raises, the file is acknowledged negatively.
File transfer must be enabled with **Server.file_transfer_enabled**.

The callable runs on the server's internal run thread, never on a communication thread, and must not wait: **Server.stop()**, **Client.stop()**
and every call that waits for a response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.

Example
-------
>>> def sv_on_file_received(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int, sections: list[bytes]) -> c104.ResponseState:
>>>     print(b"".join(sections))
>>>     return c104.ResponseState.SUCCESS
>>>
>>> my_server.on_file_received(callable=sv_on_file_received)
)def",
          "callable"_a)
      .def(
          "on_file_delete", &Server::setOnFileDeleteCallback,
          R"def(on_file_delete(self: c104.Server, callable: collections.abc.Callable[[c104.Server, c104.Station, int, int], bool]) -> None

set python callback that decides on deleting a file (F_SC_NA_1 SCQ 4); the answer is a positive or negative file ready (F_FR_NA_1)

Parameters
----------
callable: collections.abc.Callable[[c104.Server, c104.Station, int, int], bool]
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
station: c104.Station
    addressed station
io_address: int
    information object address of the file
name_of_file: int
    name of file

Callable Returns
----------------
bool
    True if the file was deleted

Without a registered callable or if it raises, the deletion is refused.
File transfer must be enabled with **Server.file_transfer_enabled**.

The callable runs on the server's internal run thread, never on a communication thread, and must not wait: **Server.stop()**, **Client.stop()**
and every call that waits for a response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.

Example
-------
>>> def sv_on_file_delete(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int) -> bool:
>>>     return False
>>>
>>> my_server.on_file_delete(callable=sv_on_file_delete)
)def",
          "callable"_a)
      .def(
          "on_file_query", &Server::setOnFileQueryCallback,
          R"def(on_file_query(self: c104.Server, callable: collections.abc.Callable[[c104.Server, c104.Station, int, int, c104.DateTime | None, c104.DateTime | None], bool]) -> None

set python callback for a QueryLog (F_SC_NB_1, IEC 60870-5-104 8.9): the client requests the part of an archive file between start and stop

Parameters
----------
callable: collections.abc.Callable[[c104.Server, c104.Station, int, int, c104.DateTime | None, c104.DateTime | None], bool]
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
station: c104.Station
    addressed station
io_address: int
    information object address of the file
name_of_file: int
    name of file
start: c104.DateTime | None
    start of the range, None for the beginning
stop: c104.DateTime | None
    stop of the range, None for the end

Callable Returns
----------------
bool
    True to accept the range (positive file ready without length); the client then selects the file as usual and on_file_request delivers the content of the range

Without a registered callable a QueryLog is answered with cause UNKNOWN_TYPE_ID (44); a False answer is a negative file ready. The application remembers the range for the following on_file_request.
File transfer must be enabled with **Server.file_transfer_enabled**.

The callable runs on the server's internal run thread, never on a communication thread, and must not wait: **Server.stop()**, **Client.stop()**
and every call that waits for a response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.

Example
-------
>>> def sv_on_file_query(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int, start: c104.DateTime | None, stop: c104.DateTime | None) -> bool:
>>>     return True
>>>
>>> my_server.on_file_query(callable=sv_on_file_query)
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

The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.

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

The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.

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

The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.

Notifications are delivered in order by an internal thread. If the callable cannot keep up and 10000 notifications
of this server are pending (on_receive_raw, on_send_raw, on_unexpected_message, on_late_command and the on_file_*
notifications combined), further notifications are dropped and a warning is printed to stderr at most every 10 seconds.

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

The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
**Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
**Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
thread after the call returned.

Notifications are delivered in order by an internal thread. If the callable cannot keep up and 10000 notifications
of this server are pending (on_receive_raw, on_send_raw, on_unexpected_message, on_late_command and the on_file_*
notifications combined), further notifications are dropped and a warning is printed to stderr at most every 10 seconds.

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
