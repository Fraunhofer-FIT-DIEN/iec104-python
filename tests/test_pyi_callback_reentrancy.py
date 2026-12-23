"""Calls into c104 from inside its callbacks must return.

lib60870 runs most callbacks on its own threads and holds a lock during some of them. A call back into c104 from
there (send, disconnect, stop, read or write a property) must never wait for a lock that this thread, or a thread
waiting for this thread, holds.

What is evaluated: every callback of the module (CALLBACKS) against every public method and property of Server,
Client, Connection, Station, Point, Peer, ProtocolParameters and TransportSecurity (the actions), in three
topologies: a plain connection, a TLS connection, and a server with redundancy groups whose client holds two
connections in one group. The list of actions is built from the classes themselves, so a new method without an
entry in METHODS, or a new callback without an entry in CALLBACKS, fails the test.

Each run is a process of its own, so a deadlock shows up as a timeout that names the action it stopped in:

* default: one process per topology and callback runs every action in order inside the first call of the callback
* ``C104_REENTRANCY_MATRIX=1``: one process per topology, callback and action, so that no action runs in the state
  an earlier one left behind (all property reads of a callback share one process). This takes about an hour.
  ``C104_REENTRANCY_REPORT=<file>`` writes the result of every single action, ``C104_REENTRANCY_WORKERS=<n>`` sets
  the number of processes at a time.

The file is its own child program: ``test_pyi_callback_reentrancy.py --probe <port> <topology> <callback> <action>``.
"""

from __future__ import annotations  # callback signatures with "X | None" on python 3.9

import datetime
import json
import os
import subprocess
import sys
import threading
import time
import unittest
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import c104

CERTS = Path(__file__).resolve().parent / "certs"
CERT_NAMES = ("ca.crt", "server1.crt", "server1.key", "client1.crt", "client1.key")
FIRST_PORT = 25560
MATRIX_FIRST_PORT = 27000
MATRIX_PORTS = 2000
TIMEOUT_ALL_S = 240
TIMEOUT_ONE_S = 90

TOPOLOGIES = ("plain", "redundancy", "tls")

CALLBACKS = (
    "sv.on_connect",
    "sv.on_receive_raw",
    "sv.on_send_raw",
    "sv.on_clock_sync",
    "sv.on_unexpected_message",
    "sv.on_receive_asdu",
    "sv.on_reset_process",
    "sv.on_parameter_activation",
    "sv.on_late_command",
    "sv.on_file_directory",
    "sv.on_file_request",
    "sv.on_file_announced",
    "sv.on_file_received",
    "sv.on_file_delete",
    "sv.on_file_query",
    "sv.pt.on_receive",
    "sv.pt.on_before_read",
    "sv.pt.on_before_auto_transmit",
    "sv.pt.on_timer",
    "cl.on_new_station",
    "cl.on_new_point",
    "cl.on_station_initialized",
    "ct.on_receive_raw",
    "ct.on_send_raw",
    "ct.on_receive_asdu",
    "ct.on_state_change",
    "ct.on_unexpected_message",
    "ct.on_file_directory",
    "cl.pt.on_receive",
    "cl.pt.on_timer",
    "sv.tls.on_event",
    "cl.tls.on_event",
)

# callbacks that exist in the binding, but are never called on this side
NOT_CALLED = {
    "cl.pt.on_before_read": "server-sided points only",
    "cl.pt.on_before_auto_transmit": "server-sided points only",
}

# class of every role and the prefix of its callbacks
ROLES = {
    "sv": (c104.Server, "sv"),
    "sv.pp": (c104.ProtocolParameters, None),
    "sv.peer": (c104.Peer, None),
    "sv.st": (c104.Station, None),
    "sv.pt": (c104.Point, "sv.pt"),
    "sv.cmd": (c104.Point, "sv.pt"),
    "sv.ctr": (c104.Point, "sv.pt"),
    "cl": (c104.Client, "cl"),
    "ct": (c104.Connection, "ct"),
    "ct.pp": (c104.ProtocolParameters, None),
    "cl.st": (c104.Station, None),
    "cl.pt": (c104.Point, "cl.pt"),
    "cl.cmd": (c104.Point, "cl.pt"),
    "ctb": (c104.Connection, "ct"),  # redundancy only: the second connection of the group
    "sv.tls": (c104.TransportSecurity, "sv.tls"),  # tls only
    "cl.tls": (c104.TransportSecurity, "cl.tls"),  # tls only
}

READ, WRITE, CLOSE = "read", "write", "close"

# in the run of all actions: what closes or stops something comes last, in this order
CLOSE_ORDER = (
    "ct.reset_process",
    "ct.reset_process#wait",
    "ctb.reset_process",
    "ctb.reset_process#wait",
    "ctb.disconnect#connect",
    "ct.disconnect#connect",
    "cl.reconnect_all",
    "sv.stop#start",
    "cl.stop#start",
    "ctb.disconnect",
    "ct.disconnect",
    "cl.disconnect_all",
    "sv.remove_station#used",
    "ctb.remove_station",
    "ct.remove_station",
    "cl.remove_connection",
    "cl.stop",
    "sv.stop",
)

