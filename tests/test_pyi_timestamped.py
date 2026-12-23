"""Information-based points and the time tag policy (ticket C3 of the v3 plan, DEC-6/DEC-7)."""

import datetime
import threading
import time
import unittest
import warnings

import c104

UTC = datetime.timezone.utc

_NEXT_PORT = [24701]


def wait_for(predicate, timeout_s=10.0, interval_s=0.05):
    deadline = time.time() + timeout_s
    while time.time() < deadline:
        if predicate():
            return True
        time.sleep(interval_s)
    return False


def deprecated_add_point(station, *args, **kwargs):
    with warnings.catch_warnings():
        warnings.simplefilter("ignore", DeprecationWarning)
        return station.add_point(*args, **kwargs)


class PointDefinitionTest(unittest.TestCase):
    def setUp(self):
        self.server = c104.Server(ip="127.0.0.1", port=24700)
        self.station = self.server.add_station(common_address=1)

    def test_type_warns_and_equals_info(self):
        with self.assertWarns(DeprecationWarning):
            by_type = self.station.add_point(io_address=1, type=c104.Type.M_ME_TF_1)
        by_info = self.station.add_point(
            io_address=2, info=c104.Information.from_type(c104.Type.M_ME_TF_1), timestamped=True
        )
        self.assertEqual(by_type.type, c104.Type.M_ME_TF_1)
        self.assertEqual(by_info.type, by_type.type)
        self.assertTrue(by_type.timestamped)
        self.assertIs(type(by_info.info), type(by_type.info))

    def test_v2_positional_type(self):
        with self.assertWarns(DeprecationWarning):
            point = self.station.add_point(3, c104.Type.M_SP_NA_1, 0)
        self.assertEqual(point.type, c104.Type.M_SP_NA_1)
        self.assertFalse(point.timestamped)

    def test_exactly_one_of_info_and_type(self):
        with self.assertRaises(TypeError):
            self.station.add_point(io_address=4)
        with self.assertRaises(TypeError):
            self.station.add_point(io_address=4, info=c104.SingleInfo(True), type=c104.Type.M_SP_NA_1)

    def test_timestamped_default(self):
        plain = self.station.add_point(io_address=10, info=c104.SingleInfo(True))
        self.assertFalse(plain.timestamped)
        self.assertEqual(plain.type, c104.Type.M_SP_NA_1)
        self.assertIsNone(plain.recorded_at)
        tagged = self.station.add_point(
            io_address=11, info=c104.SingleInfo(True, recorded_at=datetime.datetime(2030, 1, 1, tzinfo=UTC))
        )
        self.assertTrue(tagged.timestamped)
        self.assertEqual(tagged.type, c104.Type.M_SP_TB_1)
        event = self.station.add_point(io_address=12, info=c104.Information.from_type(c104.Type.M_EP_TD_1))
        self.assertTrue(event.timestamped)
        packed = self.station.add_point(io_address=13, info=c104.Information.from_type(c104.Type.M_PS_NA_1))
        self.assertFalse(packed.timestamped)

    def test_forms_that_do_not_exist(self):
        with self.assertRaises(ValueError):
            self.station.add_point(
                io_address=20, info=c104.Information.from_type(c104.Type.M_PS_NA_1), timestamped=True
            )
        with self.assertRaises(ValueError):
            self.station.add_point(io_address=21, info=c104.NormalizedValueInfo(0.5), timestamped=True)
        with self.assertRaises(ValueError):
            self.station.add_point(
                io_address=22, info=c104.Information.from_type(c104.Type.M_EP_TE_1), timestamped=False
            )
        point = self.station.add_point(io_address=23, info=c104.NormalizedValueInfo(0.5))
        with self.assertRaises(ValueError):
            point.timestamped = True
        self.assertIsNone(self.station.get_point(20))

    def test_timestamped_switch(self):
        point = self.station.add_point(io_address=30, info=c104.ScaledInfo(1234))
        self.assertEqual(point.type, c104.Type.M_ME_NB_1)
        point.timestamped = True
        self.assertEqual(point.type, c104.Type.M_ME_TE_1)
        point.value = 5
        self.assertIsNotNone(point.recorded_at)
        point.timestamped = False
        self.assertEqual(point.type, c104.Type.M_ME_NB_1)
        self.assertIsNone(point.recorded_at)

    def test_points_share_no_state(self):
        info = c104.ScaledInfo(7)
        a = self.station.add_point(io_address=40, info=info)
        b = self.station.add_point(io_address=41, info=info)
        a.value = 100
        self.assertEqual(int(b.value), 7)
        self.assertEqual(int(info.value), 7)
        self.assertIsNot(a.info, b.info)

    def test_info_class_is_fixed(self):
        point = self.station.add_point(io_address=50, info=c104.NormalizedInfo(0.5))
        with self.assertRaises(ValueError):
            point.info = c104.NormalizedValueInfo(0.5)
        with self.assertRaises(ValueError):
            point.info = c104.ScaledInfo(1)
        point.info = c104.NormalizedInfo(0.25, recorded_at=datetime.datetime(2030, 1, 1, tzinfo=UTC))
        # not timestamped: the time tag of the assigned information is dropped
        self.assertIsNone(point.recorded_at)

    def test_normalized_value_info(self):
        with self.assertWarns(DeprecationWarning):
            point = self.station.add_point(io_address=60, type=c104.Type.M_ME_ND_1)
        self.assertEqual(point.type, c104.Type.M_ME_ND_1)
        self.assertIsInstance(point.info, c104.NormalizedValueInfo)
        self.assertIsInstance(point.info, c104.NormalizedInfo)
        self.assertEqual(c104.NormalizedValueInfo(0.5).as_type(False), c104.Type.M_ME_ND_1)
        self.assertEqual(c104.NormalizedInfo(0.5).as_type(False), c104.Type.M_ME_NA_1)

    def test_as_type_and_from_type(self):
        self.assertEqual(c104.SingleInfo(True).as_type(True), c104.Type.M_SP_TB_1)
        self.assertEqual(c104.SingleCmd(True).as_type(False), c104.Type.C_SC_NA_1)
        with self.assertRaises(ValueError):
            c104.Information.from_type(c104.Type.M_EP_TD_1).as_type(False)
        info = c104.Information.from_type(c104.Type.M_IT_TB_1)
        self.assertIsInstance(info, c104.BinaryCounterInfo)
        self.assertIsNotNone(info.recorded_at)
        with self.assertRaises(ValueError):
            c104.Information.from_type(c104.Type.M_EI_NA_1)

    def test_plain_numbers_in_constructors(self):
        self.assertEqual(int(c104.ScaledInfo(1234).actual), 1234)
        self.assertEqual(int(c104.StepInfo(3).position), 3)
        self.assertAlmostEqual(float(c104.NormalizedInfo(0.5).actual), 0.5, places=3)
        self.assertAlmostEqual(float(c104.NormalizedCmd(0.25, qualifier=3).target), 0.25, places=3)
        self.assertEqual(int(c104.ScaledCmd(-2, qualifier=1).qualifier), 1)
        self.assertEqual(int(c104.BinaryCounterInfo(5, 3).sequence), 3)
        self.assertEqual(int(c104.ScaledInfo(c104.Int16(9)).actual), 9)
        with self.assertRaises(OverflowError):
            c104.ScaledInfo(40000)
        with self.assertRaises(OverflowError):
            c104.NormalizedInfo(2.0)
        with self.assertRaises(TypeError):
            c104.ScaledInfo("12")

    def test_forbidden_time_tag_on_transmit(self):
        point = self.station.add_point(io_address=70, info=c104.SingleInfo(True))
        for cause in (c104.Cot.PERIODIC, c104.Cot.BACKGROUND_SCAN, c104.Cot.INTERROGATED_BY_STATION):
            with self.assertRaises(ValueError):
                point.transmit(cause=cause, timestamp=True)


