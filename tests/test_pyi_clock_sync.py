"""Station time settings and clock synchronization (ticket B4 of the v3 plan)."""

import datetime
import threading
import time
import unittest

import c104

UTC = datetime.timezone.utc
HOUR = datetime.timedelta(hours=1)

_NEXT_PORT = [24601]


def wait_for(predicate, timeout_s=10.0, interval_s=0.05):
    deadline = time.time() + timeout_s
    while time.time() < deadline:
        if predicate():
            return True
        time.sleep(interval_s)
    return False


class StationTimePropertiesTest(unittest.TestCase):
    def setUp(self):
        self.server = c104.Server(ip="127.0.0.1", port=24600)
        self.station = self.server.add_station(common_address=5)

    def test_defaults(self):
        self.assertEqual(self.station.timezone_offset, datetime.timedelta(0))
        self.assertFalse(self.station.daylight_saving_time)
        self.assertFalse(self.station.auto_time_substituted)
        self.assertFalse(self.station.time_day_of_week)
        self.assertFalse(self.station.time_summer_bit)

    def test_round_trip(self):
        self.station.timezone_offset = datetime.timedelta(hours=5, minutes=30)
        self.station.daylight_saving_time = True
        self.station.auto_time_substituted = True
        self.station.time_day_of_week = True
        self.station.time_summer_bit = True
        self.assertEqual(self.station.timezone_offset, datetime.timedelta(hours=5, minutes=30))
        self.assertTrue(self.station.daylight_saving_time)
        self.assertTrue(self.station.auto_time_substituted)
        self.assertTrue(self.station.time_day_of_week)
        self.assertTrue(self.station.time_summer_bit)
        self.station.timezone_offset = -datetime.timedelta(hours=3)
        self.assertEqual(self.station.timezone_offset, -datetime.timedelta(hours=3))

    def test_validation(self):
        with self.assertRaises(ValueError):
            self.station.timezone_offset = datetime.timedelta(hours=25)
        with self.assertRaises(ValueError):
            self.station.timezone_offset = datetime.timedelta(milliseconds=1)
        with self.assertRaises(TypeError):
            self.station.timezone_offset = 3600
        self.assertEqual(self.station.timezone_offset, datetime.timedelta(0))


class ClockSyncLoopbackTest(unittest.TestCase):
    def setUp(self):
        self.received = []
        self.lock = threading.Lock()

        def on_clock_sync(server: c104.Server, ip: str, date_time: c104.DateTime) -> c104.ResponseState:
            with self.lock:
                self.received.append(date_time)
            return c104.ResponseState.SUCCESS

        for _ in range(8):
            port = _NEXT_PORT[0]
            _NEXT_PORT[0] += 1
            self.server = c104.Server(ip="127.0.0.1", port=port, tick_rate_ms=100)
            self.sv_station = self.server.add_station(common_address=5)
            self.sv_station.timezone_offset = HOUR
            self.server.on_clock_sync(callable=on_clock_sync)
            self.client = c104.Client(tick_rate_ms=100, command_timeout_ms=3000)
            self.connection = self.client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.NONE)
            self.cl_station = self.connection.add_station(common_address=5)
            self.cl_station.timezone_offset = HOUR
            self.server.start()
            self.client.start()
            if wait_for(lambda: self.connection.is_connected, 3.0) and wait_for(
                lambda: self.server.has_active_connections, 3.0
            ):
                return
            self.client.stop()
            self.server.stop()
        self.fail("no loopback connection")

    def tearDown(self):
        self.client.stop()
        self.server.stop()

    def take(self):
        with self.lock:
            out = list(self.received)
            self.received.clear()
        return out

    def test_date_time_in_station_timezone(self):
        when = datetime.datetime(2030, 1, 2, 3, 4, 5, 678000, tzinfo=UTC)
        self.assertTrue(self.connection.clock_sync(5, date_time=when))
        (got,) = self.take()
        self.assertIsInstance(got, c104.DateTime)
        self.assertTrue(got.readonly)
        self.assertEqual(got.value, when)  # same instant
        self.assertEqual(got.timezone_offset, HOUR)  # server station timezone

    def test_timezones_must_match(self):
        # the client sends UTC wall clock, the server reads it as +01:00
        when = datetime.datetime(2030, 1, 2, 3, 4, 5, tzinfo=UTC)
        self.cl_station.timezone_offset = datetime.timedelta(0)
        self.assertTrue(self.connection.clock_sync(5, date_time=when))
        (got,) = self.take()
        self.assertEqual(got.value, when - HOUR)

    def test_default_is_now(self):
        before = datetime.datetime.now(UTC)
        self.assertTrue(self.connection.clock_sync(5))
        (got,) = self.take()
        self.assertLessEqual(abs((got.value - before).total_seconds()), 5)

    def test_global_common_address_is_utc(self):
        when = datetime.datetime(2030, 1, 2, 3, 4, 5, tzinfo=UTC)
        self.assertTrue(self.connection.clock_sync(0xFFFF, date_time=when))
        (got,) = self.take()
        self.assertEqual(got.value, when)
        self.assertEqual(got.timezone_offset, datetime.timedelta(0))

    def test_positional_wait_for_response_still_works(self):
        # v2 signature clock_sync(common_address, wait_for_response)
        self.assertTrue(self.connection.clock_sync(5, True))
        self.take()

    def test_out_of_range_in_station_timezone(self):
        late = datetime.datetime(2099, 12, 31, 23, 30, tzinfo=UTC)  # 2100 in +01:00
        with self.assertRaises(ValueError):
            self.connection.clock_sync(5, date_time=late)
        self.assertEqual(self.take(), [])


