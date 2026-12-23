"""Test command (C_TS_TA_1) against known and unknown stations (ticket D10 of the v3 plan)."""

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


class TestCommandLoopbackTest(unittest.TestCase):
    def setUp(self):
        for port in range(25261, 25269):
            self.server = c104.Server(ip="127.0.0.1", port=port, tick_rate_ms=100)
            self.server.add_station(common_address=5)
            self.client = c104.Client(tick_rate_ms=100, command_timeout_ms=1000)
            self.connection = self.client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.NONE)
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

    def test_known_station(self):
        self.assertTrue(self.connection.test(common_address=5))

    def test_unknown_station_is_refused(self):
        # answered with COT 46 (unknown common address) instead of a confirmation
        self.assertFalse(self.connection.test(common_address=9))


if __name__ == "__main__":
    unittest.main()