class TimeTagLoopbackTest(unittest.TestCase):
    """the wire form of every cause, as seen by a c104 client"""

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
                self.received.append((point.io_address, message.type, message.cot, point.recorded_at))
            return c104.ResponseState.SUCCESS

        definitions = {
            1: (c104.SingleInfo(True), True),
            2: (c104.ShortInfo(1.5), True),
            3: (c104.Information.from_type(c104.Type.M_PS_NA_1), False),
            4: (c104.NormalizedValueInfo(0.5), False),
            5: (c104.BinaryCounterInfo(42), True),
            6: (c104.Information.from_type(c104.Type.M_EP_TD_1), True),
        }
        self.sv_points = {}
        for ioa, (info, timestamped) in definitions.items():
            self.sv_points[ioa] = self.sv_station.add_point(io_address=ioa, info=info, timestamped=timestamped)
            cl_point = self.cl_station.add_point(io_address=ioa, info=info, timestamped=timestamped)
            cl_point.on_receive(callable=record)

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

    def test_interrogation_without_time_tag(self):
        self.assertTrue(self.connection.interrogation(common_address=7))
        got = self.take(4)
        types = {ioa: (t, cot) for ioa, t, cot, _ in got}
        # 101 7.4.5 table 17: types 1, 3, 5, 7, 9, 11, 13, 20, 21 only
        self.assertEqual(
            types,
            {
                1: (c104.Type.M_SP_NA_1, c104.Cot.INTERROGATED_BY_STATION),
                2: (c104.Type.M_ME_NC_1, c104.Cot.INTERROGATED_BY_STATION),
                3: (c104.Type.M_PS_NA_1, c104.Cot.INTERROGATED_BY_STATION),
                4: (c104.Type.M_ME_ND_1, c104.Cot.INTERROGATED_BY_STATION),
            },
        )
        # a client point accepts both forms of its information class
        self.assertTrue(all(recorded is None for _, _, _, recorded in got))

    def test_interrogation_skips_disabled_points(self):
        self.sv_points[2].interrogation_enabled = False
        self.assertTrue(self.connection.interrogation(common_address=7))
        got = self.take(3)
        self.assertEqual(sorted(ioa for ioa, _, _, _ in got), [1, 3, 4])

    def test_counter_interrogation_follows_timestamped(self):
        self.assertTrue(self.connection.counter_interrogation(common_address=7))
        got = self.take(1)
        self.assertEqual([(ioa, t, cot) for ioa, t, cot, _ in got],
                         [(5, c104.Type.M_IT_TB_1, c104.Cot.REQUESTED_BY_GENERAL_COUNTER)])
        self.sv_points[5].timestamped = False
        self.assertTrue(self.connection.counter_interrogation(common_address=7))
        got = self.take(1)
        self.assertEqual([(ioa, t) for ioa, t, _, _ in got], [(5, c104.Type.M_IT_NA_1)])

    def test_read_follows_timestamped(self):
        cl_point = self.cl_station.get_point(1)
        self.assertTrue(cl_point.read())
        got = self.take(1)
        self.assertEqual([(t, cot) for _, t, cot, _ in got], [(c104.Type.M_SP_TB_1, c104.Cot.REQUEST)])
        self.sv_points[1].timestamped = False
        self.assertTrue(cl_point.read())
        got = self.take(1)
        self.assertEqual([t for _, t, _, _ in got], [c104.Type.M_SP_NA_1])

    def test_spontaneous_follows_timestamped_and_override(self):
        point = self.sv_points[2]
        self.assertTrue(point.transmit(cause=c104.Cot.SPONTANEOUS))
        self.assertTrue(point.transmit(cause=c104.Cot.SPONTANEOUS, timestamp=False))
        got = self.take(2)
        self.assertEqual([t for _, t, _, _ in got], [c104.Type.M_ME_TF_1, c104.Type.M_ME_NC_1])
        self.assertIsNotNone(got[0][3])
        self.assertIsNone(got[1][3])
        packed = self.sv_points[3]
        with self.assertRaises(ValueError):
            packed.transmit(cause=c104.Cot.SPONTANEOUS, timestamp=True)

    def test_periodic_and_background_without_time_tag(self):
        point = self.sv_points[2]
        self.assertTrue(point.transmit(cause=c104.Cot.BACKGROUND_SCAN))
        got = self.take(1)
        self.assertEqual([(t, cot) for _, t, cot, _ in got], [(c104.Type.M_ME_NC_1, c104.Cot.BACKGROUND_SCAN)])
        point.report_ms = 200
        got = self.take(1)
        point.report_ms = 0
        self.assertTrue(got)
        self.assertEqual({(ioa, t, cot) for ioa, t, cot, _ in got},
                         {(2, c104.Type.M_ME_NC_1, c104.Cot.PERIODIC)})


if __name__ == "__main__":
    unittest.main()
