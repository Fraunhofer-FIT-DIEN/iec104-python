"""Maximum delay of time-tagged commands on the server side (ticket D9 of the v3 plan)."""

import datetime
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


class CommandDelayDefaultsTest(unittest.TestCase):
    def test_defaults(self):
        server = c104.Server(ip="127.0.0.1", port=25250)
        self.assertIsNone(server.max_command_delay)
        self.assertFalse(server.require_command_time_tag)
        server.max_command_delay = datetime.timedelta(seconds=2)
        self.assertEqual(server.max_command_delay, datetime.timedelta(seconds=2))
        server.max_command_delay = None
        self.assertIsNone(server.max_command_delay)
        with self.assertRaises(ValueError):
            server.max_command_delay = datetime.timedelta(0)
        with self.assertRaises(ValueError):
            server.max_command_delay = datetime.timedelta(seconds=-1)


class CommandDelayLoopbackTest(unittest.TestCase):
    def setUp(self):
        self.late = []
        self.received = []
        self.lock = threading.Lock()

        def on_late_command(server: c104.Server, message: c104.IncomingMessage, delay: datetime.timedelta) -> None:
            with self.lock:
                self.late.append((message.io_address, delay))

        def on_receive(point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage) -> c104.ResponseState:
            with self.lock:
                self.received.append(point.io_address)
            return c104.ResponseState.SUCCESS

        for port in range(25251, 25259):
            self.server = c104.Server(ip="127.0.0.1", port=port, tick_rate_ms=100)
            self.server.max_command_delay = datetime.timedelta(seconds=2)
            self.server.on_late_command(callable=on_late_command)
            sv_point = self.server.add_station(common_address=5).add_point(
                io_address=1, info=c104.SingleCmd(False), timestamped=True
            )
            sv_point.on_receive(callable=on_receive)
            self.client = c104.Client(tick_rate_ms=100, command_timeout_ms=1000)
            self.connection = self.client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.NONE)
            self.point = self.connection.add_station(common_address=5).add_point(
                io_address=1, info=c104.SingleCmd(True), timestamped=True
            )
            self.server.start()
            self.client.start()
            if wait_for(lambda: self.connection.is_connected, 3.0):
                return
            self.stop()
        self.fail("no loopback connection")

    def stop(self):
        self.client.stop()
        self.server.stop()

    def tearDown(self):
        self.stop()

    def command(self, age: datetime.timedelta):
        now = datetime.datetime.now(datetime.timezone.utc)
        self.point.info = c104.SingleCmd(True, recorded_at=now - age)
        return self.point.transmit(cause=c104.Cot.ACTIVATION)

    def test_in_time(self):
        self.assertTrue(self.command(datetime.timedelta(0)))
        self.assertEqual(self.received, [1])
        self.assertEqual(self.late, [])

    def test_late_command_is_dropped_and_reported(self):
        # no answer at all: the client times out
        self.assertFalse(self.command(datetime.timedelta(seconds=10)))
        self.assertTrue(wait_for(lambda: len(self.late) == 1, 3.0))
        ioa, delay = self.late[0]
        self.assertEqual(ioa, 1)
        self.assertGreaterEqual(delay, datetime.timedelta(seconds=9))
        self.assertEqual(self.received, [])

    def test_future_command_is_dropped(self):
        self.assertFalse(self.command(datetime.timedelta(seconds=-10)))
        self.assertTrue(wait_for(lambda: len(self.late) == 1, 3.0))
        self.assertLess(self.late[0][1], datetime.timedelta(0))

    def test_strict_mode(self):
        self.server.require_command_time_tag = True
        self.assertTrue(self.command(datetime.timedelta(0)))
        self.point.timestamped = False
        self.assertFalse(self.point.transmit(cause=c104.Cot.ACTIVATION))
        self.assertEqual(self.received, [1])


if __name__ == "__main__":
    unittest.main()
