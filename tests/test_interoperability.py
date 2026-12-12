"""Evidence for the interoperability list of IEC 60870-5-104 clause 9 (ticket H2 of the v3 plan).

The list itself lives in ``tests/interoperability.py``. This module

* checks the table: every supported check box names a positive and a negative test (or why no negative test makes
  sense), every named test exists, ``docs/source/interoperability.rst`` is generated from the current table, and the
  defaults of the table are the defaults of c104;
* checks the assignment of causes of transmission to type identifications (9.5) against ``Point.transmit``;
* sends every supported process information type over a loopback connection (positive) and every command type to an
  unknown information object address (negative).
"""

from __future__ import annotations  # callback signatures with "X | None" on python 3.9

import os
import pathlib
import re
import sys
import threading
import time
import unittest

import c104

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import interoperability as table  # noqa: E402

TESTS = pathlib.Path(__file__).resolve().parent
ROOT = TESTS.parent
PORT = 25370


def wait_for(predicate, timeout_s=5.0, interval_s=0.02):
    deadline = time.time() + timeout_s
    while time.time() < deadline:
        if predicate():
            return True
        time.sleep(interval_s)
    return predicate()


def cot_values(column: str) -> list[int]:
    """the causes of one column of the assignment table: '3' -> [3], '20..36' -> [20, 36]"""
    if ".." in column:
        first, last = column.split("..")
        return [int(first), int(last)]
    return [int(column)]


def make_info(type_: c104.Type) -> tuple[c104.Information, bool]:
    info = c104.Information.from_type(type_)
    return info, table.TYPES[type_.name]["time_tag"]


class TableTest(unittest.TestCase):
    """the interoperability table is complete and consistent"""

    def test_every_supported_entry_has_evidence(self):
        for entry in table.entries():
            if not entry.supported:
                continue
            with self.subTest(entry=entry.key):
                self.assertTrue(entry.positive, "no positive test")
                self.assertTrue(entry.negative or entry.no_negative, "no negative test and no reason")

    def test_every_named_test_exists(self):
        cpp = "\n".join(p.read_text(encoding="utf-8") for p in TESTS.glob("*.cpp"))
        cpp_names = set(re.findall(r'TEST_CASE\(\s*"([^"]+)"', cpp))
        for entry in table.entries():
            for ref in entry.positive + entry.negative:
                with self.subTest(entry=entry.key, ref=ref):
                    kind, _, name = ref.partition(":")
                    if kind == "cpp":
                        self.assertIn(name, cpp_names)
                    else:
                        self.assertEqual(kind, "py")
                        module, cls, method = name.split(".")
                        mod = __import__(module) if module != __name__ else sys.modules[__name__]
                        self.assertTrue(hasattr(getattr(mod, cls), method), name)

    def test_document_is_generated(self):
        path = ROOT / "docs" / "source" / "interoperability.rst"
        self.assertEqual(path.read_text(encoding="utf-8").replace("\r\n", "\n"), table.render_rst(),
                         "run: python tests/interoperability.py --write")

    def test_defaults(self):
        server = c104.Server(ip="127.0.0.1", port=PORT + 9)
        client = c104.Client()
        connection = client.add_connection(ip="127.0.0.1")
        for params in (server.protocol_parameters, connection.protocol_parameters):
            self.assertEqual(params.connection_timeout, table.TIMEOUTS["t0"])
            self.assertEqual(params.message_timeout, table.TIMEOUTS["t1"])
            self.assertEqual(params.confirm_interval, table.TIMEOUTS["t2"])
            self.assertEqual(params.keep_alive_interval, table.TIMEOUTS["t3"])
            self.assertEqual(params.send_window_size, table.WINDOWS["k"])
            self.assertEqual(params.receive_window_size, table.WINDOWS["w"])
        self.assertEqual(c104.Server().port, table.PORT)
        self.assertEqual(connection.port, table.PORT)

    def test_common_address_range(self):
        server = c104.Server(ip="127.0.0.1", port=PORT + 8)
        client = c104.Client()
        connection = client.add_connection(ip="127.0.0.1", port=PORT + 8)
        for owner in (server, connection):
            for common_address in (0, 65535):
                with self.subTest(owner=type(owner).__name__, common_address=common_address):
                    with self.assertRaises(ValueError):
                        owner.add_station(common_address=common_address)
            self.assertIsNotNone(owner.add_station(common_address=1))
            self.assertIsNotNone(owner.add_station(common_address=65534))
            self.assertIsNone(owner.add_station(common_address=1))

    def test_ranges(self):
        params = c104.Server(ip="127.0.0.1", port=PORT + 8).protocol_parameters
        for name, value in (("connection_timeout", 0), ("connection_timeout", 256), ("message_timeout", 0),
                            ("confirm_interval", 256), ("send_window_size", 0), ("send_window_size", 32768)):
            with self.subTest(parameter=name, value=value), self.assertRaises(ValueError):
                setattr(params, name, value)
        with self.assertRaises(ValueError):
            params.confirm_interval = params.message_timeout  # t2 < t1


