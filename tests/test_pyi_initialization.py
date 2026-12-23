"""End of initialization handling of server and client (ticket D8 of the v3 plan)."""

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


class InitializationDefaultsTest(unittest.TestCase):
    def test_defaults(self):
        server = c104.Server(ip="127.0.0.1", port=25240)
        self.assertTrue(server.auto_end_of_initialization)
        server.auto_end_of_initialization = False
        self.assertFalse(server.auto_end_of_initialization)
        connection = c104.Client().add_connection(ip="127.0.0.1", port=25240)
        self.assertTrue(connection.reinit_on_end_of_initialization)
        connection.reinit_on_end_of_initialization = False
        self.assertFalse(connection.reinit_on_end_of_initialization)


class InitializationLoopbackTest(unittest.TestCase):
    def start(self, auto_end_of_initialization):
        self.causes = []
        self.lock = threading.Lock()

        def on_initialized(client: c104.Client, station: c104.Station, cause: c104.Coi) -> None:
            with self.lock:
                self.causes.append((station.common_address, cause))

        for port in range(25241, 25249):
            self.server = c104.Server(ip="127.0.0.1", port=port, tick_rate_ms=100)
            self.server.auto_end_of_initialization = auto_end_of_initialization
            self.sv_station = self.server.add_station(common_address=5)
            self.sv_point = self.sv_station.add_point(io_address=1, info=c104.SingleInfo(False))
            self.client = c104.Client(tick_rate_ms=100, command_timeout_ms=1000)
            self.client.on_station_initialized(callable=on_initialized)
            self.connection = self.client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.INTERROGATION)
            self.cl_point = self.connection.add_station(common_address=5).add_point(
                io_address=1, info=c104.SingleInfo(False)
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

    def test_server_announces_start(self):
        self.start(auto_end_of_initialization=True)
        self.assertTrue(wait_for(lambda: len(self.causes) >= 1, 3.0))
        self.assertEqual(self.causes[0], (5, c104.Coi.LOCAL_POWER_ON))

    def test_no_announcement(self):
        self.start(auto_end_of_initialization=False)
        time.sleep(0.5)
        self.assertEqual(self.causes, [])

    def test_client_reinitializes(self):
        self.start(auto_end_of_initialization=False)
        self.assertTrue(wait_for(lambda: self.connection.state == c104.ConnectionState.OPEN, 3.0))
        self.sv_point.value = True  # silently, only an interrogation reports it
        self.sv_station.signal_initialized(cause=c104.Coi.LOCAL_MANUAL_RESET)
        self.assertTrue(wait_for(lambda: self.cl_point.value is True, 3.0))
        self.assertEqual(self.causes, [(5, c104.Coi.LOCAL_MANUAL_RESET)])


if __name__ == "__main__":
    unittest.main()
