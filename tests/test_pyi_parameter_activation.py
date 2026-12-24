"""Parameter activation P_AC_NA_1 with QPA 3: periodic transmission on and off (ticket E3 of the v3 plan)."""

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


class ParameterActivationTypeTest(unittest.TestCase):
    def test_type_has_a_name(self):
        self.assertEqual(int(c104.Type.P_AC_NA_1), 113)
        self.assertEqual(c104.Type(113).name, "P_AC_NA_1")
        # a message type only: there is no point of this type
        with self.assertRaises(ValueError):
            c104.Information.from_type(c104.Type.P_AC_NA_1)


class ParameterActivationTest(unittest.TestCase):
    def setUp(self):
        self.answer = c104.ResponseState.SUCCESS
        self.requests = []
        self.received = 0
        self.lock = threading.Lock()

        def on_parameter_activation(server: c104.Server, point: c104.Point, enabled: bool) -> c104.ResponseState:
            with self.lock:
                self.requests.append((point.io_address, enabled))
            return self.answer

        def on_receive(point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage) -> c104.ResponseState:
            with self.lock:
                self.received += 1
            return c104.ResponseState.SUCCESS

        for port in range(25281, 25289):
            self.server = c104.Server(ip="127.0.0.1", port=port, tick_rate_ms=50)
            self.server.on_parameter_activation(callable=on_parameter_activation)
            sv_station = self.server.add_station(common_address=5)
            self.sv_point = sv_station.add_point(io_address=10, info=c104.ShortInfo(1.0), report_ms=100)
            sv_station.add_point(io_address=30, info=c104.SingleCmd(False))
            self.client = c104.Client(tick_rate_ms=50, command_timeout_ms=1000)
            self.connection = self.client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.NONE)
            cl_station = self.connection.add_station(common_address=5)
            self.cl_point = cl_station.add_point(io_address=10, info=c104.ShortInfo(0.0))
            self.cl_point.on_receive(callable=on_receive)
            self.cl_command = cl_station.add_point(io_address=30, info=c104.SingleCmd(True))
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

    def count_during(self, seconds):
        with self.lock:
            before = self.received
        time.sleep(seconds)
        with self.lock:
            return self.received - before

    def test_reporting_stops_and_starts(self):
        self.assertTrue(wait_for(lambda: self.received > 0, 3.0))
        self.assertTrue(self.cl_point.set_periodic_transmission(enabled=False))
        self.assertFalse(self.sv_point.periodic_transmission)
        time.sleep(0.3)  # frames already on the way
        self.assertEqual(self.count_during(0.6), 0)
        self.assertTrue(self.cl_point.set_periodic_transmission(enabled=True))
        self.assertTrue(self.sv_point.periodic_transmission)
        self.assertGreater(self.count_during(0.6), 0)
        self.assertEqual(self.requests, [(10, False), (10, True)])

    def test_refused(self):
        self.answer = c104.ResponseState.FAILURE
        self.assertFalse(self.cl_point.set_periodic_transmission(enabled=False))
        self.assertTrue(self.sv_point.periodic_transmission)

    def test_server_side_switch(self):
        self.assertTrue(self.sv_point.set_periodic_transmission(enabled=False))
        self.assertFalse(self.sv_point.periodic_transmission)

    def test_invalid_points(self):
        with self.assertRaises(ValueError):
            self.cl_command.set_periodic_transmission(enabled=False)
        with self.assertRaises(ValueError):
            self.cl_point.periodic_transmission


if __name__ == "__main__":
    unittest.main()
