"""Cause of transmission per type on send (ticket C6 of the v3 plan)."""

import threading
import time
import unittest

import c104

_NEXT_PORT = [25001]


def wait_for(predicate, timeout_s=10.0, interval_s=0.05):
    deadline = time.time() + timeout_s
    while time.time() < deadline:
        if predicate():
            return True
        time.sleep(interval_s)
    return False


class TransmitCauseTest(unittest.TestCase):
    def setUp(self):
        self.server = c104.Server(ip="127.0.0.1", port=25000)
        self.station = self.server.add_station(common_address=1)

    def test_transmit_strict(self):
        single = self.station.add_point(io_address=1, info=c104.SingleInfo(True))
        single.transmit(cause=c104.Cot.RETURN_INFO_LOCAL)
        with self.assertRaises(ValueError):
            single.transmit(cause=c104.Cot.PERIODIC)
        single.transmit(cause=c104.Cot.PERIODIC, strict=False)
        command = self.station.add_point(io_address=2, info=c104.SingleCmd(True))
        with self.assertRaises(ValueError):
            command.transmit(cause=c104.Cot.ACTIVATION)
        command.transmit(cause=c104.Cot.ACTIVATION_CON)

    def test_batch_strict(self):
        single = self.station.add_point(io_address=1, info=c104.SingleInfo(True))
        with self.assertRaises(ValueError):
            c104.Batch(cause=c104.Cot.PERIODIC, points=[single])
        batch = c104.Batch(cause=c104.Cot.PERIODIC, points=[single], strict=False)
        self.assertEqual(len(batch.points), 1)

    def test_report_ms_for_every_state_and_counter(self):
        for ioa, type_ in ((10, c104.Type.M_PS_NA_1), (11, c104.Type.M_ME_ND_1), (12, c104.Type.M_IT_NA_1)):
            point = self.station.add_point(io_address=ioa, info=c104.Information.from_type(type_))
            point.report_ms = 1000
        event = self.station.add_point(io_address=13, info=c104.Information.from_type(c104.Type.M_EP_TD_1))
        with self.assertRaises(ValueError):
            event.report_ms = 1000


class CauseLoopbackTest(unittest.TestCase):
    def setUp(self):
        self.received = []
        self.lock = threading.Lock()
        for _ in range(8):
            port = _NEXT_PORT[0]
            _NEXT_PORT[0] += 1
            self.server = c104.Server(ip="127.0.0.1", port=port, tick_rate_ms=100)
            self.sv_station = self.server.add_station(common_address=7)
            self.client = c104.Client(tick_rate_ms=100, command_timeout_ms=3000)
            self.connection = self.client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.NONE)
            self.cl_station = self.connection.add_station(common_address=7)
            self._add_points()
            self.server.start()
            self.client.start()
            if wait_for(lambda: self.connection.is_connected, 3.0) and wait_for(
                lambda: self.server.has_active_connections, 3.0
            ):
                return
            self.client.stop()
            self.server.stop()
        self.fail("no loopback connection")

    def _add_points(self):
        def record(point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage) -> c104.ResponseState:
            with self.lock:
                self.received.append((point.io_address, message.type, message.cot))
            return c104.ResponseState.SUCCESS

        monitoring = {
            1: c104.SingleInfo(True),
            2: c104.ShortInfo(1.5),
            3: c104.BinaryCounterInfo(42),
            4: c104.Information.from_type(c104.Type.M_PS_NA_1),
            5: c104.ScaledInfo(0),
            6: c104.DoubleInfo(c104.Double.OFF),
        }
        self.sv_points = {}
        for ioa, info in monitoring.items():
            self.sv_points[ioa] = self.sv_station.add_point(io_address=ioa, info=info)
            self.cl_station.add_point(io_address=ioa, info=info).on_receive(callable=record)
        # commands with automatic return information
        self.sv_station.add_point(
            io_address=20, info=c104.ScaledCmd(0), related_io_address=5, related_io_autoreturn=True
        )
        self.sv_station.add_point(
            io_address=21, info=c104.DoubleCmd(c104.Double.OFF), related_io_address=6, related_io_autoreturn=True
        )
        self.cl_setpoint = self.cl_station.add_point(io_address=20, info=c104.ScaledCmd(0))
        self.cl_double = self.cl_station.add_point(io_address=21, info=c104.DoubleCmd(c104.Double.OFF))

    def tearDown(self):
        self.client.stop()
        self.server.stop()

    def take(self, count, timeout_s=5.0):
        wait_for(lambda: len(self.received) >= count, timeout_s)
        time.sleep(0.2)
        with self.lock:
            out = list(self.received)
            self.received.clear()
        return out

    def test_periodic_cause_per_type(self):
        for ioa in (1, 2, 3, 4):
            self.sv_points[ioa].report_ms = 300
        got = self.take(4)
        for ioa in (1, 2, 3, 4):
            self.sv_points[ioa].report_ms = 0
        causes = {ioa: (t, cot) for ioa, t, cot in got}
        self.assertEqual(causes[1], (c104.Type.M_SP_NA_1, c104.Cot.BACKGROUND_SCAN))
        self.assertEqual(causes[2], (c104.Type.M_ME_NC_1, c104.Cot.PERIODIC))
        self.assertEqual(causes[3], (c104.Type.M_IT_NA_1, c104.Cot.SPONTANEOUS))
        self.assertEqual(causes[4], (c104.Type.M_PS_NA_1, c104.Cot.BACKGROUND_SCAN))

    def test_return_information_cause(self):
        self.cl_double.value = c104.Double.ON
        self.assertTrue(self.cl_double.transmit(cause=c104.Cot.ACTIVATION))
        self.cl_setpoint.value = 123
        self.assertTrue(self.cl_setpoint.transmit(cause=c104.Cot.ACTIVATION))
        got = self.take(2)
        causes = {ioa: cot for ioa, _, cot in got}
        # double point: return information; measured value: spontaneous
        self.assertEqual(causes[6], c104.Cot.RETURN_INFO_REMOTE)
        self.assertEqual(causes[5], c104.Cot.SPONTANEOUS)


if __name__ == "__main__":
    unittest.main()
