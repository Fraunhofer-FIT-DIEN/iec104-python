"""Reset process command C_RP_NA_1 (ticket D5 of the v3 plan)."""

from __future__ import annotations  # callback signatures with "X | None" on python 3.9

import sys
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


class QrpEnumTest(unittest.TestCase):
    def test_values(self):
        self.assertEqual(c104.Qrp.NOT_USED.value, 0)
        self.assertEqual(c104.Qrp.GENERAL_RESET.value, 1)
        self.assertEqual(c104.Qrp.RESET_PENDING_INFO_WITH_TIME_TAG.value, 2)


class ResetProcessLoopbackTest(unittest.TestCase):
    def setUp(self):
        self.calls = []
        self.inits = []
        self.lock = threading.Lock()
        for port in range(25220, 25228):
            self.server = c104.Server(ip="127.0.0.1", port=port, tick_rate_ms=100)
            self.server.auto_end_of_initialization = False  # only the reset announcement (D8)
            self.server.add_station(common_address=5)
            self.server.add_station(common_address=6)
            self.client = c104.Client(tick_rate_ms=100, command_timeout_ms=3000)
            self.client.on_station_initialized(callable=self.on_init)
            self.connection = self.client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.NONE)
            self.connection.add_station(common_address=5)
            self.connection.add_station(common_address=6)
            self.server.start()
            self.client.start()
            if wait_for(lambda: self.connection.is_connected, 3.0):
                return
            self.stop()
        self.fail("no loopback connection")

    def on_init(self, client: c104.Client, station: c104.Station, cause: c104.Coi) -> None:
        with self.lock:
            self.inits.append((station.common_address, cause))

    def handler(self, answer):
        def on_reset(server: c104.Server, station: c104.Station | None, qualifier: c104.Qrp) -> c104.ResponseState:
            with self.lock:
                self.calls.append((None if station is None else station.common_address, qualifier))
            if isinstance(answer, Exception):
                raise answer
            return answer

        return on_reset

    def stop(self):
        self.client.stop()
        self.server.stop()

    def tearDown(self):
        self.stop()

    def test_no_callback_refused(self):
        self.assertFalse(self.connection.reset_process(common_address=5))
        self.assertTrue(self.connection.is_connected)

    def test_pending_info_accepted_keeps_connection(self):
        self.server.on_reset_process(callable=self.handler(c104.ResponseState.SUCCESS))
        self.assertTrue(
            self.connection.reset_process(common_address=5, qualifier=c104.Qrp.RESET_PENDING_INFO_WITH_TIME_TAG)
        )
        self.assertEqual(self.calls, [(5, c104.Qrp.RESET_PENDING_INFO_WITH_TIME_TAG)])
        time.sleep(0.5)
        self.assertTrue(self.connection.is_connected)
        self.assertEqual(self.inits, [])

    def test_failure_refused(self):
        self.server.on_reset_process(callable=self.handler(c104.ResponseState.FAILURE))
        self.assertFalse(self.connection.reset_process(common_address=5))
        self.assertEqual(self.calls, [(5, c104.Qrp.GENERAL_RESET)])
        self.assertTrue(self.connection.is_connected)

    def test_raising_callback_refused_and_kept(self):
        self.server.on_reset_process(callable=self.handler(RuntimeError("reset failed")))
        unraisable = []
        previous = sys.unraisablehook
        sys.unraisablehook = lambda u: unraisable.append(u)
        try:
            self.assertFalse(self.connection.reset_process(common_address=5))
            self.assertFalse(self.connection.reset_process(common_address=5))
        finally:
            sys.unraisablehook = previous
        # refused twice, the callable stays registered
        self.assertEqual(len(self.calls), 2)
        self.assertEqual(len(unraisable), 2)

    def test_not_used_qualifier_refused_without_callback_call(self):
        self.server.on_reset_process(callable=self.handler(c104.ResponseState.SUCCESS))
        self.assertFalse(self.connection.reset_process(common_address=5, qualifier=c104.Qrp.NOT_USED))
        self.assertEqual(self.calls, [])

    def test_unknown_station_refused(self):
        self.server.on_reset_process(callable=self.handler(c104.ResponseState.SUCCESS))
        self.assertFalse(self.connection.reset_process(common_address=9))
        self.assertEqual(self.calls, [])

    def test_general_reset_closes_and_announces(self):
        self.server.on_reset_process(callable=self.handler(c104.ResponseState.SUCCESS))
        self.assertTrue(self.connection.reset_process(common_address=5))
        self.assertEqual(self.calls, [(5, c104.Qrp.GENERAL_RESET)])
        # the server closes the connection, the client reconnects and the
        # station announces the remote reset once
        self.assertTrue(wait_for(lambda: len(self.inits) >= 1, 15.0))
        time.sleep(0.3)
        self.assertEqual(self.inits, [(5, c104.Coi.REMOTE_RESET)])

    def test_global_general_reset(self):
        self.server.on_reset_process(callable=self.handler(c104.ResponseState.SUCCESS))
        self.assertTrue(self.connection.reset_process(common_address=0xFFFF))
        self.assertEqual(self.calls, [(None, c104.Qrp.GENERAL_RESET)])
        self.assertTrue(wait_for(lambda: len(self.inits) >= 2, 15.0))
        time.sleep(0.3)
        self.assertEqual(sorted(self.inits), [(5, c104.Coi.REMOTE_RESET), (6, c104.Coi.REMOTE_RESET)])


if __name__ == "__main__":
    unittest.main()
