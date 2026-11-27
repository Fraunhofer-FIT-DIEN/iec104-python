"""Test bit (T) in monitor direction (ticket E5 of the v3 plan)."""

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


class TestBitTest(unittest.TestCase):
    def setUp(self):
        self.messages = []
        self.lock = threading.Lock()

        def on_receive(point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage) -> c104.ResponseState:
            with self.lock:
                self.messages.append((message.is_test, point.value))
            return c104.ResponseState.SUCCESS

        for port in range(25301, 25309):
            self.server = c104.Server(ip="127.0.0.1", port=port, tick_rate_ms=50)
            sv_station = self.server.add_station(common_address=5)
            self.sv_point = sv_station.add_point(io_address=1, info=c104.SingleInfo(False))
            self.sv_second = sv_station.add_point(io_address=2, info=c104.SingleInfo(False))
            self.client = c104.Client(tick_rate_ms=50)
            self.connection = self.client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.NONE)
            cl_station = self.connection.add_station(common_address=5)
            self.cl_point = cl_station.add_point(io_address=1, info=c104.SingleInfo(False))
            self.cl_point.on_receive(callable=on_receive)
            self.cl_second = cl_station.add_point(io_address=2, info=c104.SingleInfo(False))
            self.cl_command = cl_station.add_point(io_address=3, info=c104.SingleCmd(True))
            self.server.start()
            self.client.start()
            if wait_for(lambda: self.connection.is_connected, 3.0):
                return
            self.client.stop()
            self.server.stop()
        self.fail("no loopback connection")

    def tearDown(self):
        self.client.stop()
        self.server.stop()

    def test_default_keeps_value(self):
        self.assertFalse(self.connection.accept_test_frames)
        self.sv_point.value = True
        self.assertTrue(self.sv_point.transmit(cause=c104.Cot.SPONTANEOUS, test=True))
        self.assertTrue(wait_for(lambda: len(self.messages) == 1, 3.0))
        # on_receive sees the test frame, the point keeps its value
        self.assertEqual(self.messages[0], (True, False))
        self.assertFalse(self.cl_point.value)
        # the same value without test bit is stored
        self.assertTrue(self.sv_point.transmit(cause=c104.Cot.SPONTANEOUS))
        self.assertTrue(wait_for(lambda: len(self.messages) == 2, 3.0))
        self.assertEqual(self.messages[1], (False, True))
        self.assertTrue(self.cl_point.value)

    def test_accepted_when_enabled(self):
        self.connection.accept_test_frames = True
        self.sv_point.value = True
        self.assertTrue(self.sv_point.transmit(cause=c104.Cot.SPONTANEOUS, test=True))
        self.assertTrue(wait_for(lambda: len(self.messages) == 1, 3.0))
        self.assertEqual(self.messages[0], (True, True))
        self.assertTrue(self.cl_point.value)

    def test_batch(self):
        self.sv_second.value = True
        batch = c104.Batch(cause=c104.Cot.SPONTANEOUS, points=[self.sv_second], test=True)
        self.assertTrue(batch.is_test)
        self.assertFalse(c104.Batch(cause=c104.Cot.SPONTANEOUS).is_test)
        self.assertTrue(self.server.transmit_batch(batch))
        time.sleep(0.5)
        self.assertFalse(self.cl_second.value)

    def test_not_for_commands(self):
        with self.assertRaises(ValueError):
            self.cl_command.transmit(cause=c104.Cot.ACTIVATION, test=True)


if __name__ == "__main__":
    unittest.main()
