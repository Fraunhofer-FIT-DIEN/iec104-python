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
 * @file ClientPy.cpp
 * @brief python bindings of Client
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

void init_client(py::module_ &m) {
  py::class_<Client, std::shared_ptr<Client>>(
      m, "Client",
      "This class represents a local client and provides access to meta "
      "information and connected remote servers")
      .def(
          py::init(&Client::create),
          R"def(__init__(self: c104.Client, tick_rate_ms: int = 100, command_timeout_ms: int = 10000, transport_security: c104.TransportSecurity | None = None) -> None

create a c104 communication client

Parameters
----------
tick_rate_ms : int
    client thread update interval
command_timeout_ms : int
    time to wait for a command response
transport_security : c104.TransportSecurity, optional
    TLS configuration object

Raises
------
ValueError
    tick_rate_ms is below 50
TypeError
    a number is negative

Example
-------
>>> my_client = c104.Client(tick_rate_ms=100, command_timeout_ms=10000)
)def",
          "tick_rate_ms"_a = 100, "command_timeout_ms"_a = 10000,
          "transport_security"_a = nullptr)
      .def_property_readonly(
          "tick_rate_ms", &Client::getTickRate_ms,
          "int: the clients tick rate in milliseconds (read-only)")
      .def_property_readonly(
          "command_timeout_ms", &Client::getCommandTimeout_ms,
          "int: how long a connection of this client waits for the answer to "
          "a command, in milliseconds, fixed at construction (read-only)")
      .def_property_readonly("is_running", &Client::isRunning,
                             "bool: test if the client is running (read-only)")
      .def_property_readonly("has_connections", &Client::hasConnections,
                             "bool: test if the client has at least one remote "
                             "server connection (read-only)")
      .def_property_readonly("has_open_connections",
                             &Client::hasOpenConnections,
                             "bool: test if the client has open connections to "
                             "servers (read-only)")
      .def_property_readonly("open_connection_count",
                             &Client::getOpenConnectionCount,
                             "int: represents the number of open connections "
                             "to servers (read-only)")
      .def_property_readonly(
          "has_active_connections", &Client::hasActiveConnections,
          "bool: test if the client has active (open and not "
          "muted) connections to servers (read-only)")
      .def_property_readonly("active_connection_count",
                             &Client::getActiveConnectionCount,
                             "int: get number of active (open and not muted) "
                             "connections to servers (read-only)")
      .def_property_readonly(
          "connections",
          [](Client &self) {
            return Module::vector_to_tuple(self.getConnections());
          },
          "tuple[c104.Connection, ...]: all remote terminal unit (server) "
          "Connection objects (read-only)")
      .def_property("originator_address", &Client::getOriginatorAddress,
                    &Client::setOriginatorAddress,
                    "int: originator address of this client (0-255)",
                    py::return_value_policy::copy)
      .def("start", &Client::start, R"def(start(self: c104.Client) -> None

start client and connect all connections

Example
-------
>>> my_client.start()
)def")
      .def("stop", &Client::stop, R"def(stop(self: c104.Client) -> None

disconnect all connections and stop client

Raises
------
RuntimeError
    if called from a callback, of this client or of another object: stop() waits for threads, and a callback must not wait

Example
-------
>>> my_client.stop()
)def")
      .def(
          "add_connection", &Client::addConnection,
          R"def(add_connection(self: c104.Client, ip: str, port: int = 2404, init: c104.Init = c104.Init.ALL, local_ip: str | None = None, local_port: int = 0) -> c104.Connection | None

add a remote server connection to this client and return the connection object

Parameters
----------
ip: str
    remote terminal units ip address
port: int
    remote terminal units port
init: c104.Init
    communication initiation commands
local_ip: str, optional
    local IPv4 address the connection binds to before connecting, None: chosen by the operating system
local_port: int
    local TCP port the connection binds to, 0: chosen by the operating system; a fixed port can delay reconnects
    while the operating system keeps the previous connection in TIME_WAIT

Returns
-------
c104.Connection, optional
    connection object, if added, else None

Raises
------
ValueError
    ip, port, local_ip or local_port are invalid

Example
-------
>>> con = my_client.add_connection(ip="192.168.50.3", port=2406, init=c104.Init.ALL)
>>> backup = my_client.add_connection(ip="192.168.51.3", port=2406, local_ip="192.168.51.10")
)def",
          "ip"_a, "port"_a = IEC_60870_5_104_DEFAULT_PORT, "init"_a = INIT_ALL,
          "local_ip"_a = py::none(), "local_port"_a = 0)
      .def(
          "add_redundancy_group", &Client::addRedundancyGroup,
          R"def(add_redundancy_group(self: c104.Client, connections: list[c104.Connection]) -> None

form a redundancy group of connections to the same process image of a server (IEC 60870-5-104 clause 10), only while the client is stopped

Exactly one connection of the group is started and carries user data; the others are opened as well, stay stopped and are supervised with test frames. When the started connection closes (connection loss, or t1 expired) the next open connection of the group is started and runs its Init procedure, an interrogation for Init.ALL and Init.INTERROGATION. A connection that reopens stays stopped: there is no automatic switch-back. Connection.activate() switches over manually.

Parameters
----------
connections: list[c104.Connection]
    at least two closed connections of this client that are in no group yet and do not use Init.MUTED; their order decides which connection takes over next

Returns
-------
None

Raises
------
ValueError
    fewer than two connections, a connection of another client, listed twice, already in a group, Init.MUTED or not closed
RuntimeError
    the client is running

Example
-------
>>> primary = my_client.add_connection(ip="192.168.50.3", port=2404, init=c104.Init.ALL)
>>> backup = my_client.add_connection(ip="192.168.51.3", port=2404, init=c104.Init.ALL)
>>> my_client.add_redundancy_group(connections=[primary, backup])
>>> my_client.start()
)def",
          "connections"_a)
      .def_property_readonly(
          "redundancy_groups",
          [](const Client &self) {
            py::list groups;
            for (const auto &members : self.getRedundancyGroups()) {
              groups.append(Module::vector_to_tuple(members));
            }
            return groups;
          },
          "list[tuple[c104.Connection, ...]]: the redundancy groups of this "
          "client (read-only)")
      .def(
          "remove_connection", &Client::removeConnection,
          R"def(remove_connection(self: c104.Client, ip: str, port: int = 2404) -> bool

close and remove an existing remote server connection from this client

A removed connection cannot be connected again, add a new connection instead. Called from a callback, the call returns
at once and the connection is closed afterwards.

Parameters
----------
ip: str
    remote terminal units ip address
port: int
    remote terminal units port

Returns
-------
bool
    True if the connection was successfully removed, otherwise False.

Example
-------
>>> my_client.remove_connection(ip="192.168.50.3", port=2406)
)def",
          "ip"_a, "port"_a = IEC_60870_5_104_DEFAULT_PORT)
      .def(
          "get_connection",
          [](Client &client, const std::string ip, const int port,
             const int common_address) {
            if (!ip.empty() && common_address == 0) {
              return client.getConnection(ip, port);
            }
            if (ip.empty() && common_address > 0) {
              return client.getConnectionFromCommonAddress(common_address);
            }
            throw std::invalid_argument("either keyword arguments ip and port "
                                        "or common_address must be specified");
          },
          R"def(get_connection(self: c104.Client, ip: str = "", port: int = 2404, common_address: int = 0) -> c104.Connection | None

get a connection (either by ip and port or by common_address)

Parameters
----------
ip: str, optional
    remote terminal units ip address
port: int, optional
    remote terminal units port
common_address: int, optional
    common address (value between 1 and 65534)

Returns
-------
c104.Connection, optional
    connection object, if found else None

Raises
------
ValueError
    neither or both of ip and common_address are given

Example
-------
>>> conA = my_client.get_connection(ip="192.168.50.3")
>>> conB = my_client.get_connection(ip="192.168.50.3", port=2406)
>>> conC = my_client.get_connection(common_address=4711)
)def",
          "ip"_a = "", "port"_a = IEC_60870_5_104_DEFAULT_PORT,
          "common_address"_a = 0)
      .def("reconnect_all", &Client::reconnectAll,
           R"def(reconnect_all(self: c104.Client) -> None

close and reopen all connections

Called from a callback, the call returns at once and the connections are closed and opened afterwards.

Example
-------
>>> my_client.reconnect_all()
)def")
      .def("disconnect_all", &Client::disconnectAll,
           R"def(disconnect_all(self: c104.Client) -> None

close all connections

Called from a callback, the call returns at once and the connections are closed afterwards.

Example
-------
>>> my_client.disconnect_all()
)def")
      .def(
          "on_station_initialized", &Client::setOnEndOfInitializationCallback,
          R"def(on_station_initialized(self: c104.Client, callable: collections.abc.Callable[[c104.Client, c104.Station, c104.Coi], None]) -> None

set python callback that will be executed on incoming end-of-initialization messages from stations

The cause is a c104.Coi, or an int for values without a name (reserved values and bit 8, initialization after a change of local parameters).

Parameters
----------
callable: collections.abc.Callable[[c104.Client, c104.Station, c104.Coi], None]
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
--------------------
client: c104.Client
    client instance
station: c104.Station
    reporting station
cause: c104.Coi
    what caused the (re-)initialization procedure

Callable Returns
-----------------
None

The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
**Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
**Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
thread after the call returned.

Example
-------
>>> def cl_on_station_initialized(client: c104.Client, station: c104.Station, cause: c104.Coi) -> None:
>>>     print("STATION {0} INITIALIZED due to {1} | CLIENT OA {2}".format(station.common_address, cause, client.originator_address))
>>>
>>> my_client.on_station_initialized(callable=cl_on_station_initialized)
)def",
          "callable"_a)
      .def(
          "on_new_station", &Client::setOnNewStationCallback,
          R"def(on_new_station(self: c104.Client, callable: collections.abc.Callable[[c104.Client, c104.Connection, int], None]) -> None

set python callback that will be executed on incoming messages from unknown station

Parameters
----------
callable: collections.abc.Callable[[c104.Client, c104.Connection, int], None]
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
--------------------
client: c104.Client
    client instance
connection: c104.Connection
    connection reporting station
common_address: int
    station common address as received; 0 is invalid and cannot be added

Callable Returns
-----------------
None

The callable runs on an internal communication thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
**Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
**Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
thread after the call returned.

Example
-------
>>> def cl_on_new_station(client: c104.Client, connection: c104.Connection, common_address: int) -> None:
>>>     print("NEW STATION {0} | CLIENT OA {1}".format(common_address, client.originator_address))
>>>     connection.add_station(common_address=common_address)
>>>
>>> my_client.on_new_station(callable=cl_on_new_station)
)def",
          "callable"_a)
      .def(
          "on_new_point", &Client::setOnNewPointCallback,
          R"def(on_new_point(self: c104.Client, callable: collections.abc.Callable[[c104.Client, c104.Station, int, c104.Type], None]) -> None

set python callback that will be executed on incoming messages from unknown point

Parameters
----------
callable: collections.abc.Callable[[c104.Client, c104.Station, int, c104.Type], None]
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
client: c104.Client
    client instance
station: c104.Station
    station reporting point
io_address: int
    point information object address (value between 0 and 16777215)
point_type: c104.Type
    point information type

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
>>> def cl_on_new_point(client: c104.Client, station: c104.Station, io_address: int, point_type: c104.Type) -> None:
>>>     print("NEW POINT: {1} with IOA {0} | CLIENT OA {2}".format(io_address, point_type, client.originator_address))
>>>     point = station.add_point(io_address=io_address, info=c104.Information.from_type(point_type))
>>>
>>> my_client.on_new_point(callable=cl_on_new_point)
)def",
          "callable"_a)
      .def("__repr__", &Client::toString);
}
