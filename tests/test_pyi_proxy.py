"""Proxy with the object API (ticket I8 of the v3 plan).

    master -> front server -> back connection -> outstation (common address 1)
                           \\-> back connection -> outstation (common address 2)

The same chain as examples/proxy_points.py: the points of the outstations appear on the front server at runtime,
python code decides what passes, a command is answered later by a worker thread.
"""

import datetime
import queue
import threading
import time
import unittest

import c104

FRONT_PORT = 25404
BACK_PORTS = {1: 25405, 2: 25406}
COMMANDS = (12, 14)
FORWARDED_CAUSES = (c104.Cot.SPONTANEOUS, c104.Cot.PERIODIC, c104.Cot.BACKGROUND_SCAN, c104.Cot.RETURN_INFO_REMOTE)
RECORDED_AT = datetime.datetime(2026, 12, 17, 8, 15, 30, 250000, tzinfo=datetime.timezone.utc)


def wait_for(predicate, timeout_s=10.0, interval_s=0.05):
    deadline = time.time() + timeout_s
    while time.time() < deadline:
        if predicate():
            return True
        time.sleep(interval_s)
    return False


class Proxy:
    """front server and back connections, linked by callbacks"""

    def __init__(self, allowed):
        self.allowed = allowed
        self.pending: queue.Queue = queue.Queue()
        self.front = c104.Server(ip="127.0.0.1", port=FRONT_PORT)
        self.client = c104.Client()
        self.back: dict[int, c104.Station] = {}
        self.callbacks = [self.on_new_point, self.on_monitor, self.on_command]
        self.client.on_new_point(callable=self.on_new_point)
        for common_address, port in BACK_PORTS.items():
            connection = self.client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.INTERROGATION)
            self.back[common_address] = connection.add_station(common_address=common_address)
            front_station = self.front.add_station(common_address=common_address)
            for io_address in COMMANDS:
                # magic points: the type of the command is whatever the master sends
                self.back[common_address].add_magic_point(io_address=io_address)
                front_station.add_magic_point(io_address=io_address).on_receive(callable=self.on_command)
        self.worker = threading.Thread(target=self.answer_commands, daemon=True)

    def start(self):
        self.worker.start()
        self.client.start()
        self.front.start()

    def stop(self):
        self.pending.put(None)
        self.worker.join(10)
        self.front.stop()
        self.client.stop()

    def on_new_point(self, client: c104.Client, station: c104.Station, io_address: int, point_type: c104.Type) -> None:
        # an outstation reports an object the proxy does not know yet: mirror it on the running front server
        info = c104.Information.from_type(point_type)
        station.add_point(io_address=io_address, info=info).on_receive(callable=self.on_monitor)
        front_station = self.front.get_station(common_address=station.common_address)
        front_station.add_point(io_address=io_address, info=c104.Information.from_type(point_type))

    def on_monitor(
        self, point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
    ) -> c104.ResponseState:
        mirror = self.front.get_station(common_address=message.common_address).get_point(io_address=point.io_address)
        if not self.allowed(message, False):
            return c104.ResponseState.SUCCESS
        # value, quality and time tag pass unchanged; interrogations of the master are answered from this state
        mirror.info = message.info
        if message.cot in FORWARDED_CAUSES:
            mirror.transmit(
                cause=message.cot, test=message.is_test, timestamp=message.info.recorded_at is not None
            )
        return c104.ResponseState.SUCCESS

    def on_command(
        self, point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
    ) -> c104.ResponseState:
        if not self.allowed(message, True):
            return c104.ResponseState.FAILURE
        # answered later by the worker: this callback returns at once
        self.pending.put(message)
        return c104.ResponseState.NONE

    def answer_commands(self):
        while True:
            message = self.pending.get()
            if message is None:
                return
            target = self.back[message.common_address].get_point(io_address=message.io_address)
            target.info = message.info
            confirmed = target.transmit(cause=message.cot, originator=message.originator_address)
            if message.confirm(negative=not confirmed) and confirmed and message.cot == c104.Cot.ACTIVATION:
                message.terminate()