CA = 47
TESTFR_ACT = bytes.fromhex("680443000000")
ASDU_SINGLE = bytes.fromhex("01010300" + "2f00" + "0f0000" + "01")
ASDU_INTERROGATION = bytes.fromhex("64010600" + "2f00" + "000000" + "14")
ASDU_UNKNOWN_COMMAND = bytes.fromhex("2d010600" + "2f00" + "e70300" + "01")
ASDU_UNEXPECTED_CAUSE = bytes.fromhex("01010600" + "2f00" + "0f0000" + "01")


def callback_names(cls: type) -> list[str]:
    return [name for name in sorted(dir(cls)) if name.startswith("on_")]


def build(port: int, topology: str, hook):
    """create server and client, register every callback, return (context, actions)

    hook(name) is called at the start of every callback; actions is a list of (name, kind, function)
    """
    functions = {}  # "sv.on_connect" -> the registered function
    extra = {"sv.pt.on_timer": {"interval_ms": 300}, "cl.pt.on_timer": {"interval_ms": 300}}

    # --- callbacks: pybind11 checks the annotations ---

    def sv_on_connect(server: c104.Server, ip: str) -> bool:
        hook("sv.on_connect")
        return True

    def sv_on_receive_raw(server: c104.Server, data: bytes) -> None:
        hook("sv.on_receive_raw")

    def sv_on_send_raw(server: c104.Server, data: bytes) -> None:
        hook("sv.on_send_raw")

    def sv_on_clock_sync(server: c104.Server, ip: str, date_time: c104.DateTime) -> c104.ResponseState:
        hook("sv.on_clock_sync")
        return c104.ResponseState.SUCCESS

    def sv_on_unexpected_message(server: c104.Server, message: c104.IncomingMessage, cause: c104.Umc) -> None:
        hook("sv.on_unexpected_message")

    def sv_on_receive_asdu(server: c104.Server, peer: c104.Peer, asdu: bytes) -> bool:
        hook("sv.on_receive_asdu")
        return False

    def sv_on_reset_process(server: c104.Server, station: c104.Station | None, qualifier: c104.Qrp) -> c104.ResponseState:
        hook("sv.on_reset_process")
        return c104.ResponseState.SUCCESS

    def sv_on_parameter_activation(server: c104.Server, point: c104.Point, enabled: bool) -> c104.ResponseState:
        hook("sv.on_parameter_activation")
        return c104.ResponseState.SUCCESS

    def sv_on_late_command(server: c104.Server, message: c104.IncomingMessage, delay: datetime.timedelta) -> None:
        hook("sv.on_late_command")

    def sv_on_file_directory(server: c104.Server, station: c104.Station, io_address: int) -> list[c104.FileInfo]:
        hook("sv.on_file_directory")
        return [c104.FileInfo(100, 1, 3)]

    def sv_on_file_request(
        server: c104.Server, station: c104.Station, io_address: int, name_of_file: int
    ) -> list[bytes] | None:
        hook("sv.on_file_request")
        return [b"abc"]

    def sv_on_file_announced(
        server: c104.Server, station: c104.Station, io_address: int, name_of_file: int, length: int
    ) -> bool:
        hook("sv.on_file_announced")
        return True

    def sv_on_file_received(
        server: c104.Server, station: c104.Station, io_address: int, name_of_file: int, sections: list[bytes]
    ) -> c104.ResponseState:
        hook("sv.on_file_received")
        return c104.ResponseState.SUCCESS

    def sv_on_file_delete(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int) -> bool:
        hook("sv.on_file_delete")
        return True

    def sv_on_file_query(
        server: c104.Server,
        station: c104.Station,
        io_address: int,
        name_of_file: int,
        start: c104.DateTime | None,
        stop: c104.DateTime | None,
    ) -> bool:
        hook("sv.on_file_query")
        return True

    def sv_pt_on_receive(
        point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
    ) -> c104.ResponseState:
        hook("sv.pt.on_receive")
        return c104.ResponseState.SUCCESS

    def sv_pt_on_before_read(point: c104.Point) -> None:
        hook("sv.pt.on_before_read")

    def sv_pt_on_before_auto_transmit(point: c104.Point) -> None:
        hook("sv.pt.on_before_auto_transmit")

    def sv_pt_on_timer(point: c104.Point) -> None:
        hook("sv.pt.on_timer")

    def cl_pt_on_receive(
        point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
    ) -> c104.ResponseState:
        hook("cl.pt.on_receive")
        return c104.ResponseState.SUCCESS

    def cl_pt_on_before_read(point: c104.Point) -> None:
        hook("cl.pt.on_before_read")

    def cl_pt_on_before_auto_transmit(point: c104.Point) -> None:
        hook("cl.pt.on_before_auto_transmit")

    def cl_pt_on_timer(point: c104.Point) -> None:
        hook("cl.pt.on_timer")

    def cl_on_new_station(client: c104.Client, connection: c104.Connection, common_address: int) -> None:
        hook("cl.on_new_station")
        connection.add_station(common_address=common_address)

    def cl_on_new_point(client: c104.Client, station: c104.Station, io_address: int, point_type: c104.Type) -> None:
        hook("cl.on_new_point")
        point = station.add_point(io_address=io_address, info=c104.Information.from_type(point_type))
        if point:
            point.on_receive(callable=cl_pt_on_receive)

    def cl_on_station_initialized(client: c104.Client, station: c104.Station, cause: c104.Coi) -> None:
        hook("cl.on_station_initialized")

    def ct_on_receive_raw(connection: c104.Connection, data: bytes) -> None:
        hook("ct.on_receive_raw")

    def ct_on_send_raw(connection: c104.Connection, data: bytes) -> None:
        hook("ct.on_send_raw")

    def ct_on_receive_asdu(connection: c104.Connection, asdu: bytes) -> bool:
        hook("ct.on_receive_asdu")
        return False

    def ct_on_state_change(connection: c104.Connection, state: c104.ConnectionState) -> None:
        hook("ct.on_state_change")

    def ct_on_unexpected_message(connection: c104.Connection, message: c104.IncomingMessage, cause: c104.Umc) -> None:
        hook("ct.on_unexpected_message")

    def ct_on_file_directory(
        connection: c104.Connection, station: c104.Station, entries: tuple[c104.FileInfo, ...]
    ) -> None:
        hook("ct.on_file_directory")

    def sv_tls_on_event(
        tls: c104.TransportSecurity, level: c104.TlsEventLevel, code: int, message: str, peer: str
    ) -> None:
        hook("sv.tls.on_event")

    def cl_tls_on_event(
        tls: c104.TransportSecurity, level: c104.TlsEventLevel, code: int, message: str, peer: str
    ) -> None:
        hook("cl.tls.on_event")

    for name, function in list(locals().items()):
        for prefix in ("sv_pt_", "cl_pt_", "sv_tls_", "cl_tls_", "sv_", "cl_", "ct_"):
            if name.startswith(prefix + "on_"):
                functions[prefix[:-1].replace("_", ".") + "." + name[len(prefix) :]] = function
                break

    def register(target, prefix: str, only=None) -> None:
        """register every callback of the object, or the named ones"""
        for name in only or callback_names(type(target)):
            key = prefix + "." + name
            if key not in NOT_CALLED:
                getattr(target, name)(callable=functions[key], **extra.get(key, {}))

    # --- objects ---

    server_tls = client_tls = None
    if topology == "tls":
        server_tls = c104.TransportSecurity(validate=True, only_known=False)
        server_tls.set_certificate(cert=str(CERTS / "server1.crt"), key=str(CERTS / "server1.key"))
        server_tls.set_ca_certificate(cert=str(CERTS / "ca.crt"))
        register(server_tls, "sv.tls")
        client_tls = c104.TransportSecurity(validate=True, only_known=False)
        client_tls.set_certificate(cert=str(CERTS / "client1.crt"), key=str(CERTS / "client1.key"))
        client_tls.set_ca_certificate(cert=str(CERTS / "ca.crt"))
        register(client_tls, "cl.tls")

    redundant = topology == "redundancy"
    server = c104.Server(
        ip="0.0.0.0" if redundant else "127.0.0.1",
        port=port,
        tick_rate_ms=100,
        transport_security=server_tls,
        mode=c104.ServerMode.MULTIPLE_REDUNDANCY_GROUPS if redundant else c104.ServerMode.CONNECTION_IS_REDUNDANCY_GROUP,
    )
    if redundant:
        server.add_redundancy_group(name="scada", allowed_clients=["10.0.0.1"])
        server.add_redundancy_group(name="rest", allowed_clients=[])
    server.file_transfer_enabled = True
    server.max_command_delay = datetime.timedelta(seconds=2)
    sv_station = server.add_station(common_address=CA)
    sv_meas = sv_station.add_point(io_address=11, info=c104.ShortInfo(actual=1.0), report_ms=500)
    sv_auto = sv_station.add_point(io_address=12, info=c104.ShortInfo(actual=1.0), report_ms=300)
    sv_param = sv_station.add_point(io_address=13, info=c104.ShortInfo(actual=1.0), report_ms=400)
    sv_single = sv_station.add_point(io_address=15, info=c104.SingleInfo(on=False))
    sv_cmd = sv_station.add_point(
        io_address=16, info=c104.SingleCmd(on=True), related_io_address=15, related_io_autoreturn=True
    )
    sv_timed_cmd = sv_station.add_point(io_address=17, info=c104.SingleCmd(on=False), timestamped=True)
    sv_counter = sv_station.add_point(io_address=18, info=c104.BinaryCounterInfo(counter=1))
    sv_station.add_point(io_address=99, info=c104.SingleInfo(on=False))
    # a station the client does not know: on_new_station, on_new_point
    server.add_station(common_address=48).add_point(io_address=21, info=c104.ShortInfo(actual=1.0), report_ms=400)
    server.add_station(common_address=52)

    register(server, "sv")
    register(sv_cmd, "sv.pt", ("on_receive",))
    register(sv_timed_cmd, "sv.pt", ("on_receive",))
    register(sv_meas, "sv.pt", ("on_before_read", "on_timer"))
    register(sv_auto, "sv.pt", ("on_before_auto_transmit",))

    client = c104.Client(tick_rate_ms=100, command_timeout_ms=500, transport_security=client_tls)
    connection = client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.ALL)
    connections = [connection]
    if redundant:
        connections.append(client.add_connection(ip="127.0.0.2", port=port, init=c104.Init.ALL))
        client.add_redundancy_group(connections=connections)
    register(client, "cl")
    for item in connections:
        register(item, "ct")
        cl_station = item.add_station(common_address=CA)
        register(cl_station.add_point(io_address=11, info=c104.ShortInfo(actual=1.0)), "cl.pt", ("on_receive", "on_timer"))
        cl_station.add_point(io_address=13, info=c104.ShortInfo(actual=1.0))
        cl_station.add_point(io_address=16, info=c104.SingleCmd(on=True))
        cl_station.add_point(io_address=17, info=c104.SingleCmd(on=True), timestamped=True)

    def first_peer():
        peers = server.peers
        return peers[0] if peers else None

    def cl_point(ioa: int, of: c104.Connection = connection):
        station = of.get_station(common_address=CA)
        return station.get_point(io_address=ioa) if station else None

    def started():
        """the connection that carries the data"""
        for item in connections:
            if item.is_connected and not item.is_muted and item.is_started:
                return item
        return connection

    resolve = {
        "sv": lambda: server,
        "sv.pp": lambda: server.protocol_parameters,
        "sv.peer": first_peer,
        "sv.st": lambda: sv_station,
        "sv.pt": lambda: sv_meas,
        "sv.cmd": lambda: sv_cmd,
        "sv.ctr": lambda: sv_counter,
        "cl": lambda: client,
        "ct": lambda: connection,
        "ct.pp": lambda: connection.protocol_parameters,
        "cl.st": lambda: connection.get_station(common_address=CA),
        "cl.pt": lambda: cl_point(11),
        "cl.cmd": lambda: cl_point(16),
    }
    if redundant:
        resolve["ctb"] = lambda: connections[1]
    if topology == "tls":
        resolve["sv.tls"] = lambda: server_tls
        resolve["cl.tls"] = lambda: client_tls

    # --- methods: {class: {method: [(variant, kind, function(object, role))]}} ---

    spare_port = port + 20000

    def add_and_remove_connection(o):
        o.add_connection(ip="127.0.0.1", port=spare_port + 3, init=c104.Init.NONE)
        return o.remove_connection(ip="127.0.0.1", port=spare_port + 3)

    def add_group(o):
        a = o.add_connection(ip="127.0.0.1", port=spare_port + 1, init=c104.Init.NONE)
        b = o.add_connection(ip="127.0.0.1", port=spare_port + 2, init=c104.Init.NONE)
        return o.add_redundancy_group(connections=[a, b])

    def add_and_remove_station(o):
        o.add_station(common_address=53)
        return o.remove_station(common_address=53)

    def add_and_remove_point(o):
        o.add_point(io_address=98, info=c104.SingleInfo(on=False))
        return o.remove_point(io_address=98)

    def transmit(o, role):
        command = role.endswith("cmd")
        return o.transmit(cause=c104.Cot.ACTIVATION if command else c104.Cot.SPONTANEOUS)

    methods = {
        c104.Server: {
            "add_redundancy_group": [
                ("", WRITE, lambda o, r: o.add_redundancy_group(name="extra", allowed_clients=["10.9.9.9"]))
            ],
            "add_station": [("", WRITE, lambda o, r: o.add_station(common_address=49))],
            "get_redundancy_group_clients": [
                ("", READ, lambda o, r: [o.get_redundancy_group_clients(name=n) for n in o.redundancy_groups])
            ],
            "get_station": [("", READ, lambda o, r: o.get_station(common_address=CA))],
            "send_asdu": [
                ("", WRITE, lambda o, r: o.send_asdu(asdu=ASDU_SINGLE)),
                ("#peer", WRITE, lambda o, r: o.send_asdu(asdu=ASDU_SINGLE, peer=first_peer())),
            ],
            "send_raw": [("", WRITE, lambda o, r: o.send_raw(frame=TESTFR_ACT, peer=first_peer()))],
            "remove_station": [
                ("", WRITE, lambda o, r: o.remove_station(common_address=52)),
                ("#used", CLOSE, lambda o, r: o.remove_station(common_address=CA)),
            ],
            "start": [("", WRITE, lambda o, r: o.start())],
            "stop": [
                ("", CLOSE, lambda o, r: o.stop()),
                ("#start", CLOSE, lambda o, r: (o.stop(), o.start())),
            ],
            "transmit_batch": [
                (
                    "",
                    WRITE,
                    lambda o, r: o.transmit_batch(batch=c104.Batch(cause=c104.Cot.SPONTANEOUS, points=[sv_meas, sv_auto])),
                )
            ],
        },
        c104.Client: {
            "add_connection": [
                ("", WRITE, lambda o, r: o.add_connection(ip="127.0.0.1", port=spare_port, init=c104.Init.NONE))
            ],
            "add_redundancy_group": [("", WRITE, lambda o, r: add_group(o))],
            "disconnect_all": [("", CLOSE, lambda o, r: o.disconnect_all())],
            "get_connection": [("", READ, lambda o, r: o.get_connection(ip="127.0.0.1", port=port))],
            "reconnect_all": [("", CLOSE, lambda o, r: o.reconnect_all())],
            "remove_connection": [
                ("#spare", WRITE, lambda o, r: add_and_remove_connection(o)),
                ("", CLOSE, lambda o, r: o.remove_connection(ip="127.0.0.1", port=port)),
            ],
            "start": [("", WRITE, lambda o, r: o.start())],
            "stop": [
                ("", CLOSE, lambda o, r: o.stop()),
                ("#start", CLOSE, lambda o, r: (o.stop(), o.start())),
            ],
        },
        c104.Connection: {
            "activate": [("", WRITE, lambda o, r: o.activate(timeout_ms=500))],
            "add_station": [("", WRITE, lambda o, r: o.add_station(common_address=50))],
            "clock_sync": [
                ("", WRITE, lambda o, r: o.clock_sync(common_address=CA, wait_for_response=False)),
                ("#wait", WRITE, lambda o, r: o.clock_sync(common_address=CA, wait_for_response=True)),
            ],
            "connect": [("", WRITE, lambda o, r: o.connect())],
            "counter_interrogation": [
                ("", WRITE, lambda o, r: o.counter_interrogation(common_address=CA, wait_for_response=False)),
                ("#wait", WRITE, lambda o, r: o.counter_interrogation(common_address=CA, wait_for_response=True)),
            ],
            "delete_file": [("", WRITE, lambda o, r: o.delete_file(CA, 100, 2, timeout_ms=500))],
            "disconnect": [
                ("", CLOSE, lambda o, r: o.disconnect()),
                ("#connect", CLOSE, lambda o, r: (o.disconnect(), o.connect())),
            ],
            "get_station": [("", READ, lambda o, r: o.get_station(common_address=CA))],
            "interrogation": [
                ("", WRITE, lambda o, r: o.interrogation(common_address=CA, wait_for_response=False)),
                ("#wait", WRITE, lambda o, r: o.interrogation(common_address=CA, wait_for_response=True)),
            ],
            "mute": [("", WRITE, lambda o, r: o.mute())],
            "query_log": [("", WRITE, lambda o, r: o.query_log(CA, 100, 1, timeout_ms=500))],
            "read_directory": [("", WRITE, lambda o, r: o.read_directory(CA, timeout_ms=500))],
            "read_file": [("", WRITE, lambda o, r: o.read_file(CA, 100, 1, timeout_ms=500))],
            "remove_station": [
                ("#spare", WRITE, lambda o, r: add_and_remove_station(o)),
                ("", CLOSE, lambda o, r: o.remove_station(common_address=CA)),
            ],
            "reset_process": [
                ("", CLOSE, lambda o, r: o.reset_process(common_address=CA, wait_for_response=False)),
                ("#wait", CLOSE, lambda o, r: o.reset_process(common_address=CA, wait_for_response=True)),
            ],
            "send_asdu": [("", WRITE, lambda o, r: o.send_asdu(asdu=ASDU_INTERROGATION))],
            "send_raw": [("", WRITE, lambda o, r: o.send_raw(frame=TESTFR_ACT))],
            "test": [
                ("", WRITE, lambda o, r: o.test(common_address=CA, wait_for_response=False)),
                ("#wait", WRITE, lambda o, r: o.test(common_address=CA, wait_for_response=True)),
            ],
            "unmute": [("", WRITE, lambda o, r: o.unmute())],
            "write_file": [("", WRITE, lambda o, r: o.write_file(CA, 100, 1, b"abc", timeout_ms=500))],
        },
        c104.Station: {
            "add_magic_point": [("", WRITE, lambda o, r: o.add_magic_point(io_address=80))],
            "add_point": [("", WRITE, lambda o, r: o.add_point(io_address=77, info=c104.SingleInfo(on=False)))],
            "get_group": [("", READ, lambda o, r: o.get_group(group=1))],
            "get_point": [("", READ, lambda o, r: o.get_point(io_address=11))],
            "remove_point": [("", WRITE, lambda o, r: add_and_remove_point(o))],
            "signal_initialized": [("", WRITE, lambda o, r: o.signal_initialized(cause=c104.Coi.LOCAL_MANUAL_RESET))],
            "transmit_file_directory": [
                ("", WRITE, lambda o, r: o.transmit_file_directory(entries=[c104.FileInfo(100, 1, 1)]))
            ],
        },
        c104.Point: {
            "cancel_selection": [("", WRITE, lambda o, r: o.cancel_selection())],
            "freeze": [("", WRITE, lambda o, r: o.freeze())],
            "read": [("", WRITE, lambda o, r: o.read())],
            "set_periodic_transmission": [
                ("", WRITE, lambda o, r: o.set_periodic_transmission(enabled=True, wait_for_response=False)),
                ("#wait", WRITE, lambda o, r: o.set_periodic_transmission(enabled=True, wait_for_response=True)),
            ],
            "transmit": [("", WRITE, transmit)],
        },
        c104.TransportSecurity: {
            "add_allowed_remote_certificate": [
                ("", WRITE, lambda o, r: o.add_allowed_remote_certificate(cert=str(CERTS / "client1.crt")))
            ],
            "set_ca_certificate": [("", WRITE, lambda o, r: o.set_ca_certificate(cert=str(CERTS / "ca.crt")))],
            "set_certificate": [
                (
                    "",
                    WRITE,
                    lambda o, r: o.set_certificate(cert=str(CERTS / "server1.crt"), key=str(CERTS / "server1.key")),
                )
            ],
            "set_ciphers": [("", WRITE, lambda o, r: o.set_ciphers(ciphers=[c104.TlsCipher.RSA_WITH_AES_256_CBC_SHA]))],
            "set_hostname_verification": [("", WRITE, lambda o, r: o.set_hostname_verification(hostname=None))],
            "set_renegotiation_time": [("", WRITE, lambda o, r: o.set_renegotiation_time(interval=None))],
            "set_resumption_interval": [("", WRITE, lambda o, r: o.set_resumption_interval(interval=None))],
            "set_version": [("", WRITE, lambda o, r: o.set_version())],
        },
        c104.Peer: {},
        c104.ProtocolParameters: {},
    }

    # --- actions: every public member of every role ---

    def getter(role, name):
        return lambda: getattr(resolve[role](), name)

    def setter(role, name):
        def run():
            target = resolve[role]()
            setattr(target, name, getattr(target, name))

        return run

    def caller(role, function):
        return lambda: function(resolve[role](), role)

    def registrar(role, prefix, name):
        key = prefix + "." + name
        return lambda: getattr(resolve[role](), name)(callable=functions[key], **extra.get(key, {}))

    actions = []
    for role in resolve:
        cls, prefix = ROLES[role]
        for name in sorted(dir(cls)):
            if name.startswith("_"):
                continue
            member = getattr(cls, name)
            if isinstance(member, property):
                actions.append(("get " + role + "." + name, READ, getter(role, name)))
                if member.fset is not None:
                    actions.append(("set " + role + "." + name, WRITE, setter(role, name)))
            elif name.startswith("on_"):
                # replace the callback from inside a callback, also the one that is running
                actions.append((role + "." + name, WRITE, registrar(role, prefix, name)))
            else:
                # KeyError: a public method that this evaluation does not know yet
                for variant, kind, function in methods[cls][name]:
                    actions.append((role + "." + name + variant, kind, caller(role, function)))

    names = [name for name, _, _ in actions]
    unknown = [name for name in CLOSE_ORDER if name not in names and not (name.startswith("ctb.") and not redundant)]
    unordered = [name for name, kind, _ in actions if kind == CLOSE and name not in CLOSE_ORDER]
    if unknown or unordered:
        raise KeyError("CLOSE_ORDER does not match the actions: {0} {1}".format(unknown, unordered))
    rank = {READ: 0, WRITE: 1, CLOSE: 2}
    actions.sort(key=lambda item: (rank[item[1]], CLOSE_ORDER.index(item[0]) if item[1] == CLOSE else 0))

    # --- what makes each callback run; everything else runs by connecting and by periodic reports ---

    def late_command():
        point = cl_point(17, started())
        point.info = c104.SingleCmd(True, recorded_at=datetime.datetime.now(datetime.timezone.utc) - datetime.timedelta(seconds=10))
        point.transmit(cause=c104.Cot.ACTIVATION)

    flip = {"on": False}

    def parameter_activation():
        flip["on"] = not flip["on"]
        cl_point(13, started()).set_periodic_transmission(enabled=flip["on"], wait_for_response=False)

    triggers = {
        "sv.on_clock_sync": lambda: started().clock_sync(common_address=CA, wait_for_response=False),
        "sv.on_unexpected_message": lambda: started().send_asdu(asdu=ASDU_UNKNOWN_COMMAND),
        "sv.on_reset_process": lambda: started().reset_process(common_address=CA, wait_for_response=False),
        "sv.on_parameter_activation": parameter_activation,
        "sv.on_late_command": late_command,
        "sv.on_file_directory": lambda: started().read_directory(CA, timeout_ms=500),
        "sv.on_file_request": lambda: started().read_file(CA, 100, 1, timeout_ms=500),
        "sv.on_file_announced": lambda: started().write_file(CA, 100, 1, b"abc", timeout_ms=500),
        "sv.on_file_received": lambda: started().write_file(CA, 100, 1, b"abc", timeout_ms=500),
        "sv.on_file_delete": lambda: started().delete_file(CA, 100, 1, timeout_ms=500),
        "sv.on_file_query": lambda: started().query_log(CA, 100, 1, timeout_ms=500),
        "sv.pt.on_receive": lambda: cl_point(16, started()).transmit(cause=c104.Cot.ACTIVATION),
        "sv.pt.on_before_read": lambda: cl_point(11, started()).read(),
        "cl.on_station_initialized": lambda: sv_station.signal_initialized(cause=c104.Coi.LOCAL_MANUAL_RESET),
        "ct.on_unexpected_message": lambda: server.send_asdu(asdu=ASDU_UNEXPECTED_CAUSE),
        "ct.on_file_directory": lambda: sv_station.transmit_file_directory(entries=[c104.FileInfo(100, 1, 1)]),
    }

    context = {
        "server": server,
        "client": client,
        "connections": connections,
        "triggers": triggers,
        "sv_single": sv_single,
    }
    return context, actions


