"""Calls into c104 from inside its callbacks must return.

lib60870 runs most callbacks on its own threads and holds a lock during some of them. A call back into c104 from
there (send, disconnect, stop, read a property) must never wait for a lock that this thread, or a thread waiting for
this thread, holds. Every callback runs every action once; each callback gets a process of its own, so a deadlock
shows up as a timeout that names the action it stopped in, instead of hanging the test run.

The file is its own child program: ``test_pyi_callback_reentrancy.py --probe <port> <callback>``.
"""

from __future__ import annotations  # callback signatures with "X | None" on python 3.9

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
CHILD_TIMEOUT_S = 120

CALLBACKS = (
    "sv.on_connect",
    "sv.on_receive_raw",
    "sv.on_send_raw",
    "sv.on_clock_sync",
    "sv.on_unexpected_message",
    "sv.on_receive_asdu",
    "sv.on_reset_process",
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
    "cl.pt.on_receive",
    "sv.tls.on_event",
    "cl.tls.on_event",
)


def probe(port: int, callback: str) -> None:
    """child program: run every action inside the first call of `callback`"""
    ca = 47
    state = {"ran": False}
    done = threading.Event()

    def out(text):
        sys.stdout.write(text + "\n")
        sys.stdout.flush()

    def hook(name):
        if callback != name or state["ran"]:
            return
        state["ran"] = True
        for action, function in actions:
            out("ENTER " + action)
            try:
                result = "ok " + repr(function())[:60]
            except BaseException as error:  # a refusal is fine, only a hang is not
                result = "exc " + type(error).__name__ + ": " + str(error)[:100]
            out("RESULT " + action + " " + result)
        done.set()

    server_tls = client_tls = None
    if ".tls." in callback:

        def sv_tls_on_event(
            tls: c104.TransportSecurity, level: c104.TlsEventLevel, code: int, message: str, peer: str
        ) -> None:
            hook("sv.tls.on_event")

        def cl_tls_on_event(
            tls: c104.TransportSecurity, level: c104.TlsEventLevel, code: int, message: str, peer: str
        ) -> None:
            hook("cl.tls.on_event")

        server_tls = c104.TransportSecurity(validate=True, only_known=False)
        server_tls.set_certificate(cert=str(CERTS / "server1.crt"), key=str(CERTS / "server1.key"))
        server_tls.set_ca_certificate(cert=str(CERTS / "ca.crt"))
        server_tls.on_event(callable=sv_tls_on_event)
        client_tls = c104.TransportSecurity(validate=True, only_known=False)
        client_tls.set_certificate(cert=str(CERTS / "client1.crt"), key=str(CERTS / "client1.key"))
        client_tls.set_ca_certificate(cert=str(CERTS / "ca.crt"))
        client_tls.on_event(callable=cl_tls_on_event)

    server = c104.Server(ip="127.0.0.1", port=port, tick_rate_ms=100, transport_security=server_tls)
    sv_station = server.add_station(common_address=ca)
    server.add_station(common_address=48)
    sv_meas = sv_station.add_point(io_address=11, info=c104.ShortInfo(actual=1.0), report_ms=500)
    sv_single = sv_station.add_point(io_address=15, info=c104.SingleInfo(on=False))
    sv_cmd = sv_station.add_point(
        io_address=16, info=c104.SingleCmd(on=True), related_io_address=15, related_io_autoreturn=True
    )
    sv_station.add_point(io_address=99, info=c104.SingleInfo(on=False))
    sv_auto = sv_station.add_point(io_address=12, info=c104.ShortInfo(actual=1.0), report_ms=300)

    client = c104.Client(tick_rate_ms=100, command_timeout_ms=1000, transport_security=client_tls)
    connection = client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.ALL)

    def cl_point(ioa, info):
        station = connection.get_station(common_address=ca) or connection.add_station(common_address=ca)
        return station.get_point(io_address=ioa) or station.add_point(io_address=ioa, info=info)

    def first_peer():
        peers = server.peers
        return peers[0] if peers else None

    testfr_act = bytes.fromhex("680443000000")
    asdu_single = bytes.fromhex("01010300" + "2f00" + "0f0000" + "01")
    asdu_interrogation = bytes.fromhex("64010600" + "2f00" + "000000" + "14")

    def sv_on_timer_extra(point: c104.Point) -> None:
        pass

    # the order matters: what closes or stops something comes last
    actions = (
        (
            "sv_props",
            lambda: (
                server.peers,
                server.open_connection_count,
                server.active_connection_count,
                server.queued_message_count,
                server.has_active_connections,
                server.is_running,
                server.stations,
                server.redundancy_groups,
                server.protocol_parameters.connection_timeout,
                [peer.is_open for peer in server.peers],
            ),
        ),
        (
            "cl_props",
            lambda: (
                connection.is_connected,
                connection.is_muted,
                connection.state,
                connection.is_transmit_buffer_full,
                connection.stations,
                connection.protocol_parameters.connection_timeout,
                client.connections,
                client.open_connection_count,
                client.active_connection_count,
                client.is_running,
                repr(client),
            ),
        ),
        ("sv_transmit", lambda: sv_meas.transmit(cause=c104.Cot.SPONTANEOUS)),
        ("sv_set_value", lambda: setattr(sv_single, "value", True)),
        ("sv_send_raw", lambda: server.send_raw(frame=testfr_act, peer=first_peer())),
        ("sv_send_asdu", lambda: server.send_asdu(asdu=asdu_single)),
        ("sv_send_asdu_peer", lambda: server.send_asdu(asdu=asdu_single, peer=first_peer())),
        ("sv_signal_initialized", lambda: sv_station.signal_initialized(cause=c104.Coi.LOCAL_MANUAL_RESET)),
        ("sv_add_point", lambda: sv_station.add_point(io_address=77, info=c104.SingleInfo(on=False))),
        ("sv_remove_point", lambda: sv_station.remove_point(io_address=99)),
        ("sv_add_station", lambda: server.add_station(common_address=49)),
        ("sv_remove_station", lambda: server.remove_station(common_address=48)),
        ("sv_max_connections", lambda: setattr(server, "max_connections", 5)),
        ("sv_timer", lambda: sv_single.on_timer(callable=sv_on_timer_extra, interval_ms=1000)),
        ("sv_parameter", lambda: setattr(server.protocol_parameters, "connection_timeout", 10)),
        ("sv_start", lambda: server.start()),
        ("cl_originator", lambda: setattr(client, "originator_address", 3)),
        ("cl_send_asdu", lambda: connection.send_asdu(asdu=asdu_interrogation)),
        ("cl_send_raw", lambda: connection.send_raw(frame=testfr_act)),
        ("cl_interrogation", lambda: connection.interrogation(common_address=ca, wait_for_response=False)),
        ("cl_interrogation_wait", lambda: connection.interrogation(common_address=ca, wait_for_response=True)),
        (
            "cl_counter_interrogation",
            lambda: connection.counter_interrogation(common_address=ca, wait_for_response=False),
        ),
        ("cl_clock_sync", lambda: connection.clock_sync(common_address=ca, wait_for_response=False)),
        ("cl_clock_sync_wait", lambda: connection.clock_sync(common_address=ca, wait_for_response=True)),
        ("cl_test", lambda: connection.test(common_address=ca, wait_for_response=False)),
        ("cl_command", lambda: cl_point(16, c104.SingleCmd(on=True)).transmit(cause=c104.Cot.ACTIVATION)),
        ("cl_read", lambda: cl_point(11, c104.ShortInfo(actual=1.0)).read()),
        ("cl_add_station", lambda: connection.add_station(common_address=50)),
        ("cl_add_point", lambda: cl_point(78, c104.SingleInfo(on=False))),
        ("cl_start", lambda: client.start()),
        ("cl_mute", lambda: connection.mute()),
        ("cl_unmute", lambda: connection.unmute()),
        ("cl_disconnect_connect", lambda: (connection.disconnect(), connection.connect())),
        ("cl_reconnect_all", lambda: client.reconnect_all()),
        ("sv_stop_start", lambda: (server.stop(), server.start())),
        ("cl_stop_start", lambda: (client.stop(), client.start())),
        ("cl_disconnect_all", lambda: client.disconnect_all()),
        ("sv_remove_station_used", lambda: server.remove_station(common_address=ca)),
        ("cl_remove_station", lambda: connection.remove_station(common_address=ca)),
        ("cl_remove_connection", lambda: client.remove_connection(ip="127.0.0.1", port=port)),
        ("cl_stop", lambda: client.stop()),
        ("sv_stop", lambda: server.stop()),
    )

    # --- server callbacks ---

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

    server.on_connect(callable=sv_on_connect)
    server.on_receive_raw(callable=sv_on_receive_raw)
    server.on_send_raw(callable=sv_on_send_raw)
    server.on_clock_sync(callable=sv_on_clock_sync)
    server.on_unexpected_message(callable=sv_on_unexpected_message)
    server.on_receive_asdu(callable=sv_on_receive_asdu)
    server.on_reset_process(callable=sv_on_reset_process)
    sv_cmd.on_receive(callable=sv_pt_on_receive)
    sv_meas.on_before_read(callable=sv_pt_on_before_read)
    sv_auto.on_before_auto_transmit(callable=sv_pt_on_before_auto_transmit)
    sv_meas.on_timer(callable=sv_pt_on_timer, interval_ms=300)

    # --- client callbacks ---

    def cl_pt_on_receive(
        point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
    ) -> c104.ResponseState:
        hook("cl.pt.on_receive")
        return c104.ResponseState.SUCCESS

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

    client.on_new_station(callable=cl_on_new_station)
    client.on_new_point(callable=cl_on_new_point)
    client.on_station_initialized(callable=cl_on_station_initialized)
    connection.on_receive_raw(callable=ct_on_receive_raw)
    connection.on_send_raw(callable=ct_on_send_raw)
    connection.on_receive_asdu(callable=ct_on_receive_asdu)
    connection.on_state_change(callable=ct_on_state_change)
    connection.on_unexpected_message(callable=ct_on_unexpected_message)

    # --- drive: trigger every callback until the one under test ran ---

    def quiet(function):
        try:
            return function()
        except BaseException:
            return None

    server.start()
    client.start()

    deadline = time.monotonic() + 15
    step = 0
    while not state["ran"] and time.monotonic() < deadline:
        time.sleep(0.25)
        step += 1
        if not quiet(lambda: connection.is_connected):
            continue
        if step % 4 == 1:
            quiet(lambda: cl_point(16, c104.SingleCmd(on=True)).transmit(cause=c104.Cot.ACTIVATION))
            quiet(lambda: cl_point(11, c104.ShortInfo(actual=1.0)).read())
        if step % 4 == 2:
            quiet(lambda: sv_station.signal_initialized(cause=c104.Coi.LOCAL_MANUAL_RESET))
            quiet(lambda: connection.clock_sync(common_address=ca, wait_for_response=False))
            quiet(lambda: connection.reset_process(common_address=ca, wait_for_response=False))
        if step % 4 == 3:
            # an unknown address for the server, an unexpected cause for the client
            quiet(lambda: connection.send_asdu(asdu=bytes.fromhex("2d010600" + "2f00" + "e70300" + "01")))
            quiet(lambda: server.send_asdu(asdu=bytes.fromhex("01010600" + "2f00" + "0f0000" + "01")))

    if not state["ran"]:
        out("NEVER")
    else:
        # no timeout: the parent ends a child that hangs
        done.wait()
        out("DONE")
    client.stop()
    server.stop()
    out("STOPPED")


