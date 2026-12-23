"""Branches the feature tests leave out: number operators, DateTime setters, parameter values,
unexpected messages on both sides and commands on a closed connection."""

from __future__ import annotations

import datetime
import threading
import time
import unittest
import warnings

import c104


def wait_for(condition, timeout: float = 5.0) -> bool:
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if condition():
            return True
        time.sleep(0.02)
    return condition()


class SummerTime(datetime.tzinfo):
    """UTC+2 of which one hour is summer time"""

    def utcoffset(self, dt):
        return datetime.timedelta(hours=2)

    def dst(self, dt):
        return datetime.timedelta(hours=1)

    def tzname(self, dt):
        return "SUMMER"


class NumberTest(unittest.TestCase):
    def test_comparison(self):
        for cls in (c104.UInt5, c104.UInt7, c104.UInt16, c104.Int7, c104.Int16):
            low, high = cls(3), cls(7)
            self.assertTrue(low == cls(3))
            self.assertTrue(low != high)
            self.assertTrue(low < high)
            self.assertTrue(low <= cls(3))
            self.assertTrue(high > low)
            self.assertTrue(high >= cls(7))
            self.assertEqual(hash(low), hash(cls(3)))
            self.assertEqual(float(high), 7.0)
            self.assertEqual(len({low, cls(3), high}), 2)
        half = c104.NormalizedFloat(0.5)
        self.assertTrue(half == c104.NormalizedFloat(0.5))
        self.assertTrue(half != c104.NormalizedFloat(0.25))
        self.assertTrue(c104.NormalizedFloat(0.25) < half)
        self.assertTrue(half <= half)
        self.assertTrue(half > c104.NormalizedFloat(-1))
        self.assertTrue(half >= half)
        self.assertEqual(hash(half), hash(c104.NormalizedFloat(0.5)))
        self.assertEqual(float(half), 0.5)

    def test_byte32(self):
        value = c104.Byte32(0x01020304)
        self.assertEqual(bytes(value), bytes([4, 3, 2, 1]))
        self.assertEqual(c104.Byte32(bytes([4, 3, 2, 1])).value, 0x01020304)
        self.assertIn("Byte32", repr(value))
        for invalid in (-1, 2**32, b"abc", b"abcde"):
            with self.assertRaises(OverflowError):
                c104.Byte32(invalid)


class DateTimeTest(unittest.TestCase):
    def test_flags(self):
        stamp = c104.DateTime(datetime.datetime(2026, 7, 1, 12, 0, tzinfo=datetime.timezone.utc))
        self.assertFalse(stamp.readonly)
        for name in ("substituted", "invalid", "daylight_saving_time"):
            self.assertFalse(getattr(stamp, name))
            setattr(stamp, name, True)
            self.assertTrue(getattr(stamp, name))
        same = c104.DateTime(
            datetime.datetime(2026, 7, 1, 12, 0, tzinfo=datetime.timezone.utc),
            substituted=True,
            invalid=True,
            daylight_saving_time=True,
        )
        self.assertTrue(stamp == same)
        self.assertFalse(stamp != same)
        same.invalid = False
        self.assertTrue(stamp != same)
        self.assertFalse(stamp == None)  # noqa: E711
        self.assertEqual(f"{stamp:>40}", str(stamp).rjust(40))

    def test_summer_time_of_tzinfo(self):
        stamp = c104.DateTime(datetime.datetime(2026, 7, 1, 12, 0, tzinfo=SummerTime()))
        self.assertTrue(stamp.daylight_saving_time)
        self.assertEqual(stamp.timezone_offset, datetime.timedelta(hours=1))