class CauseAssignmentTest(unittest.TestCase):
    """9.5 assignment of causes of transmission to type identifications, as Point.transmit applies it"""

    def check(self, station, type_, allowed_for_role):
        info, time_tag = make_info(type_)
        point = station.add_point(io_address=self.ioa, info=info, timestamped=time_tag)
        self.ioa += 1
        for column in table.COT_COLUMNS:
            for value in cot_values(column):
                cot = c104.Cot(value)
                wire = type_.name
                if value in table.UNTAGGED_CAUSES:
                    wire = table.UNTAGGED_TWIN.get(wire, wire)
                expected = column in table.TYPES[wire]["causes"] and allowed_for_role(value)
                with self.subTest(type=type_.name, cot=value):
                    try:
                        point.transmit(cause=cot)
                        refused = False
                    except ValueError:
                        refused = True
                    self.assertEqual(not refused, expected)

    def test_server(self):
        self.ioa = 1
        server = c104.Server(ip="127.0.0.1", port=PORT + 7)
        station = server.add_station(common_address=1)
        for name, spec in table.TYPES.items():
            if not spec["point"] or not spec["supported"]:
                continue
            type_ = getattr(c104.Type, name)
            if spec["group"] == "monitor":
                self.check(station, type_, lambda cot: True)
            elif name.startswith("C_"):
                # a server confirms, terminates and mirrors commands
                self.check(station, type_, lambda cot: cot in (7, 9, 10, 44, 45, 46, 47))
            else:
                # a server confirms and reports parameters, it never activates one
                self.check(station, type_, lambda cot: cot != 6)

    def test_client(self):
        self.ioa = 1
        client = c104.Client()  # the station needs its client alive
        connection = client.add_connection(ip="127.0.0.1", port=PORT + 6, init=c104.Init.NONE)
        station = connection.add_station(common_address=1)
        for name, spec in table.TYPES.items():
            if not spec["point"] or not spec["supported"] or spec["group"] == "monitor":
                continue
            if name.startswith("C_"):
                self.check(station, getattr(c104.Type, name), lambda cot: cot in (6, 8))
            else:
                self.check(station, getattr(c104.Type, name), lambda cot: cot == 6)


