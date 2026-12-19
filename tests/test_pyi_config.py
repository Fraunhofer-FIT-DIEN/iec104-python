"""c104.config: the configuration of servers and clients as dict and as YAML"""

from __future__ import annotations

import datetime
import os
import sys
import tempfile
import time
import unittest

import c104
import c104.config

try:
    import yaml  # noqa: F401

    HAS_YAML = True
except ImportError:
    HAS_YAML = False

EXAMPLE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "examples", "plant.yaml")
PORT = 25430


def wait_for(condition, timeout: float = 5.0) -> bool:
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if condition():
            return True
        time.sleep(0.02)
    return condition()


def point_types() -> list[c104.Type]:
    result = []
    for point_type in c104.Type.__members__.values():
        try:
            c104.Information.from_type(point_type)
        except ValueError:
            continue
        result.append(point_type)
    return result


def build_server(port: int) -> c104.Server:
    server = c104.Server(
        ip="127.0.0.1", port=port, select_timeout_ms=5000, mode=c104.ServerMode.MULTIPLE_REDUNDANCY_GROUPS
    )
    server.add_redundancy_group(name="control-centre", allowed_clients=["127.0.0.1"])
    server.add_redundancy_group(name="others", allowed_clients=[])
    server.counter_freeze_enabled = True
    server.max_command_delay = datetime.timedelta(seconds=2.5)
    server.protocol_parameters.send_window_size = 20
    station = server.add_station(common_address=47)
    station.timezone_offset = datetime.timedelta(hours=1)
    station.daylight_saving_time = True
    station.clock_sync_timeout = datetime.timedelta(minutes=10)
    point = station.add_point(io_address=100, info=c104.ShortInfo(230.5, c104.Quality.Invalid), report_ms=1000)
    point.groups = [1, 3]
    station.add_point(io_address=200, info=c104.DoubleInfo(c104.Double.ON, recorded_at=datetime.datetime.now()))
    station.add_point(
        io_address=300,
        info=c104.SingleCmd(False),
        related_io_address=200,
        command_mode=c104.CommandMode.SELECT_AND_EXECUTE,
    )
    station.add_point(io_address=400, info=c104.ShortParameter(1.5, c104.Kpa.LOW_LIMIT))
    station.add_point(io_address=401, info=c104.BinaryInfo(c104.Byte32(0xCAFE)))
    station.add_point(io_address=402, info=c104.StepInfo(c104.Int7(-5), False))
    station.add_point(io_address=403, info=c104.NormalizedInfo(c104.NormalizedFloat(0.25)))
    station.add_point(
        io_address=404,
        info=c104.StatusAndChanged(c104.PackedSingle.I0 | c104.PackedSingle.I3, c104.PackedSingle()),
    )
    counter = station.add_point(io_address=405, info=c104.BinaryCounterInfo(1500))
    counter.transmit_on_freeze = True
    station.add_magic_point(io_address=500)
    station.add_magic_point(io_address=501).info = c104.ScaledInfo(c104.Int16(7))
    other = server.add_station(common_address=48)
    for io_address, point_type in enumerate(point_types(), 1):
        other.add_point(io_address=io_address, info=c104.Information.from_type(point_type))
    return server


def build_client(port: int) -> c104.Client:
    client = c104.Client(command_timeout_ms=3000)
    client.originator_address = 5
    first = client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.INTERROGATION)
    second = client.add_connection(ip="127.0.0.2", port=port, local_ip="127.0.0.1")
    client.add_redundancy_group(connections=[first, second])
    first.accept_test_frames = True
    first.protocol_parameters.keep_alive_interval = 10
    station = first.add_station(common_address=47)
    station.add_point(io_address=100, info=c104.ShortInfo(0.0))
    station.add_point(io_address=300, info=c104.SingleCmd(False), command_mode=c104.CommandMode.SELECT_AND_EXECUTE)
    client.add_connection(ip="127.0.0.1", port=port + 1, init=c104.Init.NONE)
    return client