class InformationValueTest(unittest.TestCase):
    def setUp(self):
        self.server = c104.Server(ip="127.0.0.1", port=25380)
        self.station = self.server.add_station(common_address=7)

    def test_parameter(self):
        normalized = self.station.add_point(
            io_address=1, info=c104.NormalizedParameter(c104.NormalizedFloat(0.25), c104.Kpa.THRESHOLD)
        )
        scaled = self.station.add_point(io_address=2, info=c104.ScaledParameter(c104.Int16(5), c104.Kpa.LOW_LIMIT))
        short = self.station.add_point(io_address=3, info=c104.ShortParameter(1.5, c104.Kpa.SMOOTHING_FACTOR))
        self.assertIn("THRESHOLD", repr(normalized.info))
        self.assertIn("LOW_LIMIT", repr(scaled.info))
        self.assertIn("SMOOTHING_FACTOR", repr(short.info))
        self.assertIn("HIGH_LIMIT", repr(c104.ShortParameter(1.5, c104.Kpa.HIGH_LIMIT)))
        normalized.value = 1
        self.assertEqual(normalized.value, c104.NormalizedFloat(1))
        normalized.value = 0.5
        self.assertEqual(normalized.value, c104.NormalizedFloat(0.5))
        scaled.value = c104.Int16(-3)
        self.assertEqual(scaled.value, c104.Int16(-3))
        short.value = 4
        self.assertEqual(short.value, 4.0)
        with self.assertRaises(ValueError):
            c104.NormalizedParameter(0.5, c104.Kpa.NOT_USED)

    def test_normalized(self):
        info = self.station.add_point(io_address=4, info=c104.Information.from_type(c104.Type.M_ME_NA_1))
        command = self.station.add_point(io_address=5, info=c104.Information.from_type(c104.Type.C_SE_NA_1))
        for point in (info, command):
            point.value = 1
            self.assertEqual(point.value, c104.NormalizedFloat(1))
            point.value = 0.5
            self.assertEqual(point.value, c104.NormalizedFloat(0.5))

    def test_threshold_of_scaled_value(self):
        self.server.stop()
        measured = self.station.add_point(io_address=6, info=c104.Information.from_type(c104.Type.M_ME_NB_1))
        self.station.add_point(
            io_address=7, info=c104.ScaledParameter(c104.Int16(10), c104.Kpa.THRESHOLD), related_io_address=6
        )
        self.station.add_point(
            io_address=8, info=c104.ScaledParameter(c104.Int16(2), c104.Kpa.SMOOTHING_FACTOR), related_io_address=6
        )
        measured.spontaneous_on_change = True
        measured.value = c104.Int16(3)
        measured.value = c104.Int16(30)
        self.assertEqual(measured.value, c104.Int16(30))
        free = self.station.add_point(io_address=9, info=c104.ShortInfo(1.0), timestamped=True)
        free.spontaneous_on_change = True
        free.value = 2.0
        free.quality = c104.Quality.Invalid
        self.assertEqual(free.quality, c104.Quality.Invalid)
        self.assertIsNotNone(free.recorded_at)
        normalized = self.station.add_point(io_address=10, info=c104.NormalizedInfo(c104.NormalizedFloat(0.0)))
        self.station.add_point(
            io_address=11,
            info=c104.NormalizedParameter(c104.NormalizedFloat(0.5), c104.Kpa.THRESHOLD),
            related_io_address=10,
        )
        normalized.spontaneous_on_change = True
        normalized.value = c104.NormalizedFloat(0.75)
        self.assertEqual(normalized.value, c104.NormalizedFloat(0.75))