class _Loopback(unittest.TestCase):
    port = PORT

    @classmethod
    def setUpClass(cls):
        cls.lock = threading.Lock()
        cls.received = []
        cls.server = c104.Server(ip="127.0.0.1", port=cls.port, tick_rate_ms=50)
        cls.server.auto_end_of_initialization = False
        cls.sv_station = cls.server.add_station(common_address=5)
        cls.client = c104.Client(tick_rate_ms=50, command_timeout_ms=3000)
        cls.connection = cls.client.add_connection(ip="127.0.0.1", port=cls.port, init=c104.Init.NONE)
        cls.cl_station = cls.connection.add_station(common_address=5)
        cls.add_points()
        cls.server.start()
        cls.client.start()
        if not (wait_for(lambda: cls.connection.is_started, 5) and wait_for(lambda: cls.server.has_active_connections, 5)):
            cls.tearDownClass()
            raise RuntimeError("no loopback connection")

    @classmethod
    def tearDownClass(cls):
        cls.client.stop()
        cls.server.stop()

    @classmethod
    def record(cls, point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage) -> c104.ResponseState:
        with cls.lock:
            cls.received.append((point.io_address, message.type, message.cot))
        return c104.ResponseState.SUCCESS

    def got(self, ioa):
        with self.lock:
            return [(t, cot) for i, t, cot in self.received if i == ioa]


def _types(group):
    return [name for name, spec in table.TYPES.items() if spec["group"] == group and spec["point"] and spec["supported"]]


class MonitorTypeTest(_Loopback):
    """every supported type of process information in monitor direction arrives as sent (positive)"""

    port = PORT + 1

    @classmethod
    def add_points(cls):
        cls.points = {}
        for index, name in enumerate(_types("monitor")):
            type_ = getattr(c104.Type, name)
            ioa = 100 + index
            info, time_tag = make_info(type_)
            cls.points[name] = cls.sv_station.add_point(io_address=ioa, info=info, timestamped=time_tag)
            info, time_tag = make_info(type_)
            cls.cl_station.add_point(io_address=ioa, info=info, timestamped=time_tag).on_receive(callable=cls.record)

    def round_trip(self, name):
        point = self.points[name]
        self.assertTrue(point.transmit(cause=c104.Cot.SPONTANEOUS))
        self.assertTrue(wait_for(lambda: self.got(point.io_address)))
        self.assertEqual(self.got(point.io_address)[0], (getattr(c104.Type, name), c104.Cot.SPONTANEOUS))


class CommandTypeTest(_Loopback):
    """every supported command type is confirmed (positive) and refused for an unknown address (negative)"""

    port = PORT + 2

    @classmethod
    def add_points(cls):
        cls.points = {}
        cls.unknown = {}
        for index, name in enumerate(_types("control")):
            type_ = getattr(c104.Type, name)
            if not name.startswith("C_"):
                continue
            ioa = 200 + index
            info, time_tag = make_info(type_)
            cls.sv_station.add_point(io_address=ioa, info=info, timestamped=time_tag).on_receive(callable=cls.record)
            info, time_tag = make_info(type_)
            cls.points[name] = cls.cl_station.add_point(io_address=ioa, info=info, timestamped=time_tag)
            info, time_tag = make_info(type_)
            cls.unknown[name] = cls.cl_station.add_point(io_address=900 + index, info=info, timestamped=time_tag)

    def command(self, name):
        point = self.points[name]
        self.assertTrue(point.transmit(cause=c104.Cot.ACTIVATION))
        self.assertTrue(wait_for(lambda: self.got(point.io_address)))
        self.assertEqual(self.got(point.io_address)[0], (getattr(c104.Type, name), c104.Cot.ACTIVATION))

    def unknown_address(self, name):
        # the server mirrors the command with COT 47 (unknown IOA), negative
        self.assertFalse(self.unknown[name].transmit(cause=c104.Cot.ACTIVATION))


class AddressTest(_Loopback):
    """common address two octets, information object address three octets, cause with originator (9.5)"""

    port = PORT + 5

    @classmethod
    def add_points(cls):
        cls.messages = []

        def on_receive(point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage) -> c104.ResponseState:
            with cls.lock:
                cls.messages.append((message.common_address, message.io_address, message.originator_address))
            return c104.ResponseState.SUCCESS

        cls.far = cls.server.add_station(common_address=65534).add_point(io_address=0xFFFFFF, info=c104.ShortInfo(1.0))
        cls.connection.add_station(common_address=65534).add_point(
            io_address=0xFFFFFF, info=c104.ShortInfo(0.0)).on_receive(callable=on_receive)

    def test_largest_addresses(self):
        self.assertTrue(self.far.transmit(cause=c104.Cot.SPONTANEOUS, originator=255))
        self.assertTrue(wait_for(lambda: self.messages))
        self.assertEqual(self.messages[0], (65534, 0xFFFFFF, 255))