class ProxyChainTest(unittest.TestCase):
    def setUp(self):
        self.lock = threading.Lock()
        self.back_commands = []
        self.master_received = []
        self.accept = {1: c104.ResponseState.SUCCESS, 2: c104.ResponseState.FAILURE}

        def back_on_command(
            point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
        ) -> c104.ResponseState:
            with self.lock:
                self.back_commands.append(
                    (message.common_address, message.type, message.originator_address, point.value)
                )
            return self.accept[message.common_address]

        def master_on_receive(
            point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
        ) -> c104.ResponseState:
            with self.lock:
                self.master_received.append((message.common_address, point.io_address, message.cot, message.info))
            return c104.ResponseState.SUCCESS

        def allowed(message: c104.IncomingMessage, from_master: bool) -> bool:
            # the proxy refuses every command to object 14
            return not (from_master and message.io_address == 14)

        self.callbacks = (back_on_command, master_on_receive, allowed)

        self.outstations = {}
        self.back_points = {}
        for common_address, port in BACK_PORTS.items():
            server = c104.Server(ip="127.0.0.1", port=port)
            station = server.add_station(common_address=common_address)
            self.back_points[common_address] = {
                11: station.add_point(io_address=11, info=c104.SingleInfo(common_address == 1)),
                13: station.add_point(
                    io_address=13,
                    info=c104.ShortInfo(
                        1.5 * common_address, quality=c104.Quality.NonTopical, recorded_at=RECORDED_AT
                    ),
                    timestamped=True,
                ),
            }
            for io_address in COMMANDS:
                station.add_point(io_address=io_address, info=c104.SingleCmd(False)).on_receive(
                    callable=back_on_command
                )
            server.start()
            self.outstations[common_address] = server

        self.proxy = Proxy(allowed)
        self.proxy.start()

        def mirrored():
            # the proxy learned the objects and their state from its interrogation of the outstations
            for common_address in BACK_PORTS:
                station = self.proxy.front.get_station(common_address=common_address)
                for io_address in (11, 13):
                    point = station.get_point(io_address=io_address)
                    if point is None or point.info is None:
                        return False
            return True

        self.assertTrue(wait_for(mirrored))

        self.master = c104.Client()
        self.master.originator_address = 7
        self.connection = self.master.add_connection(ip="127.0.0.1", port=FRONT_PORT, init=c104.Init.NONE)
        self.points = {}
        for common_address in BACK_PORTS:
            station = self.connection.add_station(common_address=common_address)
            self.points[common_address] = {
                11: station.add_point(io_address=11, info=c104.SingleInfo(False)),
                13: station.add_point(io_address=13, info=c104.ShortInfo(0.0), timestamped=True),
                12: station.add_point(io_address=12, info=c104.SingleCmd(True)),
                14: station.add_point(io_address=14, info=c104.SingleCmd(True)),
            }
            for io_address in (11, 13):
                self.points[common_address][io_address].on_receive(callable=master_on_receive)
        self.master.start()
        self.assertTrue(wait_for(lambda: self.connection.is_connected))

    def tearDown(self):
        self.master.stop()
        self.proxy.stop()
        for server in self.outstations.values():
            server.stop()

    def test_interrogation_is_answered_from_the_state_of_the_proxy(self):
        self.assertTrue(self.connection.interrogation(common_address=1))
        self.assertTrue(self.connection.interrogation(common_address=2))
        self.assertTrue(self.points[1][11].value)
        self.assertFalse(self.points[2][11].value)
        self.assertAlmostEqual(self.points[1][13].value, 1.5)
        self.assertAlmostEqual(self.points[2][13].value, 3.0)
        self.assertEqual(self.points[2][13].quality, c104.Quality.NonTopical)
        with self.lock:
            causes = {entry[2] for entry in self.master_received}
        self.assertEqual(causes, {c104.Cot.INTERROGATED_BY_STATION})
        # the outstations were not asked again
        with self.lock:
            self.assertEqual(self.back_commands, [])

    def test_spontaneous_value_passes_with_quality_and_time_tag(self):
        source = self.back_points[2][13]
        source.info = c104.ShortInfo(42.5, quality=c104.Quality.Substituted, recorded_at=RECORDED_AT)
        self.assertTrue(source.transmit(cause=c104.Cot.SPONTANEOUS))

        def arrived():
            with self.lock:
                return [entry for entry in self.master_received if entry[:3] == (2, 13, c104.Cot.SPONTANEOUS)]

        self.assertTrue(wait_for(arrived))
        info = arrived()[0][3]
        self.assertAlmostEqual(info.value, 42.5)
        self.assertEqual(info.quality, c104.Quality.Substituted)
        self.assertEqual(info.recorded_at.value, RECORDED_AT)

    def test_command_is_forwarded_and_answered_later(self):
        self.assertTrue(self.points[1][12].transmit(cause=c104.Cot.ACTIVATION))
        with self.lock:
            # type, originator address of the master and value arrived at the outstation
            self.assertEqual(self.back_commands, [(1, c104.Type.C_SC_NA_1, 7, True)])

    def test_command_refused_by_the_outstation_is_confirmed_negative(self):
        self.assertFalse(self.points[2][12].transmit(cause=c104.Cot.ACTIVATION))
        with self.lock:
            self.assertEqual(len(self.back_commands), 1)

    def test_command_refused_by_the_proxy_never_reaches_the_outstation(self):
        self.assertFalse(self.points[1][14].transmit(cause=c104.Cot.ACTIVATION))
        with self.lock:
            self.assertEqual(self.back_commands, [])
        # the next command passes again
        self.assertTrue(self.points[1][12].transmit(cause=c104.Cot.ACTIVATION))