class UnexpectedMessageTest(unittest.TestCase):
    def test_client_side(self):
        server = c104.Server(ip="127.0.0.1", port=25381)
        known = server.add_station(common_address=1)
        known.add_point(io_address=10, info=c104.Information.from_type(c104.Type.M_SP_NA_1))
        known.add_point(io_address=11, info=c104.Information.from_type(c104.Type.M_ME_NC_1))
        hidden = server.add_station(common_address=2)
        hidden_point = hidden.add_point(io_address=20, info=c104.Information.from_type(c104.Type.M_SP_NA_1))

        client = c104.Client(command_timeout_ms=1000)
        connection = client.add_connection(ip="127.0.0.1", port=25381, init=c104.Init.NONE)
        station = connection.add_station(common_address=1)
        station.add_point(io_address=11, info=c104.Information.from_type(c104.Type.M_SP_NA_1))

        causes = []

        def on_unexpected_message(connection: c104.Connection, message: c104.IncomingMessage, cause: c104.Umc) -> None:
            causes.append((message.common_address, message.io_address, cause))

        def on_new_station(client: c104.Client, connection: c104.Connection, common_address: int) -> None:
            pass

        def on_new_point(client: c104.Client, station: c104.Station, io_address: int, point_type: c104.Type) -> None:
            pass

        connection.on_unexpected_message(callable=on_unexpected_message)
        client.on_new_station(callable=on_new_station)
        client.on_new_point(callable=on_new_point)

        server.start()
        client.start()
        try:
            self.assertTrue(wait_for(lambda: connection.is_connected))
            connection.interrogation(common_address=1)
            self.assertTrue(wait_for(lambda: (1, 10, c104.Umc.UNKNOWN_IOA) in causes))
            self.assertTrue(wait_for(lambda: (1, 11, c104.Umc.MISMATCHED_TYPE_ID) in causes))
            self.assertTrue(hidden_point.transmit(cause=c104.Cot.SPONTANEOUS))
            self.assertTrue(wait_for(lambda: (2, 20, c104.Umc.UNKNOWN_CA) in causes))
        finally:
            client.stop()
            server.stop()

    def test_server_side(self):
        server = c104.Server(ip="127.0.0.1", port=25382)
        station = server.add_station(common_address=1)
        station.add_point(io_address=10, info=c104.Information.from_type(c104.Type.M_SP_NA_1))
        station.add_point(io_address=12, info=c104.Information.from_type(c104.Type.C_SC_NA_1))

        causes = []

        def on_unexpected_message(server: c104.Server, message: c104.IncomingMessage, cause: c104.Umc) -> None:
            causes.append((message.common_address, message.io_address, cause))

        server.on_unexpected_message(callable=on_unexpected_message)

        client = c104.Client(command_timeout_ms=1000)
        connection = client.add_connection(ip="127.0.0.1", port=25382, init=c104.Init.NONE)
        remote = connection.add_station(common_address=1)
        unknown_point = remote.add_point(io_address=50, info=c104.Information.from_type(c104.Type.C_SC_NA_1))
        mismatched = remote.add_point(io_address=12, info=c104.Information.from_type(c104.Type.C_DC_NA_1))
        unknown_parameter = remote.add_point(
            io_address=60, info=c104.ShortParameter(1.0, c104.Kpa.THRESHOLD)
        )
        foreign = connection.add_station(common_address=3)
        foreign_point = foreign.add_point(io_address=50, info=c104.Information.from_type(c104.Type.C_SC_NA_1))
        foreign_parameter = foreign.add_point(io_address=60, info=c104.ShortParameter(1.0, c104.Kpa.THRESHOLD))

        server.start()
        client.start()
        try:
            self.assertTrue(wait_for(lambda: connection.is_connected))
            self.assertFalse(unknown_point.transmit(cause=c104.Cot.ACTIVATION))
            self.assertFalse(mismatched.transmit(cause=c104.Cot.ACTIVATION))
            self.assertFalse(foreign_point.transmit(cause=c104.Cot.ACTIVATION))
            self.assertFalse(unknown_parameter.transmit(cause=c104.Cot.ACTIVATION))
            self.assertFalse(foreign_parameter.transmit(cause=c104.Cot.ACTIVATION))
            self.assertFalse(connection.interrogation(common_address=3))
            self.assertFalse(connection.counter_interrogation(common_address=3))
            self.assertFalse(connection.clock_sync(common_address=3))
            self.assertFalse(connection.test(common_address=3))
            self.assertTrue(wait_for(lambda: (1, 50, c104.Umc.UNKNOWN_IOA) in causes))
            self.assertTrue(wait_for(lambda: (1, 12, c104.Umc.MISMATCHED_TYPE_ID) in causes))
            self.assertTrue(wait_for(lambda: (3, 50, c104.Umc.UNKNOWN_CA) in causes))
            self.assertTrue(wait_for(lambda: (1, 60, c104.Umc.UNKNOWN_IOA) in causes))
            self.assertTrue(wait_for(lambda: (3, 60, c104.Umc.UNKNOWN_CA) in causes))
        finally:
            client.stop()
            server.stop()


class ClosedConnectionTest(unittest.TestCase):
    def test_commands_fail(self):
        client = c104.Client(command_timeout_ms=200)
        connection = client.add_connection(ip="127.0.0.1", port=25383, init=c104.Init.NONE)
        station = connection.add_station(common_address=1)
        command = station.add_point(io_address=1, info=c104.Information.from_type(c104.Type.C_SC_NA_1))
        monitor = station.add_point(io_address=2, info=c104.Information.from_type(c104.Type.M_SP_NA_1))
        self.assertFalse(connection.is_connected)
        self.assertFalse(connection.interrogation(common_address=1))
        self.assertFalse(connection.counter_interrogation(common_address=1))
        self.assertFalse(connection.clock_sync(common_address=1))
        self.assertFalse(connection.test(common_address=1))
        self.assertFalse(command.transmit(cause=c104.Cot.ACTIVATION))
        self.assertFalse(monitor.read())
        connection.await_bitstring_termination = True
        self.assertTrue(connection.await_bitstring_termination)