class QualifierTest(_Loopback):
    """the qualifier of command reaches the server unchanged (9.6 command transmission)"""

    port = PORT + 3

    @classmethod
    def add_points(cls):
        cls.qualifiers = []

        def on_receive(point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage) -> c104.ResponseState:
            with cls.lock:
                cls.qualifiers.append(message.info.qualifier)
            return c104.ResponseState.SUCCESS

        cls.sv_station.add_point(io_address=300, info=c104.SingleCmd(False)).on_receive(callable=on_receive)
        cls.command = cls.cl_station.add_point(io_address=300, info=c104.SingleCmd(False))

    def test_qualifiers(self):
        expected = [c104.Qoc.NONE, c104.Qoc.SHORT_PULSE, c104.Qoc.LONG_PULSE, c104.Qoc.PERSISTENT]
        with self.lock:
            self.qualifiers.clear()
        for qualifier in expected:
            self.command.info = c104.SingleCmd(True, qualifier=qualifier)
            self.assertTrue(self.command.transmit(cause=c104.Cot.ACTIVATION))
        self.assertTrue(wait_for(lambda: len(self.qualifiers) == 4))
        self.assertEqual(self.qualifiers, expected)

    def test_back_to_back_commands(self):
        # the server terminates direct commands (ACT_TERM, DEC-11); the
        # termination of one command must not fail the next one to the same
        # address, which waits for its ACT_CON only
        for value in (True, False, True, False, True):
            self.command.info = c104.SingleCmd(value)
            self.assertTrue(self.command.transmit(cause=c104.Cot.ACTIVATION))


class FileKindTest(_Loopback):
    """c104 moves the structured file kinds as bytes (9.6 file transfer, DEC-16)"""

    port = PORT + 4
    sections = {2: [b"disturbance"], 3: [bytes([30, 1, 3, 0, 5, 0])], 4: [b"recorded", b"analogue"]}

    @classmethod
    def add_points(cls):
        cls.stored = {}

        def on_request(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int) -> list[bytes] | None:
            return cls.sections.get(name_of_file)

        def on_announced(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int, length: int) -> bool:
            return True

        def on_received(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int, sections: list[bytes]) -> c104.ResponseState:
            cls.stored[name_of_file] = sections
            return c104.ResponseState.SUCCESS

        def on_query(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int, start: c104.DateTime | None, stop: c104.DateTime | None) -> bool:
            return name_of_file == 3

        cls.server.file_transfer_enabled = True
        cls.server.on_file_request(callable=on_request)
        cls.server.on_file_announced(callable=on_announced)
        cls.server.on_file_received(callable=on_received)
        cls.server.on_file_query(callable=on_query)

    def test_structured_kinds(self):
        for name_of_file, sections in self.sections.items():
            with self.subTest(name_of_file=name_of_file):
                self.assertEqual(self.connection.read_file(5, 100, name_of_file), sections)
                self.assertTrue(self.connection.write_file(5, 101, name_of_file, sections))
                self.assertEqual(self.stored[name_of_file], sections)

    def test_query_log_refused(self):
        self.assertTrue(self.connection.query_log(5, 100, 3))
        self.assertFalse(self.connection.query_log(5, 100, 4))


for _name in _types("monitor"):
    setattr(MonitorTypeTest, f"test_{_name}", lambda self, n=_name: self.round_trip(n))
for _name in _types("control"):
    if _name.startswith("C_"):
        setattr(CommandTypeTest, f"test_{_name}", lambda self, n=_name: self.command(n))
        setattr(CommandTypeTest, f"test_{_name}_unknown_ioa", lambda self, n=_name: self.unknown_address(n))


if __name__ == "__main__":
    unittest.main()