class DictTest(unittest.TestCase):
    def roundtrip(self, **options) -> dict:
        data = c104.config.to_dict(build_server(PORT), build_client(PORT), **options)
        config = c104.config.from_dict(data)
        self.assertEqual(c104.config.to_dict(*config.servers, *config.clients, **options), data)
        return data

    def test_roundtrip(self):
        for options in ({}, {"values": True}, {"full": True}, {"values": True, "full": True}):
            with self.subTest(**options):
                self.roundtrip(**options)

    def test_objects_are_rebuilt(self):
        config = c104.config.from_dict(c104.config.to_dict(build_server(PORT), build_client(PORT), values=True))
        self.assertEqual((len(config.servers), len(config.clients)), (1, 1))
        self.assertIn("servers=1, clients=1", repr(config))
        server, client = config.servers[0], config.clients[0]
        self.assertFalse(server.is_running)
        self.assertEqual((server.ip, server.port, server.select_timeout_ms), ("127.0.0.1", PORT, 5000))
        self.assertEqual(server.mode, c104.ServerMode.MULTIPLE_REDUNDANCY_GROUPS)
        self.assertEqual(server.redundancy_groups, ["control-centre", "others"])
        self.assertEqual(server.get_redundancy_group_clients("control-centre"), ["127.0.0.1"])
        self.assertEqual(server.get_redundancy_group_clients("others"), [])
        self.assertEqual(server.max_command_delay, datetime.timedelta(seconds=2.5))
        self.assertEqual(server.protocol_parameters.send_window_size, 20)
        station = server.get_station(common_address=47)
        self.assertEqual(station.timezone_offset, datetime.timedelta(hours=1))
        self.assertEqual(station.clock_sync_timeout, datetime.timedelta(minutes=10))
        point = station.get_point(io_address=100)
        self.assertEqual((point.type, point.value), (c104.Type.M_ME_NC_1, 230.5))
        self.assertEqual((point.report_ms, point.groups), (1000, (1, 3)))
        self.assertIn(c104.Quality.Invalid, point.quality)
        self.assertEqual(station.get_point(io_address=200).type, c104.Type.M_DP_TB_1)
        self.assertEqual(station.get_point(io_address=200).value, c104.Double.ON)
        command = station.get_point(io_address=300)
        self.assertEqual((command.related_io_address, command.command_mode), (200, c104.CommandMode.SELECT_AND_EXECUTE))
        self.assertEqual(station.get_point(io_address=400).info.kind, c104.Kpa.LOW_LIMIT)
        self.assertEqual(int(station.get_point(io_address=401).value), 0xCAFE)
        self.assertEqual(int(station.get_point(io_address=402).value), -5)
        self.assertAlmostEqual(float(station.get_point(io_address=403).value), 0.25, places=4)
        self.assertIn(c104.PackedSingle.I3, station.get_point(io_address=404).value)
        self.assertNotIn(c104.PackedSingle.I1, station.get_point(io_address=404).value)
        self.assertTrue(station.get_point(io_address=405).transmit_on_freeze)
        self.assertTrue(station.get_point(io_address=500).is_magic)
        self.assertIsNone(station.get_point(io_address=500).info)
        self.assertEqual(station.get_point(io_address=501).type, c104.Type.M_ME_NB_1)
        self.assertEqual(
            [p.type for p in server.get_station(common_address=48).points],
            point_types(),
        )
        self.assertEqual((client.command_timeout_ms, client.originator_address), (3000, 5))
        first, second, third = client.connections
        self.assertEqual((first.init, third.init), (c104.Init.INTERROGATION, c104.Init.NONE))
        self.assertEqual(second.local_ip, "127.0.0.1")
        self.assertEqual(client.redundancy_groups, [(first, second)])
        self.assertEqual(third.redundancy_group, ())
        self.assertTrue(first.accept_test_frames)
        self.assertEqual(first.protocol_parameters.keep_alive_interval, 10)
        self.assertEqual(len(first.get_station(common_address=47).points), 2)

    def test_defaults_are_left_out(self):
        server = c104.Server(ip="127.0.0.1", port=PORT)
        server.add_station(common_address=1).add_point(io_address=7, info=c104.ShortInfo(1.0))
        client = c104.Client()
        client.add_connection(ip="127.0.0.1", port=PORT)
        self.assertEqual(
            c104.config.to_dict(server, client),
            {
                "version": 1,
                "servers": [
                    {
                        "ip": "127.0.0.1",
                        "port": PORT,
                        "stations": [{"common_address": 1, "points": [{"io_address": 7, "type": "M_ME_NC_1"}]}],
                    }
                ],
                "clients": [{"connections": [{"ip": "127.0.0.1", "port": PORT, "stations": []}]}],
            },
        )
        full = c104.config.to_dict(server, full=True)["servers"][0]
        self.assertEqual(full["tick_rate_ms"], 100)
        self.assertEqual(full["protocol_parameters"]["send_window_size"], 12)
        self.assertEqual(full["stations"][0]["points"][0]["command_mode"], "DIRECT")
        self.assertNotIn("value", full["stations"][0]["points"][0])

    def test_only_servers_and_clients(self):
        self.assertEqual(c104.config.to_dict(), {"version": 1})
        with self.assertRaises(TypeError):
            c104.config.to_dict(c104.ShortInfo(1.0))
        config = c104.config.from_dict({})
        self.assertEqual((config.servers, config.clients), ([], []))

    def test_wrong_configurations_name_the_place(self):
        point = {"io_address": 5, "type": "M_ME_NC_1"}

        def server(**station) -> dict:
            return {"servers": [{"stations": [dict({"common_address": 1}, **station)]}]}

        cases = [
            ([], "configuration: expected a mapping"),
            ({"version": 9}, "configuration: version 9 is not supported"),
            ({"hosts": []}, "configuration: unknown setting hosts"),
            ({"servers": {}}, "servers: expected a list"),
            ({"servers": [{"port": 1, "foo": 2}]}, "servers[0]: unknown setting foo"),
            ({"servers": [{"mode": 3}]}, "servers[0]: mode: 3 is not a member of c104.ServerMode"),
            ({"servers": [{"port": "x"}]}, "servers[0]: server: the value has the wrong type"),
            ({"servers": [{"protocol_parameters": {"t9": 1}}]}, "servers[0].protocol_parameters: unknown setting t9"),
            ({"servers": [{"redundancy_groups": [{}]}]}, "servers[0].redundancy_groups[0]: name is missing"),
            ({"servers": [{"stations": [{}]}]}, "servers[0].stations[0]: common_address is missing"),
            (server(timezone_offset="abc"), "servers[0].stations[0]: timezone_offset: timezone_offset is a number"),
            (server(points=[{"type": "M_ME_NC_1"}]), "servers[0].stations[0].points[0]: io_address is missing"),
            (server(points=[{"io_address": 5}]), "servers[0].stations[0].points[0]: type is missing"),
            (server(points=[dict(point, type="M_XX")]), "points[0]: type: 'M_XX' is not a member of c104.Type"),
            (server(points=[dict(point, type="C_IC_NA_1")]), "points[0]: type: "),
            (server(points=[point, point]), "points[1]: the station has a point with io_address 5 already"),
            (server(points=[dict(point, report_ms="often")]), "points[0]: report_ms: the value has the wrong type"),
            (server(points=[dict(point, kind="THRESHOLD")]), "points[0]: kind is a setting of the parameter types"),
            (server(points=[dict(point, type="C_SC_NA_1", groups=[1])]), "points[0]: groups: "),
            (server(points=[dict(point, type="M_DP_NA_1", value="nope")]), "points[0]: value: 'nope' is not a"),
            (server(points=[dict(point, type="C_SC_NA_1", quality=[])]), "points[0]: this point has no quality"),
            (server(points=[{"io_address": 5, "magic": True, "value": 1}]), "points[0]: a value needs a type"),
            ({"servers": [{"stations": [{"common_address": 1}, {"common_address": 1}]}]}, "stations[1]: a station with"),
            ({"clients": [{"connections": [{"port": 5}]}]}, "clients[0].connections[0]: ip is missing"),
            (
                {"clients": [{"connections": [{"ip": "127.0.0.1"}, {"ip": "127.0.0.1"}]}]},
                "clients[0].connections[1]: a connection to 127.0.0.1 port 2404 exists already",
            ),
            ({"clients": [{"connections": [{"ip": "127.0.0.1", "init": "SOME"}]}]}, "connections[0]: init: 'SOME'"),
        ]
        for data, expected in cases:
            with self.subTest(expected=expected):
                with self.assertRaises(c104.config.ConfigError) as raised:
                    c104.config.from_dict(data)
                self.assertIn(expected, str(raised.exception))
                self.assertIsInstance(raised.exception, ValueError)

    def test_yaml_functions_name_the_missing_package(self):
        hidden = sys.modules.get("yaml")
        sys.modules["yaml"] = None
        try:
            with self.assertRaises(ImportError) as raised:
                c104.config.dumps()
            self.assertIn("pip install c104[yaml]", str(raised.exception))
        finally:
            if hidden is None:
                del sys.modules["yaml"]
            else:
                sys.modules["yaml"] = hidden


