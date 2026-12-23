"""ASDU access: claim received ASDUs and send octets as they are (ticket I5 of the v3 plan)."""

import threading
import time
import unittest

import c104


def wait_for(predicate, timeout_s=10.0, interval_s=0.05):
    deadline = time.time() + timeout_s
    while time.time() < deadline:
        if predicate():
            return True
        time.sleep(interval_s)
    return False


def asdu(type_id, cot, ca, payload=b"", count=1):
    """type, number of objects, cause, originator, common address (2 octets), payload"""
    return bytes([type_id, count, cot, 0, ca & 0xFF, ca >> 8]) + payload


INTERROGATION = asdu(100, 6, 1, bytes([0, 0, 0, 20]))


class AsduAccessTest(unittest.TestCase):
    def setUp(self):
        self.lock = threading.Lock()
        self.sv_seen = []
        self.cl_seen = []
        self.sv_unexpected = []
        self.cl_unexpected = []
        self.sv_claim = lambda data: False
        self.cl_claim = lambda data: False

        self.server = c104.Server(ip="127.0.0.1", port=25395)
        self.station = self.server.add_station(common_address=1)
        self.point = self.station.add_point(io_address=11, info=c104.SingleInfo(True))
        self.command = self.station.add_point(io_address=12, info=c104.SingleCmd(False))

        def sv_on_receive_asdu(server: c104.Server, peer: c104.Peer, asdu: bytes) -> bool:
            with self.lock:
                self.sv_seen.append((peer, asdu))
            return self.sv_claim(asdu)

        def cl_on_receive_asdu(connection: c104.Connection, asdu: bytes) -> bool:
            with self.lock:
                self.cl_seen.append(asdu)
            return self.cl_claim(asdu)

        def sv_on_unexpected(server: c104.Server, message: c104.IncomingMessage, cause: c104.Umc) -> None:
            with self.lock:
                self.sv_unexpected.append(cause)

        def cl_on_unexpected(connection: c104.Connection, message: c104.IncomingMessage, cause: c104.Umc) -> None:
            with self.lock:
                self.cl_unexpected.append(cause)

        self.callbacks = (sv_on_receive_asdu, cl_on_receive_asdu, sv_on_unexpected, cl_on_unexpected)
        self.server.on_receive_asdu(callable=sv_on_receive_asdu)
        self.server.on_unexpected_message(callable=sv_on_unexpected)
        self.server.start()
        self.client = c104.Client()
        self.connection = self.client.add_connection(ip="127.0.0.1", port=25395, init=c104.Init.NONE)
        self.connection.on_receive_asdu(callable=cl_on_receive_asdu)
        self.connection.on_unexpected_message(callable=cl_on_unexpected)
        self.cl_station = self.connection.add_station(common_address=1)
        self.cl_point = self.cl_station.add_point(io_address=11, info=c104.SingleInfo(False))
        self.cl_command = self.cl_station.add_point(io_address=12, info=c104.SingleCmd(True))
        self.client.start()
        self.assertTrue(wait_for(lambda: self.connection.is_connected))
        self.assertTrue(wait_for(lambda: self.server.active_connection_count == 1))

    def tearDown(self):
        self.client.stop()
        self.server.stop()

    def received(self, where, wanted):
        def check():
            with self.lock:
                return any((item[1] if isinstance(item, tuple) else item) == wanted for item in where)

        return wait_for(check)

    def types(self, where):
        with self.lock:
            return [(item[1] if isinstance(item, tuple) else item)[0] for item in where]

    def test_callbacks_see_the_traffic_and_leave_it_alone(self):
        self.assertTrue(self.cl_command.transmit(cause=c104.Cot.ACTIVATION))
        self.assertIs(self.command.value, True)
        # the server saw the command, the client its confirmation
        sent = asdu(45, 6, 1, bytes([12, 0, 0, 1]))
        self.assertTrue(self.received(self.sv_seen, sent))
        self.assertTrue(self.received(self.cl_seen, asdu(45, 7, 1, bytes([12, 0, 0, 1]))))
        self.assertTrue(self.point.transmit(cause=c104.Cot.SPONTANEOUS))
        self.assertTrue(self.received(self.cl_seen, asdu(1, 3, 1, bytes([11, 0, 0, 1]))))
        self.assertTrue(wait_for(lambda: self.cl_point.value is True))

    def test_claim_on_the_server_suppresses_the_answer(self):
        self.sv_claim = lambda data: True
        self.assertTrue(self.connection.send_asdu(asdu=INTERROGATION))
        self.assertTrue(self.received(self.sv_seen, INTERROGATION))
        command = asdu(45, 6, 1, bytes([12, 0, 0, 1]))
        self.assertTrue(self.connection.send_asdu(asdu=command))
        self.assertTrue(self.received(self.sv_seen, command))
        time.sleep(0.5)
        # no confirmation, no point data, no command executed, nothing unexpected
        # (70: the end of initialization the server sent after the connect)
        self.assertEqual([t for t in self.types(self.cl_seen) if t != 70], [])
        self.assertIs(self.command.value, False)
        with self.lock:
            self.assertEqual(self.sv_unexpected, [])
        # not claimed: the server answers again
        self.sv_claim = lambda data: False
        self.assertTrue(self.connection.send_asdu(asdu=INTERROGATION))
        self.assertTrue(wait_for(lambda: 100 in self.types(self.cl_seen) and 1 in self.types(self.cl_seen)))

    def test_claim_on_the_client_keeps_the_point_untouched(self):
        self.cl_claim = lambda data: data[0] == 1
        self.assertTrue(self.point.transmit(cause=c104.Cot.SPONTANEOUS))
        self.assertTrue(self.received(self.cl_seen, asdu(1, 3, 1, bytes([11, 0, 0, 1]))))
        time.sleep(0.3)
        self.assertIs(self.cl_point.value, False)
        with self.lock:
            self.assertEqual(self.cl_unexpected, [])

    def test_octets_arrive_unchanged(self):
        self.sv_claim = lambda data: True
        self.cl_claim = lambda data: True
        frames = [
            # private range, no information class
            asdu(200, 3, 1, bytes(range(20))),
            # a monitoring type with a cause of the control direction, unknown station
            asdu(1, 6, 77, bytes([11, 0, 0, 1])),
            # no information object at all
            asdu(45, 6, 1, count=0),
            # the largest ASDU
            asdu(250, 3, 1, bytes(243)),
        ]
        for frame in frames:
            with self.subTest(frame=frame[:8].hex()):
                self.assertTrue(self.connection.send_asdu(asdu=frame))
                self.assertTrue(self.received(self.sv_seen, frame))
                self.assertTrue(self.server.send_asdu(asdu=frame))
                self.assertTrue(self.received(self.cl_seen, frame))
        with self.lock:
            self.assertEqual(self.sv_unexpected, [])
            self.assertEqual(self.cl_unexpected, [])

    def test_malformed_asdu_is_sent_and_ends_the_connection(self):
        raw = []

        def sv_on_receive_raw(server: c104.Server, data: bytes) -> None:
            with self.lock:
                raw.append(data)

        self.server.on_receive_raw(callable=sv_on_receive_raw)
        # two short floats announced, three octets delivered
        frame = asdu(13, 3, 1, bytes([11, 0, 0]), count=2)
        self.assertTrue(self.connection.send_asdu(asdu=frame))

        def arrived():
            with self.lock:
                return any(data[6:] == frame for data in raw)

        # the octets went out as they are; the receiver refuses the frame
        # before any ASDU handling and closes the connection
        self.assertTrue(wait_for(arrived))
        self.assertTrue(wait_for(lambda: not self.connection.is_connected))
        with self.lock:
            self.assertEqual([item[1] for item in self.sv_seen], [])

    def test_length_is_checked(self):
        for send in (self.connection.send_asdu, self.server.send_asdu):
            with self.assertRaises(ValueError):
                send(asdu=b"")
            with self.assertRaises(ValueError):
                send(asdu=bytes(5))
            with self.assertRaises(ValueError):
                send(asdu=bytes(250))
            with self.assertRaises(TypeError):
                send(asdu="0101")

    def test_peer(self):
        self.assertTrue(self.connection.send_asdu(asdu=INTERROGATION))
        self.assertTrue(self.received(self.sv_seen, INTERROGATION))
        with self.lock:
            peer = self.sv_seen[0][0]
        self.assertIsInstance(peer, c104.Peer)
        self.assertEqual(peer.ip, "127.0.0.1")
        self.assertGreater(peer.port, 0)
        self.assertTrue(peer.is_open)
        self.assertEqual(repr(peer), f"<104.Peer ip=127.0.0.1, port={peer.port}, is_open=True>")
        self.assertEqual(self.server.peers, (peer,))
        self.assertIs(self.server.peers[0], peer)
        # to this connection only
        frame = asdu(200, 3, 1, b"\x01\x02\x03\x04")
        self.assertTrue(self.server.send_asdu(asdu=frame, peer=peer))
        self.assertTrue(self.received(self.cl_seen, frame))
        # the handle of a closed connection sends nothing
        self.connection.disconnect()
        self.assertTrue(wait_for(lambda: not peer.is_open))
        self.assertEqual(self.server.peers, ())
        self.assertFalse(self.server.send_asdu(asdu=frame, peer=peer))
        self.assertFalse(self.connection.send_asdu(asdu=frame))
        self.assertIn("is_open=False", repr(peer))
        # a new connection is a new peer
        self.connection.connect()
        self.assertTrue(wait_for(lambda: len(self.server.peers) == 1))
        self.assertIsNot(self.server.peers[0], peer)
        self.assertFalse(peer.is_open)

    def test_peer_of_another_server_is_refused(self):
        other = c104.Server(ip="127.0.0.1", port=25396)
        other.start()
        try:
            peer = self.server.peers[0]
            self.assertFalse(other.send_asdu(asdu=INTERROGATION, peer=peer))
        finally:
            other.stop()

    def test_failing_callback_claims_nothing(self):
        def broken(data):
            raise RuntimeError("boom")

        self.sv_claim = broken
        self.cl_claim = lambda data: "yes"
        self.assertTrue(self.cl_command.transmit(cause=c104.Cot.ACTIVATION))
        self.assertIs(self.command.value, True)
        self.assertTrue(self.point.transmit(cause=c104.Cot.SPONTANEOUS))
        self.assertTrue(wait_for(lambda: self.cl_point.value is True))

    def test_server_without_master_queues_nothing(self):
        self.connection.disconnect()
        self.assertTrue(wait_for(lambda: self.server.open_connection_count == 0))
        self.assertFalse(self.server.send_asdu(asdu=INTERROGATION))
        idle = c104.Server(ip="127.0.0.1", port=25396)
        self.assertFalse(idle.send_asdu(asdu=INTERROGATION))
        self.assertEqual(idle.peers, ())

    def test_signature_is_checked(self):
        def wrong(server: c104.Server, asdu: bytes) -> bool:
            return False

        with self.assertRaises(ValueError):
            self.server.on_receive_asdu(callable=wrong)
        with self.assertRaises(ValueError):
            self.connection.on_receive_asdu(callable=self.callbacks[0])


