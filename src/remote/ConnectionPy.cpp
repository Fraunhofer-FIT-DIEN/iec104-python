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
 * @file ConnectionPy.cpp
 * @brief python bindings of Connection
 *
 * @package iec104-python
 * @namespace
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "bindings.h"
#include "module/Tuple.h"
#include "remote/FileTransferError.h"

using namespace pybind11::literals;

namespace {
/// python type of Remote::FileTransferError, owned by the module
PyObject *fileTransferErrorType = nullptr;
} // namespace

void init_connection(py::module_ &m) {
  // c104.FileTransferError(RuntimeError) with the attribute code (V3 plan F2)
  static py::exception<Remote::FileTransferError> fileTransferError(
      m, "FileTransferError", PyExc_RuntimeError);
  fileTransferError.doc() =
      "A file transfer failed. The attribute ``code`` holds the reason this "
      "client found (2 checksum failed, 3 unexpected service, 5 unexpected "
      "name of section) or 0 for every other reason, also when the server "
      "refused.";
  fileTransferErrorType = fileTransferError.ptr();
  py::register_exception_translator([](std::exception_ptr p) {
    try {
      if (p) {
        std::rethrow_exception(p);
      }
    } catch (const Remote::FileTransferError &e) {
      py::object instance = py::reinterpret_steal<py::object>(
          PyObject_CallFunction(fileTransferErrorType, "s", e.what()));
      if (!instance) {
        throw py::error_already_set();
      }
      instance.attr("code") = e.getCode();
      PyErr_SetObject(fileTransferErrorType, instance.ptr());
    }
  });

  py::class_<Remote::Connection, std::shared_ptr<Remote::Connection>>(
      m, "Connection",
      "This class represents connections from a client to a remote server and "
      "provides access to meta-information and containing stations")
      .def_property_readonly(
          "ip", &Remote::Connection::getIP,
          "str: remote terminal units (server) ip (read-only)")
      .def_property_readonly(
          "port", &Remote::Connection::getPort,
          "int: remote terminal units (server) port (read-only)")
      .def_property_readonly(
          "state", &Remote::Connection::getState,
          "c104.ConnectionState: current connection state (read-only)")
      .def_property_readonly("has_stations", &Remote::Connection::hasStations,
                             "bool: test if the remote server has at least one "
                             "station (read-only)")
      .def_property_readonly(
          "stations",
          [](const Remote::Connection &self) {
            return Module::vector_to_tuple(self.getStations());
          },
          "tuple[c104.Station, ...]: all Station objects (read-only)")
      .def_property_readonly(
          "is_connected", &Remote::Connection::isOpen,
          "bool: test if the connection is opened (read-only)")
      .def_property_readonly(
          "is_muted", &Remote::Connection::isMuted,
          "bool: test if the connection is muted (read-only)")
      .def_property_readonly(
          "local_ip",
          [](const Remote::Connection &self) -> std::optional<std::string> {
            auto local = self.getLocalIP();
            if (local.empty()) {
              return std::nullopt;
            }
            return local;
          },
          "str | None: local IPv4 address given to add_connection, None if "
          "the operating system chooses (read-only)")
      .def_property_readonly(
          "local_port", &Remote::Connection::getLocalPort,
          "int: local TCP port given to add_connection, 0 if the operating "
          "system chooses (read-only)")
      .def_property_readonly(
          "is_transmit_buffer_full", &Remote::Connection::isTransmitBufferFull,
          "bool: test if k I frames wait for their acknowledgement, so the "
          "next one cannot be sent now (IEC 60870-5-104 5.5); False while "
          "closed (read-only)")
      .def_property_readonly(
          "is_started", &Remote::Connection::isStarted,
          "bool: test if the connection is open and started, i.e. STARTDT "
          "was confirmed and no STOPDT requested since (read-only)")
      .def_property_readonly(
          "init", &Remote::Connection::getInit,
          "c104.Init: the commands this connection sends after it was "
          "started, as given to add_connection (read-only)")
      .def_property_readonly(
          "redundancy_group",
          [](const Remote::Connection &self) {
            return Module::vector_to_tuple(self.getRedundancyMembers());
          },
          "tuple[c104.Connection, ...]: the members of the redundancy group "
          "of this connection, empty outside a group (read-only)")
      .def(
          "activate", &Remote::Connection::activate,
          R"def(activate(self: c104.Connection, timeout_ms: int = 10000) -> bool

switch the redundancy group of this connection over to this connection (IEC 60870-5-104 10.2)

Sends STOPDT on the started connection of the group and waits for its confirmation, then sends STARTDT on this connection and waits for STARTDT_CON. The Init procedure of this connection runs afterwards, in the background.

Parameters
----------
timeout_ms: int
    how long to wait for each confirmation in milliseconds

Returns
-------
bool
    True if this connection is started

Raises
------
ValueError
    the connection is not in a redundancy group
RuntimeError
    called in a callback, which must not wait; call it from another thread

Example
-------
>>> if backup.activate():
>>>     print("backup carries the data now")
)def",
          "timeout_ms"_a = 10000)
      .def_property(
          "await_activation_termination",
          &Remote::Connection::isAwaitActivationTermination,
          &Remote::Connection::setAwaitActivationTermination,
          "bool: Point.transmit() of a direct command waits for the "
          "activation termination (ACT_TERM) after the ACT_CON, default "
          "False as in v2. Select-and-execute commands always wait for it. "
          "IEC 60870-5-101 7.4.7 requires ACT_TERM for single, double and "
          "regulating step commands in both modes; not every server sends it "
          "in direct mode (c104 before 3.0 did not).")
      .def_property(
          "await_setpoint_termination",
          &Remote::Connection::isAwaitSetpointTermination,
          &Remote::Connection::setAwaitSetpointTermination,
          "bool: set-point commands wait for the activation termination where "
          "commands wait for it (select-and-execute, or direct with "
          "await_activation_termination), default True. ACT_TERM is optional "
          "for set-points (IEC 60870-5-101 7.4.7).")
      .def_property(
          "await_bitstring_termination",
          &Remote::Connection::isAwaitBitstringTermination,
          &Remote::Connection::setAwaitBitstringTermination,
          "bool: bitstring commands (C_BO) wait for the activation "
          "termination when await_activation_termination is True, default "
          "False.")
      .def_property(
          "accept_test_frames", &Remote::Connection::isAcceptTestFrames,
          &Remote::Connection::setAcceptTestFrames,
          "bool: received monitoring and parameter frames with the test bit (T "
          "= 1, IEC 60870-5-101 7.2.3) update the stored value of the point, "
          "default False. Point.on_receive is called for them in any case, "
          "with the point still holding its previous value unless this option "
          "is True; check message.is_test. Before c104 3.0 test frames updated "
          "the point like any other frame.")
      .def_property(
          "reinit_on_end_of_initialization",
          &Remote::Connection::isReinitOnEndOfInitialization,
          &Remote::Connection::setReinitOnEndOfInitialization,
          "bool: repeat the initialization procedure of this connection (init "
          "parameter: interrogation and/or clock synchronization) when a "
          "station reports the end of its initialization (M_EI_NA_1), default "
          "True (IEC 60870-5-101 7.4.5). Client.on_station_initialized is "
          "called first. Only started connections are re-initialized, and a "
          "burst of end of initialization messages queues one "
          "re-initialization at most. False restores the behaviour before "
          "c104 3.0: the callback only.")
      .def_property("originator_address",
                    &Remote::Connection::getOriginatorAddress,
                    &Remote::Connection::setOriginatorAddress,
                    "int: originator address of this connection (0-255)")
      .def_property_readonly(
          "connected_at", &Remote::Connection::getConnectedAt,
          "datetime.datetime | None : datetime of last connection opening, if "
          "connection is open (read-only)")
      .def_property_readonly(
          "disconnected_at", &Remote::Connection::getDisconnectedAt,
          "datetime.datetime | None : datetime of last connection closing, if "
          "connection is closed; None if it is open or was never open "
          "(read-only)")
      .def_property_readonly(
          "protocol_parameters",
          // the view keeps the C++ connection alive via shared_ptr; keep_alive
          // additionally ties the python wrapper's lifetime to the view
          py::cpp_function(&Remote::Connection::getParameters,
                           py::keep_alive<0, 1>()),
          "c104.ProtocolParameters: read and update protocol parameters "
          "(writes are only allowed while the connection is closed)")
      .def("connect", &Remote::Connection::connect,
           R"def(connect(self: c104.Connection) -> None

initiate connection to remote terminal unit (server) in a background thread (non-blocking)

Raises
------
RuntimeError
    the connection was removed from its client

Example
-------
>>> my_connection.connect()
)def")
      .def("disconnect", &Remote::Connection::disconnect,
           R"def(disconnect(self: c104.Connection) -> None

close connection to remote terminal unit (server)

Called from a callback, the call returns at once and the connection is closed afterwards.

Example
-------
>>> my_connection.disconnect()
)def")
      .def("mute", &Remote::Connection::mute,
           R"def(mute(self: c104.Connection) -> bool

tell the remote terminal unit (server) that this connection is muted, prohibit monitoring messages

From this call on no user data is sent on this connection (IEC 60870-5-104 5.3): commands, interrogation, read, clock sync and
test requests return False until **unmute()** was confirmed by the server.

Returns
-------
bool
    True if the connection is open and the request (STOPDT) was sent, False otherwise; the confirmation is not awaited

Example
-------
>>> if not my_connection.mute():
>>>     raise ValueError("Cannot mute connection")
)def",
           py::return_value_policy::copy)
      .def("unmute", &Remote::Connection::unmute,
           R"def(unmute(self: c104.Connection) -> bool

tell the remote terminal unit (server) that this connection is not muted, allow monitoring messages

Returns
-------
bool
    True if the connection is open and the request (STARTDT) was sent, False otherwise; the confirmation is not awaited

Example
-------
>>> if not my_connection.unmute():
>>>     raise ValueError("Cannot unmute connection")
)def",
           py::return_value_policy::copy)
      .def(
          "interrogation", &Remote::Connection::interrogation,
          R"def(interrogation(self: c104.Connection, common_address: int, cause: c104.Cot = c104.Cot.ACTIVATION, qualifier: c104.Qoi = c104.Qoi.STATION, wait_for_response: bool = True) -> bool

send an interrogation command to the remote terminal unit (server)

Parameters
----------
common_address: int
    station common address (1 to 65534; 65535 addresses all stations)
cause: c104.Cot
    cause of transmission
qualifier: c104.Qoi
    qualifier of interrogation
wait_for_response: bool
    block call until command success or failure response received? In a callback only False is possible (RuntimeError otherwise); in a callback of a connection the command is then sent after the callback returned.

Returns
-------
bool
    True if the command was sent and, with wait_for_response, confirmed positively and terminated; False if the connection is not started, the server refused or the response timed out

Raises
------
ValueError
    qualifier is invalid
RuntimeError
    wait_for_response is True in a callback, or the same command is waiting for its response in another thread

Example
-------
>>> if not my_connection.interrogation(common_address=47, cause=c104.Cot.ACTIVATION, qualifier=c104.Qoi.STATION):
>>>     raise ValueError("Cannot send interrogation command")
)def",
          "common_address"_a, "cause"_a = CS101_COT_ACTIVATION,
          "qualifier"_a = QOI_STATION, "wait_for_response"_a = true,
          py::return_value_policy::copy)
      .def(
          "counter_interrogation", &Remote::Connection::counterInterrogation,
          R"def(counter_interrogation(self: c104.Connection, common_address: int, cause: c104.Cot = c104.Cot.ACTIVATION, qualifier: c104.Rqt = c104.Rqt.GENERAL, freeze: c104.Frz = c104.Frz.READ, wait_for_response: bool = True) -> bool

send a counter interrogation command to the remote terminal unit (server)

Parameters
----------
common_address: int
    station common address (1 to 65534; 65535 addresses all stations)
cause: c104.Cot
    cause of transmission
qualifier: c104.Rqt
    what counters are addressed
freeze: c104.Frz
    counter behaviour
wait_for_response: bool
    block call until command success or failure response received? In a callback only False is possible (RuntimeError otherwise); in a callback of a connection the command is then sent after the callback returned.

Returns
-------
bool
    True if the command was sent and, with wait_for_response, confirmed positively and terminated; False if the connection is not started, the server refused or the response timed out

Raises
------
RuntimeError
    wait_for_response is True in a callback, or the same command is waiting for its response in another thread

Example
-------
>>> if not my_connection.counter_interrogation(common_address=47, cause=c104.Cot.ACTIVATION, qualifier=c104.Rqt.GENERAL, freeze=c104.Frz.COUNTER_RESET):
>>>     raise ValueError("Cannot send counter interrogation command")
)def",
          "common_address"_a, "cause"_a = CS101_COT_ACTIVATION,
          "qualifier"_a = CS101_QualifierOfCounterInterrogation::GENERAL,
          "freeze"_a = CS101_FreezeOfCounterInterrogation::READ,
          "wait_for_response"_a = true, py::return_value_policy::copy)
      .def(
          "clock_sync", &Remote::Connection::clockSync,
          R"def(clock_sync(self: c104.Connection, common_address: int, wait_for_response: bool = True, date_time: c104.DateTime | datetime.datetime | None = None) -> bool

send a clock synchronization command to the remote terminal unit (server)

The time is expressed in the timezone of the station (Station.timezone_offset, Station.daylight_saving_time) and encoded
with its options; for the global common address or an unknown station it is sent as UTC.

Parameters
----------
common_address: int
    station common address (1 to 65534; 65535 addresses all stations)
wait_for_response: bool
    block call until command success or failure response received? In a callback only False is possible (RuntimeError otherwise); in a callback of a connection the command is then sent after the callback returned.
date_time: c104.DateTime | datetime.datetime, optional
    time to send; the client's current OS time (taken when the command is sent) if None. A naive datetime is local time.

Returns
-------
bool
    True, if the command was sent (and confirmed positively if wait_for_response), False otherwise

Raises
------
ValueError
    date_time cannot be represented as CP56Time2a (years 2000 to 2099 in the station's timezone)
RuntimeError
    wait_for_response is True in a callback, or the same command is waiting for its response in another thread

Example
-------
>>> if not my_connection.clock_sync(common_address=47):
>>>     raise ValueError("Cannot send clock sync command")
)def",
          "common_address"_a, "wait_for_response"_a = true,
          "date_time"_a = std::nullopt, py::return_value_policy::copy)
      .def(
          "read_directory",
          [](Remote::Connection &self, const std::uint_fast16_t ca,
             const std::uint_fast32_t ioa, const std::uint_fast32_t timeout) {
            auto entries = self.readDirectory(ca, ioa, timeout);
            return Module::vector_to_tuple(entries);
          },
          R"def(read_directory(self: c104.Connection, common_address: int, io_address: int = 0, timeout_ms: int = 10000) -> tuple[c104.FileInfo, ...]

read the file directory of a station (F_SC_NA_1 with cause REQUEST, F_DR_TA_1, IEC 60870-5-101 7.4.11.1)

Parameters
----------
common_address: int
    station common address
io_address: int
    information object address of the directory call
timeout_ms: int
    supervision time of every step in milliseconds

Returns
-------
tuple[c104.FileInfo, ...]
    the entries of the directory

Raises
------
c104.FileTransferError
    the server refused, a checksum failed, a limit was exceeded, the server aborted, the supervision time elapsed or the connection was lost; ``code`` holds the reason this client found (2 checksum failed, 3 unexpected service, 5 unexpected name of section) or 0 for every other reason, also when the server refused

Example
-------
>>> for entry in my_connection.read_directory(common_address=47):
>>>     print(entry.io_address, entry.name_of_file, entry.length)
)def",
          "common_address"_a, "io_address"_a = 0, "timeout_ms"_a = 10000)
      .def(
          "read_file",
          [](Remote::Connection &self, const std::uint_fast16_t ca,
             const std::uint_fast32_t ioa, const std::uint_fast16_t nof,
             const std::uint_fast32_t timeout) {
            auto sections = self.readFile(ca, ioa, nof, timeout);
            py::list list;
            for (const auto &s : sections) {
              list.append(py::bytes(s));
            }
            return list;
          },
          R"def(read_file(self: c104.Connection, common_address: int, io_address: int, name_of_file: int, timeout_ms: int = 10000) -> list[bytes]

read a file from the server (monitor direction, IEC 60870-5-101 7.4.11.2.6): select, call the file, call and acknowledge every section, acknowledge the file

The module checks every section and the file against their checksums and requests a failed section once more before it aborts. A file longer than ``max_file_size`` is not read. The call blocks without holding the GIL; one file transfer per connection at a time.

Parameters
----------
common_address: int
    station common address
io_address: int
    information object address of the file
name_of_file: int
    name of file (1..65535)
timeout_ms: int
    supervision time of every step in milliseconds

Returns
-------
list[bytes]
    the sections of the file (empty for an empty file)

Raises
------
c104.FileTransferError
    the server refused, a checksum failed, a limit was exceeded, the server aborted, the supervision time elapsed or the connection was lost; ``code`` holds the reason this client found (2 checksum failed, 3 unexpected service, 5 unexpected name of section) or 0 for every other reason, also when the server refused

Example
-------
>>> sections = my_connection.read_file(common_address=47, io_address=100, name_of_file=1)
>>> data = b"".join(sections)
)def",
          "common_address"_a, "io_address"_a, "name_of_file"_a,
          "timeout_ms"_a = 10000)
      .def(
          "write_file",
          [](Remote::Connection &self, const std::uint_fast16_t ca,
             const std::uint_fast32_t ioa, const std::uint_fast16_t nof,
             const py::object &sections, const std::uint_fast32_t timeout) {
            std::vector<std::string> list;
            if (py::isinstance<py::bytes>(sections)) {
              auto one = sections.cast<std::string>();
              if (!one.empty()) {
                list.push_back(std::move(one));
              }
            } else {
              list = sections.cast<std::vector<std::string>>();
            }
            return self.writeFile(ca, ioa, nof, list, timeout);
          },
          R"def(write_file(self: c104.Connection, common_address: int, io_address: int, name_of_file: int, sections: list[bytes] | bytes, timeout_ms: int = 10000) -> bool

write a file to the server (control direction, IEC 60870-5-104 7.11): announce the file, send every section with its checksum, send the file checksum

A section the server acknowledges negatively is sent once more before the transfer is aborted. The call blocks without holding the GIL; one file transfer per connection at a time.

Parameters
----------
common_address: int
    station common address
io_address: int
    information object address of the file
name_of_file: int
    name of file (1..65535)
sections: list[bytes] | bytes
    the file as sections (at most 255, none empty, together at most 16777215 octets); bytes is one section, empty bytes an empty file
timeout_ms: int
    supervision time of every step in milliseconds

Returns
-------
bool
    True if the server acknowledged the file positively

Raises
------
ValueError
    more than 255 sections, an empty section or more than 16777215 octets
c104.FileTransferError
    another file transfer of this connection runs

Example
-------
>>> my_connection.write_file(common_address=47, io_address=100, name_of_file=1, sections=[b"first", b"second"])
)def",
          "common_address"_a, "io_address"_a, "name_of_file"_a, "sections"_a,
          "timeout_ms"_a = 10000)
      .def(
          "delete_file", &Remote::Connection::deleteFile,
          R"def(delete_file(self: c104.Connection, common_address: int, io_address: int, name_of_file: int, timeout_ms: int = 10000) -> bool

delete a file on the server (F_SC_NA_1 with SCQ 4, confirmed by file ready)

Parameters
----------
common_address: int
    station common address
io_address: int
    information object address of the file
name_of_file: int
    name of file (1..65535)
timeout_ms: int
    supervision time in milliseconds

Returns
-------
bool
    True if the server confirmed the deletion

Raises
------
c104.FileTransferError
    another file transfer of this connection is running

Example
-------
>>> my_connection.delete_file(common_address=47, io_address=100, name_of_file=1)
)def",
          "common_address"_a, "io_address"_a, "name_of_file"_a,
          "timeout_ms"_a = 10000)
      .def(
          "query_log", &Remote::Connection::queryLog,
          R"def(query_log(self: c104.Connection, common_address: int, io_address: int, name_of_file: int, start: c104.DateTime | datetime.datetime | None = None, stop: c104.DateTime | datetime.datetime | None = None, timeout_ms: int = 10000) -> bool

select the time range of an archive file (QueryLog, F_SC_NB_1, IEC 60870-5-104 8.9); read the file afterwards with read_file

Parameters
----------
common_address: int
    station common address
io_address: int
    information object address of the file
name_of_file: int
    name of file (1..65535)
start: c104.DateTime | datetime.datetime, optional
    start of the range, None for the beginning
stop: c104.DateTime | datetime.datetime, optional
    stop of the range, None for the end
timeout_ms: int
    supervision time in milliseconds

Returns
-------
bool
    True if the server confirmed the range

Raises
------
c104.FileTransferError
    another file transfer of this connection is running
ValueError
    start or stop is outside of the years 2000 to 2099

Example
-------
>>> if my_connection.query_log(common_address=47, io_address=100, name_of_file=3, start=yesterday):
>>>     sections = my_connection.read_file(common_address=47, io_address=100, name_of_file=3)
)def",
          "common_address"_a, "io_address"_a, "name_of_file"_a,
          "start"_a = py::none(), "stop"_a = py::none(), "timeout_ms"_a = 10000)
      .def(
          "on_file_directory", &Remote::Connection::setOnFileDirectoryCallback,
          R"def(on_file_directory(self: c104.Connection, callable: collections.abc.Callable[[c104.Connection, c104.Station, tuple[c104.FileInfo, ...]], None]) -> None

set python callback that receives a file directory the server sends spontaneously (F_DR_TA_1 with cause SPONTANEOUS, IEC 60870-5-101 7.4.11.1.2)

The callable gets the whole directory: a directory that arrives in several messages (entries whose addresses are not
consecutive do not share one) is collected and reported once, when its last entry arrived.

Parameters
----------
callable: collections.abc.Callable[[c104.Connection, c104.Station, tuple[c104.FileInfo, ...]], None]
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
connection: c104.Connection
    connection instance
station: c104.Station
    reporting station (directories of unknown stations are ignored)
entries: tuple[c104.FileInfo, ...]
    all entries of the directory

Callable Returns
----------------
None

Example
-------
>>> def con_on_file_directory(connection: c104.Connection, station: c104.Station, entries: tuple[c104.FileInfo, ...]) -> None:
>>>     print(entries)
>>>
>>> my_connection.on_file_directory(callable=con_on_file_directory)
)def",
          "callable"_a)
      .def_property("max_file_size", &Remote::Connection::getMaxFileSize,
                    &Remote::Connection::setMaxFileSize,
                    "int: largest file in octets that read_file accepts, "
                    "default 1048576 (1 MiB), 1..16777215. Raises ValueError "
                    "outside the range.")
      .def(
          "reset_process", &Remote::Connection::resetProcess,
          R"def(reset_process(self: c104.Connection, common_address: int, qualifier: c104.Qrp = c104.Qrp.GENERAL_RESET, wait_for_response: bool = True) -> bool

send a reset process command (C_RP_NA_1) to the remote terminal unit (server)

After a positive confirmation of a general reset the server may close the connection and announce the reset with an end
of initialization (c104.Coi.REMOTE_RESET) on the next connection (IEC 60870-5-104 7.1).

Parameters
----------
common_address: int
    station common address (1 to 65534; 65535 addresses all stations)
qualifier: c104.Qrp
    kind of reset: GENERAL_RESET or RESET_PENDING_INFO_WITH_TIME_TAG (reset of pending information with time tag)
wait_for_response: bool
    block call until command success or failure response (ACT_CON) received? In a callback only False is possible (RuntimeError otherwise); in a callback of a connection the command is then sent after the callback returned.

Returns
-------
bool
    True, if the command was sent (and confirmed positively if wait_for_response), False otherwise

Raises
------
RuntimeError
    wait_for_response is True in a callback, or the same command is waiting for its response in another thread

Example
-------
>>> if not my_connection.reset_process(common_address=47):
>>>     raise ValueError("Cannot send reset process command")
)def",
          "common_address"_a,
          "qualifier"_a = CS101_QualifierOfResetProcess::GENERAL_RESET,
          "wait_for_response"_a = true, py::return_value_policy::copy)
      .def(
          "test", &Remote::Connection::test,
          R"def(test(self: c104.Connection, common_address: int, with_time: bool = True, wait_for_response: bool = True) -> bool

send a test command to the remote terminal unit (server)
the client's OS time is used

Parameters
----------
common_address: int
    station common address (1 to 65534)
with_time: bool
    deprecated, must be True: the test command without time tag (C_TS_NA_1) is not part of IEC 60870-5-104
wait_for_response: bool
    block call until command success or failure response received? In a callback only False is possible (RuntimeError otherwise); in a callback of a connection the command is then sent after the callback returned.

Returns
-------
bool
    True, if the command was confirmed (or sent, without wait_for_response), False otherwise

Raises
------
ValueError
    if with_time is False
RuntimeError
    wait_for_response is True in a callback, or the same command is waiting for its response in another thread

Example
-------
>>> if not my_connection.test(common_address=47):
>>>     raise ValueError("Cannot send test command")
)def",
          "common_address"_a, "with_time"_a = true,
          "wait_for_response"_a = true, py::return_value_policy::copy)
      .def(
          "add_station", &Remote::Connection::addStation,
          R"def(add_station(self: c104.Connection, common_address: int) -> c104.Station | None

add a station to this connection and return the station object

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
>>> station_1 = my_connection.add_station(common_address=15)
)def",
          "common_address"_a)
      .def(
          "get_station", &Remote::Connection::getStation,
          R"def(get_station(self: c104.Connection, common_address: int) -> c104.Station | None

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
>>> station_14 = my_connection.get_station(common_address=14)
)def",
          "common_address"_a)
      .def(
          "remove_station", &Remote::Connection::removeStation,
          R"def(remove_station(self: c104.Connection, common_address: int) -> bool

removes an existing station from this connection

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
>>> my_connection.remove_station(common_address=12)
)def",
          "common_address"_a)
      .def(
          "on_receive_raw", &Remote::Connection::setOnReceiveRawCallback,
          R"def(on_receive_raw(self: c104.Connection, callable: collections.abc.Callable[[c104.Connection, bytes], None]) -> None

set python callback that will be executed on incoming messages

Parameters
----------
callable: collections.abc.Callable[[c104.Connection, bytes], None]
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
connection: c104.Connection
    connection instance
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
of the owning client are pending (on_receive_raw, on_send_raw, on_state_change, on_unexpected_message and on_file_directory of all its connections
combined), further notifications are dropped and a warning is printed to stderr at most every 10 seconds.

Example
-------
>>> def con_on_receive_raw(connection: c104.Connection, data: bytes) -> None:
>>>     print("-->| {1} [{0}] | CON {2}:{3}".format(data.hex(), c104.explain_bytes(apdu=data), connection.ip, connection.port))
>>>
>>> my_connection.on_receive_raw(callable=con_on_receive_raw)
)def",
          "callable"_a)
      .def(
          "on_receive_asdu", &Remote::Connection::setOnReceiveAsduCallback,
          R"def(on_receive_asdu(self: c104.Connection, callable: collections.abc.Callable[[c104.Connection, bytes], bool]) -> None

set python callback that sees every received ASDU before the connection handles it

The callable gets the octets of the ASDU, from the type identification to the last information object. If it returns
True it claims the ASDU: no point is updated, no point callback and no **on_unexpected_message** is called, and a
command that waits for this ASDU as its confirmation runs into its timeout. If it returns False, raises or returns
anything else, the connection handles the ASDU as without callback.

Frames without ASDU (S and U format) are not shown, see **on_receive_raw**.

Parameters
----------
callable: collections.abc.Callable[[c104.Connection, bytes], bool]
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
connection: c104.Connection
    connection instance
asdu: bytes
    octets of the ASDU

Callable Returns
----------------
bool
    True claims the ASDU, False leaves it to the connection

The callable runs on the communication thread of the connection and blocks it until it returns: no further message
of this connection is handled meanwhile. **Server.stop()**, **Client.stop()** and every call that waits for a response
of the remote side raise a **RuntimeError** in a callable.

Example
-------
>>> def con_on_receive_asdu(connection: c104.Connection, asdu: bytes) -> bool:
>>>     print("-->| {0} | CON {1}:{2}".format(asdu.hex(), connection.ip, connection.port))
>>>     return False
>>>
>>> my_connection.on_receive_asdu(callable=con_on_receive_asdu)
)def",
          "callable"_a)
      .def(
          "send_asdu",
          [](Remote::Connection &self, const py::bytes &asdu) {
            return self.sendAsdu(static_cast<std::string>(asdu));
          },
          R"def(send_asdu(self: c104.Connection, asdu: bytes) -> bool

send the octets of an ASDU as they are

Only the length is checked. Type identification, number of objects, cause of transmission, addresses and the
information objects are sent unchanged, valid or not: this is a tool for conformance and security tests and for
gateways. The connection wraps the ASDU into an I frame and counts the sequence numbers. No answer is awaited.

Called from a callback of a connection, the ASDU is sent after the callback returned and the return value only
says that it is queued.

Parameters
----------
asdu: bytes
    octets of the ASDU, from the type identification on

Returns
-------
bool
    True if the ASDU was sent; False if the connection is not open or the transmit window is full. On a muted connection the ASDU is sent, and the server may close the connection.

Raises
------
ValueError
    the length is below the ASDU header (6 octets with the standard address sizes) or above 249 octets

Example
-------
>>> # station interrogation for common address 47
>>> my_connection.send_asdu(asdu=bytes.fromhex("64 01 06 00 2f 00 00 00 00 14"))
)def",
          "asdu"_a)
      .def(
          "send_raw",
          [](Remote::Connection &self, const py::bytes &frame) {
            return self.sendRaw(static_cast<std::string>(frame));
          },
          R"def(send_raw(self: c104.Connection, frame: bytes) -> bool

write octets to the socket of the connection as they are

Nothing is checked and nothing is counted: start octet, length, control field and ASDU are the caller's business, and
the octets may hold a part of an APDU or several of them. They pass through TLS if the connection uses it and are
shown by **on_send_raw**. The connection only has to be open, also before the data transfer is started. This is a
tool for conformance and security tests.

Warning
-------
The connection does not count the frame. An I format frame leaves both sides with different sequence numbers, the
server then closes the connection (wrong send sequence number) or does so once t1 expired for a frame the
connection never acknowledges. Use **send_asdu** to send an ASDU within the sequence.

Called from a callback of a connection, the octets are written after the callback returned and the return value
only says that they are queued.

Parameters
----------
frame: bytes
    octets to write, 1 to 65535

Returns
-------
bool
    True if all octets were written; False if the connection is not open

Raises
------
ValueError
    the frame is empty or longer than 65535 octets

Example
-------
>>> # test frame activation (U format, TESTFR act)
>>> my_connection.send_raw(frame=bytes.fromhex("68 04 43 00 00 00"))
)def",
          "frame"_a)
      .def(
          "on_send_raw", &Remote::Connection::setOnSendRawCallback,
          R"def(on_send_raw(self: c104.Connection, callable: collections.abc.Callable[[c104.Connection, bytes], None]) -> None

set python callback that will be executed on outgoing message

Parameters
----------
callable: collections.abc.Callable[[c104.Connection, bytes], None]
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
connection: c104.Connection
    connection instance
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
of the owning client are pending (on_receive_raw, on_send_raw, on_state_change, on_unexpected_message and on_file_directory of all its connections
combined), further notifications are dropped and a warning is printed to stderr at most every 10 seconds.

Example
-------
>>> def con_on_send_raw(connection: c104.Connection, data: bytes) -> None:
>>>     print("<--| {1} [{0}] | CON {2}:{3}".format(data.hex(), c104.explain_bytes(apdu=data), connection.ip, connection.port))
>>>
>>> my_connection.on_send_raw(callable=con_on_send_raw)
)def",
          "callable"_a)
      .def(
          "on_state_change", &Remote::Connection::setOnStateChangeCallback,
          R"def(on_state_change(self: c104.Connection, callable: collections.abc.Callable[[c104.Connection, c104.ConnectionState], None]) -> None

set python callback that will be executed on connection state changes

Parameters
----------
callable: collections.abc.Callable[[c104.Connection, c104.ConnectionState], None]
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
connection: c104.Connection
    connection instance
state: c104.ConnectionState
    latest connection state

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
>>> def con_on_state_change(connection: c104.Connection, state: c104.ConnectionState) -> None:
>>>     print("CON {0}:{1} STATE changed to {2}".format(connection.ip, connection.port, state))
>>>
>>> my_connection.on_state_change(callable=con_on_state_change)
)def",
          "callable"_a)
      .def(
          "on_unexpected_message",
          &Remote::Connection::setOnUnexpectedMessageCallback,
          R"def(on_unexpected_message(self: c104.Connection, callable: collections.abc.Callable[[c104.Connection, c104.IncomingMessage, c104.Umc], None]) -> None

set python callback that will be executed on unexpected incoming messages

Parameters
----------
callable: collections.abc.Callable[[c104.Connection, c104.IncomingMessage, c104.Umc], None]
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
connection: c104.Connection
    connection instance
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
of the owning client are pending (on_receive_raw, on_send_raw, on_state_change, on_unexpected_message and on_file_directory of all its connections
combined), further notifications are dropped and a warning is printed to stderr at most every 10 seconds.

Example
-------
>>> def con_on_unexpected_message(connection: c104.Connection, message: c104.IncomingMessage, cause: c104.Umc) -> None:
>>>     print("->?| {1} from STATION CA {0}".format(message.common_address, cause))
>>>
>>> my_connection.on_unexpected_message(callable=con_on_unexpected_message)
)def",
          "callable"_a)
      .def("__repr__", &Remote::Connection::toString);
  ;
}