@unittest.skipUnless(HAS_YAML, "PyYAML is not installed")
class YamlTest(unittest.TestCase):
    def test_roundtrip(self):
        for options in ({}, {"values": True, "full": True}):
            with self.subTest(**options):
                text = c104.config.dumps(build_server(PORT), build_client(PORT), **options)
                config = c104.config.loads(text)
                self.assertEqual(c104.config.dumps(*config.servers, *config.clients, **options), text)

    def test_a_point_takes_one_line(self):
        text = c104.config.dumps(build_server(PORT), values=True)
        self.assertTrue(text.startswith("version: 1\nservers:\n- ip: 127.0.0.1\n"))
        self.assertIn(
            "    - {io_address: 100, type: M_ME_NC_1, report_ms: 1000, groups: [1, 3], value: 230.5, "
            "quality: [Invalid]}\n",
            text,
        )
        self.assertIn("    - {io_address: 500, magic: true}\n", text)
        points = sum(len(station.points) for station in build_server(PORT).stations)
        self.assertEqual(sum(1 for line in text.splitlines() if line.lstrip().startswith("- {io_address")), points)

    def test_file(self):
        with tempfile.TemporaryDirectory() as folder:
            path = os.path.join(folder, "plant.yaml")
            c104.config.save(path, build_server(PORT), build_client(PORT), values=True)
            with open(path, encoding="utf-8") as file:
                self.assertEqual(file.read(), c104.config.dumps(build_server(PORT), build_client(PORT), values=True))
            config = c104.config.load(path)
        self.assertEqual(len(config.servers[0].stations), 2)
        self.assertEqual(len(config.clients[0].connections), 3)

    def test_wrong_text(self):
        for text, expected in (
            ("servers: [", "configuration: not valid YAML"),
            ("- 1", "configuration: expected a mapping"),
            ("!!python/object/apply:os.getcwd []", "configuration: not valid YAML"),
        ):
            with self.subTest(text=text):
                with self.assertRaises(c104.config.ConfigError) as raised:
                    c104.config.loads(text)
                self.assertIn(expected, str(raised.exception))

    def test_unquoted_on_and_off(self):
        # YAML 1.1 turns an unquoted ON into a boolean
        text = (
            "servers:\n- stations:\n  - common_address: 1\n    points:\n"
            "    - {io_address: 1, type: M_DP_NA_1, value: ON}\n"
            "    - {io_address: 2, type: M_DP_NA_1, value: OFF}\n"
            "    - {io_address: 3, type: M_DP_NA_1, value: INTERMEDIATE}\n"
        )
        points = c104.config.loads(text).servers[0].stations[0].points
        self.assertEqual([p.value for p in points], [c104.Double.ON, c104.Double.OFF, c104.Double.INTERMEDIATE])

    def test_example_file_runs(self):
        with open(EXAMPLE, encoding="utf-8") as file:
            text = file.read().replace("port: 2404", "port: {0}".format(PORT + 2))
        config = c104.config.loads(text)
        server, client = config.servers[0], config.clients[0]
        connection = client.connections[0]
        self.assertEqual(connection.protocol_parameters.keep_alive_interval, 10)
        station = server.get_station(common_address=47)
        self.assertEqual(station.get_point(io_address=101).type, c104.Type.M_ME_TF_1)
        self.assertEqual(station.get_point(io_address=400).info.kind, c104.Kpa.THRESHOLD)
        measured = connection.get_station(common_address=47).get_point(io_address=100)
        switch = connection.get_station(common_address=47).get_point(io_address=200)
        command = connection.get_station(common_address=47).get_point(io_address=201)

        # callbacks are not part of a file: the program assigns them to the loaded objects
        def on_switch(
            point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
        ) -> c104.ResponseState:
            station.get_point(io_address=200).value = point.value
            return c104.ResponseState.SUCCESS

        station.get_point(io_address=201).on_receive(callable=on_switch)
        server.start()
        client.start()
        try:
            # the interrogation at connect brings the values of the file
            self.assertTrue(wait_for(lambda: measured.value == 230.0 and switch.value == c104.Double.OFF))
            command.value = c104.Double.ON
            self.assertTrue(command.transmit(cause=c104.Cot.ACTIVATION))
            self.assertTrue(wait_for(lambda: switch.value == c104.Double.ON))
        finally:
            client.stop()
            server.stop()


if __name__ == "__main__":
    unittest.main()