class AsduProxyTest(unittest.TestCase):
    """client -> front server -> back connections -> two servers, selected by common address"""

    def setUp(self):
        self.lock = threading.Lock()
        # two outstations
        self.backs = {}
        for ca, port in ((1, 25397), (2, 25398)):
            server = c104.Server(ip="127.0.0.1", port=port)
            station = server.add_station(common_address=ca)
            station.add_point(io_address=11, info=c104.ShortInfo(ca * 1.5))
            station.add_point(io_address=12, info=c104.SingleCmd(False))
            server.start()
            self.backs[ca] = server

        # the proxy: a server towards the master, a client towards the outstations
        self.front = c104.Server(ip="127.0.0.1", port=25399)
        self.proxy_client = c104.Client()
        self.routes = {}
        self.masters = {}
        self.forwarded = []

        def on_master_asdu(server: c104.Server, peer: c104.Peer, asdu: bytes) -> bool:
            ca = asdu[4] | (asdu[5] << 8)
            route = self.routes.get(ca)
            if route is None:
                return False  # unknown station: the front server answers itself
            with self.lock:
                self.masters[ca] = peer
                self.forwarded.append(("down", ca, asdu[0]))
            return route.send_asdu(asdu=asdu)

        def on_outstation_asdu(connection: c104.Connection, asdu: bytes) -> bool:
            ca = asdu[4] | (asdu[5] << 8)
            with self.lock:
                peer = self.masters.get(ca)
                self.forwarded.append(("up", ca, asdu[0]))
            # spontaneous data goes to every master, an answer to the one who asked
            spontaneous = (asdu[2] & 0x3F) == c104.Cot.SPONTANEOUS.value
            self.front.send_asdu(asdu=asdu, peer=None if spontaneous else peer)
            return True

        self.callbacks = (on_master_asdu, on_outstation_asdu)
        self.front.on_receive_asdu(callable=on_master_asdu)
        for ca, port in ((1, 25397), (2, 25398)):
            route = self.proxy_client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.NONE)
            route.on_receive_asdu(callable=on_outstation_asdu)
            self.routes[ca] = route
        self.front.start()
        self.proxy_client.start()
        self.assertTrue(wait_for(lambda: all(route.is_connected for route in self.routes.values())))

        # the master
        self.client = c104.Client()
        self.connection = self.client.add_connection(ip="127.0.0.1", port=25399, init=c104.Init.NONE)
        self.stations = {ca: self.connection.add_station(common_address=ca) for ca in (1, 2)}
        self.client.start()
        self.assertTrue(wait_for(lambda: self.connection.is_connected))

    def tearDown(self):
        self.client.stop()
        self.proxy_client.stop()
        self.front.stop()
        for server in self.backs.values():
            server.stop()

    def test_interrogation_command_and_spontaneous_through_the_proxy(self):
        # interrogation, answered by the outstation behind the proxy
        for ca in (1, 2):
            self.assertTrue(self.connection.interrogation(common_address=ca))
            point = self.stations[ca].get_point(io_address=11)
            self.assertIsNotNone(point)
            self.assertEqual(point.value, ca * 1.5)
        # a command for the second outstation only
        command = self.stations[2].add_point(io_address=12, info=c104.SingleCmd(True))
        self.assertTrue(command.transmit(cause=c104.Cot.ACTIVATION))
        self.assertIs(self.backs[2].get_station(2).get_point(12).value, True)
        self.assertIs(self.backs[1].get_station(1).get_point(12).value, False)
        # spontaneous value from the first outstation
        source = self.backs[1].get_station(1).get_point(11)
        source.value = 9.5
        self.assertTrue(source.transmit(cause=c104.Cot.SPONTANEOUS))
        self.assertTrue(wait_for(lambda: self.stations[1].get_point(11).value == 9.5))
        # an unknown station is answered by the front server itself
        self.connection.add_station(common_address=3)
        self.assertFalse(self.connection.interrogation(common_address=3))
        with self.lock:
            self.assertIn(("down", 1, 100), self.forwarded)
            self.assertIn(("down", 2, 45), self.forwarded)
            self.assertIn(("up", 2, 45), self.forwarded)
            self.assertIn(("up", 1, 13), self.forwarded)
            self.assertNotIn(("down", 3, 100), self.forwarded)
        # the front server holds no station and no point of its own
        self.assertEqual(self.front.stations, ())


if __name__ == "__main__":
    unittest.main()
