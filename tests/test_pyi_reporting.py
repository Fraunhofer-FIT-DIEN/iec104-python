"""Background scan, change-driven reports and double transmission (ticket E4 of the v3 plan)."""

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


class ReportingOptionsTest(unittest.TestCase):
    def test_defaults_and_validation(self):
        server = c104.Server(ip="127.0.0.1", port=25290)
        station = server.add_station(common_address=1)
        self.assertEqual(station.background_scan_ms, 0)
        station.background_scan_ms = 1000
        self.assertEqual(station.background_scan_ms, 1000)
        point = station.add_point(io_address=1, info=c104.SingleInfo(False))
        self.assertFalse(point.spontaneous_on_change)
        self.assertFalse(point.double_transmission)
        point.spontaneous_on_change = True
        point.double_transmission = True
        self.assertTrue(point.spontaneous_on_change)
        self.assertTrue(point.double_transmission)
        counter = station.add_point(io_address=2, info=c104.BinaryCounterInfo(0))
        with self.assertRaises(ValueError):
            counter.spontaneous_on_change = True
        normalized_value = station.add_point(io_address=3, info=c104.Information.from_type(c104.Type.M_ME_ND_1))
        with self.assertRaises(ValueError):
            normalized_value.double_transmission = True

        client = c104.Client()
        client_station = client.add_connection(ip="127.0.0.1", port=25290).add_station(common_address=1)
        with self.assertRaises(ValueError):
            client_station.background_scan_ms = 100
        client_point = client_station.add_point(io_address=1, info=c104.SingleInfo(False))
        with self.assertRaises(ValueError):
            client_point.spontaneous_on_change = True


class ReportingLoopbackTest(unittest.TestCase):
    def setUp(self):
        self.causes = []
        self.lock = threading.Lock()

        def on_receive(point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage) -> c104.ResponseState:
            with self.lock:
                self.causes.append((message.cot, message.type))
            return c104.ResponseState.SUCCESS

        for port in range(25291, 25299):
            self.server = c104.Server(ip="127.0.0.1", port=port, tick_rate_ms=50)
            self.sv_station = self.server.add_station(common_address=5)
            self.sv_point = self.sv_station.add_point(io_address=1, info=c104.SingleInfo(False))
            self.client = c104.Client(tick_rate_ms=50)
            self.connection = self.client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.NONE)
            self.cl_point = self.connection.add_station(common_address=5).add_point(
                io_address=1, info=c104.SingleInfo(False), timestamped=True
            )
            self.cl_point.on_receive(callable=on_receive)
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

    def test_change_with_double_transmission(self):
        self.sv_point.spontaneous_on_change = True
        self.sv_point.double_transmission = True
        self.sv_point.value = True
        self.assertTrue(wait_for(lambda: len(self.causes) >= 2, 3.0))
        self.assertEqual(
            self.causes[:2],
            [(c104.Cot.SPONTANEOUS, c104.Type.M_SP_NA_1), (c104.Cot.SPONTANEOUS, c104.Type.M_SP_TB_1)],
        )
        self.assertTrue(self.cl_point.value)

    def test_background_scan(self):
        self.sv_station.background_scan_ms = 200
        self.assertTrue(wait_for(lambda: len(self.causes) >= 2, 3.0))
        self.assertEqual(set(self.causes), {(c104.Cot.BACKGROUND_SCAN, c104.Type.M_SP_NA_1)})


if __name__ == "__main__":
    unittest.main()
