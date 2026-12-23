"""Parameters of measured values P_ME_NA_1, P_ME_NB_1, P_ME_NC_1 (ticket E2 of the v3 plan)."""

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


class ParameterInformationTest(unittest.TestCase):
    def test_classes(self):
        normalized = c104.NormalizedParameter(value=c104.NormalizedFloat(0.25), kind=c104.Kpa.THRESHOLD)
        self.assertAlmostEqual(normalized.value.value, 0.25)
        self.assertEqual(normalized.kind, c104.Kpa.THRESHOLD)
        self.assertIsNone(normalized.quality)
        scaled = c104.ScaledParameter(value=100, kind=c104.Kpa.LOW_LIMIT)
        self.assertEqual(int(scaled.value), 100)
        short = c104.ShortParameter(value=1.5, kind=c104.Kpa.HIGH_LIMIT)
        self.assertEqual(short.value, 1.5)
        self.assertEqual(short.kind, c104.Kpa.HIGH_LIMIT)
        self.assertIn("HIGH_LIMIT", repr(short))

    def test_kind_must_be_defined(self):
        with self.assertRaises(ValueError):
            c104.ShortParameter(value=1.0, kind=c104.Kpa.NOT_USED)

    def test_points(self):
        server = c104.Server(ip="127.0.0.1", port=25270)
        station = server.add_station(common_address=1)
        station.add_point(io_address=10, info=c104.ShortInfo(0.0))
        point = station.add_point(
            io_address=20, info=c104.ShortParameter(0.5, c104.Kpa.THRESHOLD), related_io_address=10
        )
        self.assertEqual(point.type, c104.Type.P_ME_NC_1)
        self.assertEqual(point.related_io_address, 10)
        point.groups = [3]
        self.assertEqual(point.groups, (3,))
        # the deprecated type argument defines the same point as its information
        with self.assertWarns(DeprecationWarning):
            by_type = station.add_point(io_address=21, type=c104.Type.P_ME_NC_1, related_io_address=10)
        self.assertEqual(by_type.type, c104.Type.P_ME_NC_1)
        self.assertIsInstance(by_type.info, c104.ShortParameter)
        with self.assertWarns(DeprecationWarning), self.assertRaises(ValueError):
            station.add_point(io_address=22, type=c104.Type.C_IC_NA_1)
        point.value = 0.75
        self.assertEqual(point.value, 0.75)
        with self.assertRaises(ValueError):
            point.timestamped = True


class ParameterLoopbackTest(unittest.TestCase):
    def setUp(self):
        self.accept = True

        def on_receive(point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage) -> c104.ResponseState:
            return c104.ResponseState.SUCCESS if self.accept else c104.ResponseState.FAILURE

        for port in range(25271, 25279):
            self.server = c104.Server(ip="127.0.0.1", port=port, tick_rate_ms=100)
            sv_station = self.server.add_station(common_address=5)
            self.sv_point = sv_station.add_point(io_address=20, info=c104.ScaledParameter(10, c104.Kpa.THRESHOLD))
            self.sv_point.on_receive(callable=on_receive)
            self.sv_point.groups = [2]
            self.client = c104.Client(tick_rate_ms=100, command_timeout_ms=1000)
            self.connection = self.client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.NONE)
            self.cl_point = self.connection.add_station(common_address=5).add_point(
                io_address=20, info=c104.ScaledParameter(0, c104.Kpa.THRESHOLD)
            )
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

    def test_accepted(self):
        self.cl_point.value = 42
        self.assertTrue(self.cl_point.transmit(cause=c104.Cot.ACTIVATION))
        self.assertEqual(int(self.sv_point.value), 42)
        self.assertEqual(int(self.cl_point.value), 42)
        # the server application may change its value in operation later
        self.sv_point.value = 43
        self.assertEqual(int(self.sv_point.value), 43)

    def test_refused_reports_value_in_operation(self):
        self.accept = False
        self.cl_point.value = 42
        self.assertFalse(self.cl_point.transmit(cause=c104.Cot.ACTIVATION))
        self.assertEqual(int(self.sv_point.value), 10)
        self.assertEqual(int(self.cl_point.value), 10)

    def test_group_interrogation(self):
        self.assertTrue(self.connection.interrogation(common_address=5, qualifier=c104.Qoi.GROUP_2))
        self.assertTrue(wait_for(lambda: int(self.cl_point.value) == 10, 3.0))

    def test_only_activation(self):
        with self.assertRaises(ValueError):
            self.cl_point.transmit(cause=c104.Cot.DEACTIVATION)


if __name__ == "__main__":
    unittest.main()