class FileTransferRefusalTest(unittest.TestCase):
    def setUp(self):
        self.server = c104.Server(ip="127.0.0.1", port=25384, tick_rate_ms=50)
        self.server.add_station(common_address=5)
        self.client = c104.Client(tick_rate_ms=50)
        self.connection = self.client.add_connection(ip="127.0.0.1", port=25384, init=c104.Init.NONE)
        self.connection.add_station(common_address=5)

    def tearDown(self):
        self.client.stop()
        self.server.stop()

    def connect(self):
        self.server.start()
        self.client.start()
        self.assertTrue(wait_for(lambda: self.connection.is_connected))

    def assert_refused(self, common_address: int = 5):
        with self.assertRaises(c104.FileTransferError):
            self.connection.read_directory(common_address, timeout_ms=2000)
        with self.assertRaises(c104.FileTransferError):
            self.connection.read_file(common_address, 100, 1, timeout_ms=2000)
        self.assertFalse(self.connection.write_file(common_address, 100, 1, b"data", timeout_ms=2000))
        self.assertFalse(self.connection.delete_file(common_address, 100, 1, timeout_ms=2000))
        self.assertFalse(self.connection.query_log(common_address, 100, 1, timeout_ms=2000))

    def test_closed_connection(self):
        self.assert_refused()

    def test_not_offered(self):
        self.assertFalse(self.server.file_transfer_enabled)
        self.connect()
        self.assert_refused()

    def test_no_callbacks(self):
        self.server.file_transfer_enabled = True
        self.connect()
        self.assert_refused()

    def test_unknown_station(self):
        self.server.file_transfer_enabled = True
        self.connect()
        self.assert_refused(common_address=9)

    def test_limits(self):
        self.assertEqual(self.connection.max_file_size, 1048576)
        for invalid in (0, 16777216):
            with self.assertRaises(ValueError):
                self.connection.max_file_size = invalid
        with self.assertRaises(ValueError):
            self.connection.write_file(5, 100, 1, [b"x"] * 256)
        with self.assertRaises(ValueError):
            self.connection.write_file(5, 100, 1, bytes(16777216))

    def test_callbacks_fail(self):
        queries = []

        def on_directory(server: c104.Server, station: c104.Station, io_address: int) -> list[c104.FileInfo]:
            return [] if io_address == 1 else [1, 2]

        def on_request(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int) -> list[bytes] | None:
            if name_of_file == 1:
                raise RuntimeError("storage offline")
            return [1, 2]

        def on_query(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int, start: c104.DateTime | None, stop: c104.DateTime | None) -> bool:
            queries.append((start, stop))
            return True

        self.server.file_transfer_enabled = True
        self.server.on_file_directory(callable=on_directory)
        self.server.on_file_request(callable=on_request)
        self.server.on_file_query(callable=on_query)
        self.connect()
        for io_address in (1, 2):
            with self.assertRaises(c104.FileTransferError):
                self.connection.read_directory(5, io_address, timeout_ms=2000)
        for name_of_file in (1, 2):
            with self.assertRaises(c104.FileTransferError):
                self.connection.read_file(5, 100, name_of_file, timeout_ms=2000)
        start = datetime.datetime(2026, 1, 1, tzinfo=datetime.timezone.utc)
        stop = datetime.datetime(2026, 2, 1, tzinfo=datetime.timezone.utc)
        self.assertTrue(self.connection.query_log(5, 100, 1, start=start, stop=stop))
        self.assertEqual(len(queries), 1)
        self.assertEqual(queries[0][0].value, start)
        self.assertEqual(queries[0][1].value, stop)

    def test_one_transfer_at_a_time(self):
        started = threading.Event()

        def on_request(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int) -> list[bytes] | None:
            started.set()
            time.sleep(1.0)
            return [b"data"]

        self.server.file_transfer_enabled = True
        self.server.on_file_request(callable=on_request)
        self.connect()
        result = []
        reader = threading.Thread(target=lambda: result.append(self.connection.read_file(5, 100, 1)))
        reader.start()
        try:
            self.assertTrue(started.wait(5))
            for call in (
                lambda: self.connection.read_directory(5),
                lambda: self.connection.read_file(5, 100, 2),
                lambda: self.connection.write_file(5, 100, 2, b"data"),
                lambda: self.connection.delete_file(5, 100, 2),
                lambda: self.connection.query_log(5, 100, 2),
            ):
                with self.assertRaises(c104.FileTransferError):
                    call()
        finally:
            reader.join(10)
        self.assertEqual(result, [[b"data"]])