def callbacks_of(topology: str) -> list[str]:
    return [name for name in CALLBACKS if topology == "tls" or ".tls." not in name]


def probe(port: int, topology: str, callback: str, selector: str) -> None:
    """child program: run the selected actions inside the first call of `callback`"""
    state = {"ran": False}
    done = threading.Event()
    selected = []

    def out(text):
        sys.stdout.write(text + "\n")
        sys.stdout.flush()

    def hook(name):
        if callback != name or state["ran"]:
            return
        state["ran"] = True
        for action, _, function in selected:
            out("ENTER " + action)
            try:
                result = "ok " + repr(function())[:60]
            except BaseException as error:  # a refusal is fine, only a hang is not
                result = "exc " + type(error).__name__ + ": " + str(error)[:100]
            out("RESULT " + action + " " + result.replace("\n", " "))
        done.set()

    context, actions = build(port, topology, hook)
    if selector == "all":
        selected.extend(actions)
    elif selector == "reads":
        selected.extend(item for item in actions if item[1] == READ)
    else:
        selected.extend(item for item in actions if item[0] == selector)
    if not selected:
        out("NOACTION")
        return

    server, client, connections = context["server"], context["client"], context["connections"]
    trigger = context["triggers"].get(callback)

    def quiet(function):
        try:
            return function()
        except BaseException:
            return None

    server.start()
    client.start()

    deadline = time.monotonic() + 20
    while not state["ran"] and time.monotonic() < deadline:
        time.sleep(0.2)
        if trigger and any(quiet(lambda: item.is_connected) for item in connections):
            quiet(trigger)

    if not state["ran"]:
        out("NEVER")
    else:
        # no timeout: the parent ends a child that hangs
        done.wait()
        out("DONE")
    client.stop()
    server.stop()
    out("STOPPED")