class ClockSyncSupervisionTest(unittest.TestCase):
    def setUp(self):
        def on_clock_sync(server: c104.Server, ip: str, date_time: c104.DateTime) -> c104.ResponseState:
            return c104.ResponseState.SUCCESS

        for _ in range(8):
            port = _NEXT_PORT[0]
            _NEXT_PORT[0] += 1
            self.server = c104.Server(ip="127.0.0.1", port=port, tick_rate_ms=100)
            self.sv_station = self.server.add_station(common_address=7)
            self.sv_point = self.sv_station.add_point(io_address=11, type=c104.Type.M_SP_TB_1)
            self.server.on_clock_sync(callable=on_clock_sync)
            self.client = c104.Client(tick_rate_ms=100, command_timeout_ms=3000)
            self.connection = self.client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.NONE)
            self.cl_point = self.connection.add_station(common_address=7).add_point(
                io_address=11, type=c104.Type.M_SP_TB_1
            )
            self.server.start()
            self.client.start()
            if wait_for(lambda: self.connection.is_connected, 3.0) and wait_for(
                lambda: self.server.has_active_connections, 3.0
            ):
                return
            self.client.stop()
            self.server.stop()
        self.fail("no loopback connection")

    def tearDown(self):
        self.client.stop()
        self.server.stop()

    def received_invalid(self):
        """transmit the point and return the IV flag of the received time tag"""
        marker = datetime.datetime(2001, 1, 1, tzinfo=UTC)
        self.cl_point.info = c104.SingleInfo(on=False, recorded_at=marker)
        self.sv_point.value = True
        self.assertTrue(self.sv_point.transmit(cause=c104.Cot.SPONTANEOUS))
        self.assertTrue(wait_for(lambda: self.cl_point.recorded_at.value != marker, 5.0))
        return self.cl_point.recorded_at.invalid

    def test_not_supervised_by_default(self):
        self.assertIsNone(self.sv_station.clock_sync_timeout)
        self.assertFalse(self.sv_station.clock_synchronized)
        self.assertFalse(self.received_invalid())

    def test_supervision(self):
        self.sv_station.clock_sync_timeout = datetime.timedelta(seconds=1)
        self.assertEqual(self.sv_station.clock_sync_timeout, datetime.timedelta(seconds=1))
        self.assertTrue(self.received_invalid())  # before the first sync
        self.assertTrue(self.connection.clock_sync(7))
        self.assertTrue(self.sv_station.clock_synchronized)
        self.assertFalse(self.received_invalid())
        self.assertTrue(wait_for(lambda: not self.sv_station.clock_synchronized, 3.0))
        self.assertTrue(self.received_invalid())  # timeout elapsed
        self.sv_station.clock_sync_timeout = None
        self.assertFalse(self.received_invalid())

    def test_validation(self):
        with self.assertRaises(ValueError):
            self.sv_station.clock_sync_timeout = datetime.timedelta(0)
        with self.assertRaises(TypeError):
            self.sv_station.clock_sync_timeout = 5
        with self.assertRaises(ValueError):
            self.connection.get_station(7).clock_sync_timeout = datetime.timedelta(seconds=1)


if __name__ == "__main__":
    unittest.main()