class ArgumentTest(unittest.TestCase):
    def test_add_point(self):
        station = c104.Server(ip="127.0.0.1", port=25385).add_station(common_address=1)
        with self.assertRaises(TypeError):
            station.add_point(1)
        with self.assertRaises(TypeError):
            station.add_point(1, info="single point")
        with warnings.catch_warnings():
            warnings.simplefilter("ignore", DeprecationWarning)
            with self.assertRaises(TypeError):
                station.add_point(1, c104.Type.M_SP_NA_1, type=c104.Type.M_SP_NA_1)
            with self.assertRaises(ValueError):
                station.add_point(1, type=c104.Type.M_EI_NA_1)
        self.assertEqual(station.points, ())

    def test_client_side_point(self):
        client = c104.Client()
        with self.assertRaises(ValueError):
            client.add_connection(ip="127.0.0.1", port=25385, local_ip="127.0.0.1", local_port=70000)
        station = client.add_connection(ip="127.0.0.1", port=25385, init=c104.Init.NONE).add_station(common_address=1)
        with self.assertRaises(ValueError):
            station.add_point(1, info=c104.SingleInfo(True), related_io_address=2)
        with self.assertRaises(ValueError):
            station.add_point(1, info=c104.SingleInfo(True), report_ms=1000)
        point = station.add_point(1, info=c104.SingleInfo(True))
        with self.assertRaises(ValueError):
            point.related_io_address = 2
        with self.assertRaises(ValueError):
            point.report_ms = 1000
        self.assertIsNone(point.selected_by)
        parameter = station.add_point(2, info=c104.ShortParameter(1.0, c104.Kpa.THRESHOLD))
        with self.assertRaises(ValueError):
            parameter.transmit(cause=c104.Cot.SPONTANEOUS)


class ServerLimitTest(unittest.TestCase):
    def test_port_in_use(self):
        first = c104.Server(ip="127.0.0.1", port=25386)
        second = c104.Server(ip="127.0.0.1", port=25386)
        first.start()
        try:
            with self.assertRaises(RuntimeError):
                second.start()
            self.assertFalse(second.is_running)
        finally:
            first.stop()
            second.stop()

    def test_max_connections(self):
        server = c104.Server(ip="127.0.0.1", port=25387, max_connections=1)
        server.max_command_delay = datetime.timedelta(seconds=5)
        server.add_station(common_address=1).add_point(io_address=1, info=c104.SingleCmd(False))
        clients = [c104.Client(command_timeout_ms=1000) for _ in range(2)]
        connections = [c.add_connection(ip="127.0.0.1", port=25387, init=c104.Init.NONE) for c in clients]
        command = connections[0].add_station(common_address=1).add_point(io_address=1, info=c104.SingleCmd(True))
        server.start()
        try:
            clients[0].start()
            self.assertTrue(wait_for(lambda: connections[0].is_connected))
            clients[1].start()
            time.sleep(0.5)
            self.assertFalse(connections[1].is_connected)
            self.assertEqual(server.open_connection_count, 1)
            # a command without time tag is not subject to the maximum delay
            self.assertTrue(command.transmit(cause=c104.Cot.ACTIVATION))
        finally:
            for client in clients:
                client.stop()
            server.stop()


class ExplainTest(unittest.TestCase):
    def test_unnumbered_frames(self):
        for control, name, cause in (
            (0x07, "STARTDT", "ACT"),
            (0x0B, "STARTDT", "CON"),
            (0x13, "STOPDT", "ACT"),
            (0x23, "STOPDT", "CON"),
            (0x43, "TESTFR", "ACT"),
            (0x83, "TESTFR", "CON"),
        ):
            explained = c104.explain_bytes_dict(apdu=bytes([0x68, 0x04, control, 0, 0, 0]))
            self.assertEqual(explained["format"], "U")
            self.assertEqual(explained["type"], name)
            self.assertEqual(explained["cot"], cause)


if __name__ == "__main__":
    unittest.main()