def list_actions(topology: str) -> list[tuple[str, str]]:
    _, actions = build(FIRST_PORT, topology, lambda name: None)
    return [(name, kind) for name, kind, _ in actions]


def run_child(port: int, topology: str, callback: str, selector: str):
    """returns (topology, callback, selector, problem or None, output)"""
    environment = dict(os.environ)
    environment["PYTHONUNBUFFERED"] = "1"
    child = subprocess.Popen(
        [sys.executable, str(Path(__file__).resolve()), "--probe", str(port), topology, callback, selector],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        env=environment,
        text=True,
    )
    try:
        output, _ = child.communicate(timeout=TIMEOUT_ALL_S if selector == "all" else TIMEOUT_ONE_S)
    except subprocess.TimeoutExpired:
        child.kill()
        output, _ = child.communicate()
        lines = [line for line in output.splitlines() if line.startswith(("ENTER", "RESULT", "DONE"))]
        last = lines[-1] if lines else "before the callback ran"
        return topology, callback, selector, "hangs, last step: " + last, output
    lines = output.splitlines()
    problem = None
    if "NEVER" in lines:
        problem = "the callback never ran"
    elif "NOACTION" in lines:
        problem = "no such action"
    elif child.returncode != 0 or "STOPPED" not in lines:
        problem = "ended with code {0}".format(child.returncode)
    return topology, callback, selector, problem, output


