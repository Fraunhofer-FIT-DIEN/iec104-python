"""Redundancy groups of the server, IEC 60870-5-104 clause 10 (ticket G1 of the v3 plan)."""

import threading
import time
import unittest

import c104


def wait_for(predicate, timeout_s=5.0, interval_s=0.05):
    deadline = time.time() + timeout_s
    while time.time() < deadline:
        if predicate():
            return True
        time.sleep(interval_s)
    return False


class RedundancyConfigTest(unittest.TestCase):
    def test_enum(self):
        self.assertEqual(
            sorted(c104.ServerMode.__members__),
            ["CONNECTION_IS_REDUNDANCY_GROUP", "MULTIPLE_REDUNDANCY_GROUPS", "SINGLE_REDUNDANCY_GROUP"],
        )

    def test_default_mode(self):
        server = c104.Server(ip="127.0.0.1", port=25340)
        self.assertEqual(server.mode, c104.ServerMode.CONNECTION_IS_REDUNDANCY_GROUP)
        self.assertEqual(server.redundancy_groups, [])
        with self.assertRaises(ValueError):
            server.add_redundancy_group(name="a", allowed_clients=[])

    def test_groups(self):
        server = c104.Server(ip="127.0.0.1", port=25341, mode=c104.ServerMode.MULTIPLE_REDUNDANCY_GROUPS)
        self.assertEqual(server.mode, c104.ServerMode.MULTIPLE_REDUNDANCY_GROUPS)
        server.add_redundancy_group(name="scada-a", allowed_clients=["10.0.0.1", "10.0.0.2"])
        server.add_redundancy_group(name="rest", allowed_clients=[])
        for name, clients in (("scada-a", ["10.0.0.3"]), ("b", ["10.0.0.1"]), ("b", ["10.0.0"]), ("b", [])):
            with self.assertRaises(ValueError):
                server.add_redundancy_group(name=name, allowed_clients=clients)
        self.assertEqual(server.redundancy_groups, ["scada-a", "rest"])
        server.start()
        try:
            with self.assertRaises(RuntimeError):
                server.add_redundancy_group(name="c", allowed_clients=["10.0.0.4"])
        finally:
            server.stop()


class SingleGroupLoopbackTest(unittest.TestCase):
    def run_mode(self, mode: c104.ServerMode, port: int) -> tuple[bool, list[bool]]:
        received = []
        lock = threading.Lock()

        def on_receive(point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage) -> c104.ResponseState:
            with lock:
                received.append(message.cot == c104.Cot.SPONTANEOUS)
            return c104.ResponseState.SUCCESS

        server = c104.Server(ip="127.0.0.1", port=port, tick_rate_ms=50, mode=mode)
        server.auto_end_of_initialization = False
        sv_point = server.add_station(common_address=5).add_point(io_address=11, type=c104.Type.M_SP_NA_1)
        client = c104.Client(tick_rate_ms=50)
        connection = client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.NONE)
        cl_point = connection.add_station(common_address=5).add_point(io_address=11, type=c104.Type.M_SP_NA_1)
        cl_point.on_receive(callable=on_receive)
        server.start()
        try:
            # raised before any master is connected
            sv_point.value = True
            sent = sv_point.transmit(cause=c104.Cot.SPONTANEOUS)
            client.start()
            self.assertTrue(wait_for(lambda: server.has_active_connections))
            wait_for(lambda: len(received) > 0, 1.5)
            with lock:
                return sent, list(received)
        finally:
            client.stop()
            server.stop()

    def test_single_group_keeps_events(self):
        sent, received = self.run_mode(c104.ServerMode.SINGLE_REDUNDANCY_GROUP, 25342)
        self.assertTrue(sent)
        self.assertEqual(received, [True])

    def test_default_mode_drops_events(self):
        sent, received = self.run_mode(c104.ServerMode.CONNECTION_IS_REDUNDANCY_GROUP, 25343)
        self.assertFalse(sent)
        self.assertEqual(received, [])


if __name__ == "__main__":
    unittest.main()