class DeferredAnswerTest(unittest.TestCase):
    """IncomingMessage.confirm / terminate / peer"""

    def setUp(self):
        self.messages = []

        def on_command(
            point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
        ) -> c104.ResponseState:
            self.messages.append(message)
            return c104.ResponseState.NONE

        def on_monitor(
            point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
        ) -> c104.ResponseState:
            self.messages.append(message)
            return c104.ResponseState.SUCCESS

        self.callbacks = (on_command, on_monitor)
        self.server = c104.Server(ip="127.0.0.1", port=25407)
        station = self.server.add_station(common_address=1)
        self.sv_point = station.add_point(io_address=11, info=c104.SingleInfo(True))
        station.add_point(io_address=12, info=c104.SingleCmd(False)).on_receive(callable=on_command)
        self.server.start()
        self.client = c104.Client()
        self.connection = self.client.add_connection(ip="127.0.0.1", port=25407, init=c104.Init.NONE)
        cl_station = self.connection.add_station(common_address=1)
        self.cl_point = cl_station.add_point(io_address=11, info=c104.SingleInfo(False))
        self.cl_point.on_receive(callable=on_monitor)
        self.cl_command = cl_station.add_point(io_address=12, info=c104.SingleCmd(True))
        self.client.start()
        self.assertTrue(wait_for(lambda: self.connection.is_connected))
        self.assertTrue(wait_for(lambda: self.server.active_connection_count == 1))

    def tearDown(self):
        self.client.stop()
        self.server.stop()

    def command_in_background(self, originator=0):
        result = []
        thread = threading.Thread(
            target=lambda: result.append(self.cl_command.transmit(cause=c104.Cot.ACTIVATION, originator=originator))
        )
        thread.start()
        self.assertTrue(wait_for(lambda: self.messages))
        return thread, result

    def test_positive_confirmation_ends_the_waiting_command(self):
        thread, result = self.command_in_background()
        message = self.messages[0]
        self.assertIs(message.peer, self.server.peers[0])
        time.sleep(0.3)
        self.assertEqual(result, [])  # nothing was confirmed yet
        self.assertTrue(message.confirm())
        thread.join(10)
        self.assertEqual(result, [True])
        self.assertTrue(message.terminate())

    def test_negative_confirmation(self):
        thread, result = self.command_in_background()
        self.assertTrue(self.messages[0].confirm(negative=True))
        thread.join(10)
        self.assertEqual(result, [False])

    def test_originator_of_a_single_command(self):
        thread, result = self.command_in_background(originator=99)
        self.assertEqual(self.messages[0].originator_address, 99)
        self.assertTrue(self.messages[0].confirm())
        thread.join(10)
        self.assertEqual(result, [True])
        # the connection keeps its own originator address
        self.assertEqual(self.client.originator_address, 0)

    def test_answer_after_the_sender_left(self):
        thread, result = self.command_in_background()
        message = self.messages[0]
        self.client.stop()
        thread.join(10)
        self.assertTrue(wait_for(lambda: not message.peer.is_open))
        self.assertFalse(message.confirm())
        self.assertFalse(message.terminate())

    def test_only_commands_received_by_a_server_are_answered(self):
        self.assertTrue(self.sv_point.transmit(cause=c104.Cot.SPONTANEOUS))
        self.assertTrue(wait_for(lambda: self.messages))
        message = self.messages[0]
        self.assertIsNone(message.peer)
        with self.assertRaises(ValueError):
            message.confirm()
        with self.assertRaises(ValueError):
            message.terminate()


if __name__ == "__main__":
    unittest.main()