def have_certificates() -> bool:
    return all((CERTS / name).exists() for name in CERT_NAMES)


class CallbackReentrancyTest(unittest.TestCase):
    def topologies(self):
        return [name for name in TOPOLOGIES if name != "tls" or have_certificates()]

    def run_jobs(self, jobs, first_port, ports, workers):
        """jobs: list of (topology, callback, selector)"""

        def run(item):
            index, (topology, callback, selector) = item
            return run_child(first_port + index % ports, topology, callback, selector)

        with ThreadPoolExecutor(max_workers=workers) as pool:
            results = list(pool.map(run, enumerate(jobs)))
        report = os.environ.get("C104_REENTRANCY_REPORT")
        if report:
            with open(report, "w", encoding="utf-8") as file:
                for topology, callback, selector, problem, output in results:
                    entry = {"topology": topology, "callback": callback, "selector": selector, "problem": problem}
                    entry["results"] = [line[7:] for line in output.splitlines() if line.startswith("RESULT ")]
                    if problem:
                        entry["output"] = output.splitlines()[-30:]
                    file.write(json.dumps(entry) + "\n")
        problems = [
            "{0} {1} {2}: {3}\n{4}".format(topology, callback, selector, problem, "\n".join(output.splitlines()[-12:]))
            for topology, callback, selector, problem, output in results
            if problem
        ]
        self.assertEqual(problems, [], "\n\n".join(problems[:20]))

    def test_every_callback_is_evaluated(self):
        """every on_... method of the module belongs to a role and is in CALLBACKS or NOT_CALLED"""
        prefixes = {}
        for cls, prefix in ROLES.values():
            if prefix:
                prefixes.setdefault(cls, set()).add(prefix)
        expected = set()
        for name in dir(c104):
            cls = getattr(c104, name)
            if isinstance(cls, type) and callback_names(cls):
                self.assertIn(cls, prefixes, "class with callbacks without a role: " + name)
                for prefix in prefixes[cls]:
                    expected.update(prefix + "." + callback for callback in callback_names(cls))
        self.assertEqual(expected, set(CALLBACKS) | set(NOT_CALLED))
        self.assertEqual(set(CALLBACKS) & set(NOT_CALLED), set())

    def test_every_member_is_an_action(self):
        """build() raises for a public method without an entry; every role class is covered in some topology"""
        covered = set()
        for topology in self.topologies():
            actions = list_actions(topology)
            self.assertEqual(len(actions), len(set(actions)))
            for name, _ in actions:
                member = name.split(" ")[-1]
                covered.add(member.split(".on_")[0] if ".on_" in member else member.rsplit(".", 1)[0])
        expected = {role for role in ROLES if have_certificates() or ".tls" not in role}
        self.assertEqual(expected - covered, set())

    def test_every_action_returns_in_every_callback(self):
        if os.environ.get("C104_REENTRANCY_MATRIX"):
            self.skipTest("the matrix covers it")
        jobs = [(topology, callback, "all") for topology in self.topologies() for callback in callbacks_of(topology)]
        workers = int(os.environ.get("C104_REENTRANCY_WORKERS", "8"))
        self.run_jobs(jobs, FIRST_PORT, 200, workers)

    @unittest.skipUnless(os.environ.get("C104_REENTRANCY_MATRIX"), "set C104_REENTRANCY_MATRIX=1 for the full matrix")
    def test_matrix_of_every_single_action_in_every_callback(self):
        only = os.environ.get("C104_REENTRANCY_TOPOLOGY")
        jobs = []
        for topology in self.topologies():
            if only and topology != only:
                continue
            selectors = ["reads"] + [name for name, kind in list_actions(topology) if kind != READ]
            for callback in callbacks_of(topology):
                jobs.extend((topology, callback, selector) for selector in selectors)
        workers = int(os.environ.get("C104_REENTRANCY_WORKERS", "16"))
        self.run_jobs(jobs, MATRIX_FIRST_PORT, MATRIX_PORTS, workers)


if __name__ == "__main__":
    if len(sys.argv) == 6 and sys.argv[1] == "--probe":
        probe(int(sys.argv[2]), sys.argv[3], sys.argv[4], sys.argv[5])
    elif len(sys.argv) == 3 and sys.argv[1] == "--list":
        print(json.dumps(list_actions(sys.argv[2])))
    else:
        unittest.main()