def run_child(port: int, callback: str):
    """returns (callback, problem or None, output)"""
    environment = dict(os.environ)
    environment["PYTHONUNBUFFERED"] = "1"
    child = subprocess.Popen(
        [sys.executable, str(Path(__file__).resolve()), "--probe", str(port), callback],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        env=environment,
        text=True,
    )
    try:
        output, _ = child.communicate(timeout=CHILD_TIMEOUT_S)
    except subprocess.TimeoutExpired:
        child.kill()
        output, _ = child.communicate()
        lines = [line for line in output.splitlines() if line.startswith(("ENTER", "RESULT", "DONE"))]
        last = lines[-1] if lines else "before the callback ran"
        return callback, "hangs, last step: " + last, output
    lines = output.splitlines()
    if "NEVER" in lines:
        return callback, "the callback never ran", output
    if child.returncode != 0 or "STOPPED" not in lines:
        return callback, "ended with code {0}".format(child.returncode), output
    return callback, None, output


class CallbackReentrancyTest(unittest.TestCase):
    def test_every_action_returns_in_every_callback(self):
        callbacks = list(CALLBACKS)
        if any(not (CERTS / name).exists() for name in CERT_NAMES):
            callbacks = [name for name in callbacks if ".tls." not in name]
        with ThreadPoolExecutor(max_workers=6) as pool:
            results = list(pool.map(lambda item: run_child(FIRST_PORT + item[0], item[1]), enumerate(callbacks)))
        problems = [
            "{0}: {1}\n{2}".format(callback, problem, "\n".join(output.splitlines()[-12:]))
            for callback, problem, output in results
            if problem
        ]
        self.assertEqual(problems, [], "\n\n".join(problems))


if __name__ == "__main__":
    if len(sys.argv) == 4 and sys.argv[1] == "--probe":
        probe(int(sys.argv[2]), sys.argv[3])
    else:
        unittest.main()
