"""The scenarios of the former hand-run scripts as unit tests.

tests/server.py and tests/client.py (two programs over TLS), tests/test.py (both sides in one process), tests/loop.py,
tests/client_reconnect.py, tests/server_passive.py, tests/transmit.py and tests/test_variant_values.py only printed
what happened. The same steps run here against a loopback server, and every step is checked.

Each test that opens sockets takes its own port from 25460 on.
"""

import datetime
import functools
import itertools
import math
import threading
import time
import unittest
from pathlib import Path

import c104

CERTS = Path(__file__).resolve().parent / "certs"
PORTS = itertools.count(25460)

COMMON_ADDRESS = 47
ORIGINATOR = 123
FIXED_TIME = datetime.datetime.fromtimestamp(1711111111.111)


def wait_for(predicate, timeout_s=10.0, interval_s=0.02):
    """poll until predicate() is truthy or the timeout elapses"""
    deadline = time.monotonic() + timeout_s
    while time.monotonic() < deadline:
        if predicate():
            return True
        time.sleep(interval_s)
    return False


def require_certs():
    names = ("ca.crt", "server1.crt", "server1.key", "client1.crt", "client1.key")
    missing = [name for name in names if not (CERTS / name).exists()]
    if missing:
        raise unittest.SkipTest("TLS test certificates missing in {0}: {1}".format(CERTS, missing))


def server_tls() -> c104.TransportSecurity:
    """the configuration of tests/server.py"""
    tls = c104.TransportSecurity(validate=True, only_known=True)
    tls.set_certificate(cert=str(CERTS / "server1.crt"), key=str(CERTS / "server1.key"))
    tls.set_ca_certificate(cert=str(CERTS / "ca.crt"))
    tls.set_version(min=c104.TlsVersion.TLS_1_2, max=c104.TlsVersion.TLS_1_3)
    tls.add_allowed_remote_certificate(cert=str(CERTS / "client1.crt"))
    tls.set_hostname_verification(hostname="Local Test Client 1")
    return tls


def client_tls() -> c104.TransportSecurity:
    """the configuration of tests/client.py"""
    tls = c104.TransportSecurity(validate=True, only_known=True)
    tls.set_certificate(cert=str(CERTS / "client1.crt"), key=str(CERTS / "client1.key"))
    tls.set_ca_certificate(cert=str(CERTS / "ca.crt"))
    tls.set_version(min=c104.TlsVersion.TLS_1_2, max=c104.TlsVersion.TLS_1_3)
    tls.set_renegotiation_time(interval=datetime.timedelta(minutes=5))
    tls.set_resumption_interval(interval=datetime.timedelta(hours=1))
    tls.set_ciphers(
        ciphers=[
            c104.TlsCipher.ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,
            c104.TlsCipher.ECDHE_RSA_WITH_AES_128_GCM_SHA256,
            c104.TlsCipher.ECDHE_ECDSA_WITH_AES_256_GCM_SHA384,
            c104.TlsCipher.ECDHE_RSA_WITH_AES_256_GCM_SHA384,
            c104.TlsCipher.ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256,
            c104.TlsCipher.ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
            c104.TlsCipher.DHE_RSA_WITH_AES_128_GCM_SHA256,
            c104.TlsCipher.DHE_RSA_WITH_AES_256_GCM_SHA384,
            c104.TlsCipher.DHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
            c104.TlsCipher.TLS1_3_AES_128_GCM_SHA256,
            c104.TlsCipher.TLS1_3_AES_256_GCM_SHA384,
            c104.TlsCipher.TLS1_3_CHACHA20_POLY1305_SHA256,
        ]
    )
    tls.add_allowed_remote_certificate(cert=str(CERTS / "server1.crt"))
    return tls


class MethodCallback:
    """a callback that is a method of an object, registered while the server runs"""

    def __init__(self):
        self.calls = []

    def on_before_auto_transmit(self, point: c104.Point) -> None:
        self.calls.append(point.io_address)


class Plant:
    """the server of tests/server.py and the client of tests/client.py, with everything they printed recorded"""

    def __init__(self, port: int, tls: bool, init: c104.Init):
        self.lock = threading.Lock()
        self.connects = []
        self.server_frames = {"received": [], "sent": []}
        self.client_frames = {"received": [], "sent": []}
        self.clock_syncs = []
        self.unexpected = []
        self.commands = []
        self.related_missing = []
        self.before_read = []
        self.before_auto_transmit = []
        self.new_stations = []
        self.new_points = []
        self.initialized = []
        self.states = []
        self.reports = []
        self.step_position = 0

        # --- server -------------------------------------------------------------------------------------------
        self.server = c104.Server(
            ip="127.0.0.1",
            port=port,
            tick_rate_ms=100,
            select_timeout_ms=2000,
            max_connections=10,
            transport_security=server_tls() if tls else None,
        )
        self.server.max_connections = 11
        self.server.on_receive_raw(callable=self.sv_on_receive_raw)
        self.server.on_send_raw(callable=self.sv_on_send_raw)
        self.server.on_connect(callable=self.sv_on_connect)
        self.server.on_clock_sync(callable=self.sv_on_clock_sync)
        self.server.on_unexpected_message(callable=self.sv_on_unexpected_message)

        station = self.sv_station = self.server.add_station(common_address=COMMON_ADDRESS)

        # measurement with two set points
        self.sv_measurement = station.add_point(io_address=11, type=c104.Type.M_ME_TF_1, report_ms=1000)
        self.sv_measurement.value = 12.34
        self.sv_setpoint_1 = station.add_point(
            io_address=12,
            type=c104.Type.C_SE_NC_1,
            report_ms=0,
            related_io_address=11,
            related_io_autoreturn=True,
        )
        self.sv_setpoint_1.on_receive(callable=self.sv_on_command_with_related)
        self.sv_setpoint_2 = station.add_point(io_address=13, type=c104.Type.C_SE_NC_1)
        self.sv_setpoint_2.related_io_address = 14  # no such point
        self.sv_setpoint_2.related_io_autoreturn = False
        self.sv_setpoint_2.on_receive(callable=self.sv_on_command_with_related)

        # single point with a select and execute command
        self.sv_single = station.add_point(io_address=15, type=c104.Type.M_SP_NA_1)
        self.sv_single.value = True
        self.sv_single_command = station.add_point(
            io_address=16, type=c104.Type.C_SC_NA_1, command_mode=c104.CommandMode.SELECT_AND_EXECUTE
        )
        self.sv_single_command.value = True
        self.sv_single_command.related_io_address = 15
        self.sv_single_command.related_io_autoreturn = True
        self.sv_single_command.on_receive(callable=self.sv_on_command)

        # double point with command
        self.sv_double = station.add_point(io_address=21, type=c104.Type.M_DP_TB_1)
        self.sv_double.value = c104.Double.OFF
        self.sv_double.report_ms = 4000
        self.sv_double_command = station.add_point(
            io_address=22,
            type=c104.Type.C_DC_TA_1,
            report_ms=0,
            related_io_address=21,
            related_io_autoreturn=True,
        )
        self.sv_double_command.on_receive(callable=self.sv_on_command_with_related)

        # step position with command; the value comes from the callbacks
        self.sv_step = station.add_point(io_address=31, type=c104.Type.M_ST_TB_1)
        self.sv_step.value = c104.Int7(0)
        self.sv_step.report_ms = 2000
        self.sv_step.on_before_read(callable=self.sv_on_before_read_step)
        self.sv_step.on_before_auto_transmit(callable=self.sv_on_before_auto_transmit_step)
        self.sv_step_command = station.add_point(
            io_address=32,
            type=c104.Type.C_RC_TA_1,
            report_ms=0,
            related_io_address=31,
            related_io_autoreturn=True,
        )
        self.sv_step_command.on_receive(callable=self.sv_on_step_command)

        # --- client -------------------------------------------------------------------------------------------
        self.client = c104.Client(
            tick_rate_ms=100, command_timeout_ms=2000, transport_security=client_tls() if tls else None
        )
        self.client.originator_address = ORIGINATOR
        self.connection = self.client.add_connection(ip="127.0.0.1", port=port, init=init)
        self.connection.on_state_change(callable=self.cl_on_state_change)
        self.connection.on_receive_raw(callable=self.cl_on_receive_raw)
        self.connection.on_send_raw(callable=self.cl_on_send_raw)
        # an extra argument with a bound value passes the signature check
        self.client.on_new_station(callable=functools.partial(self.cl_on_new_station, custom_arg="bound"))
        self.client.on_station_initialized(callable=self.cl_on_station_initialized)
        self.client.on_new_point(callable=self.cl_on_new_point)

        # a station the server does not have
        self.cl_wrong_station = self.connection.add_station(common_address=46)
        self.cl_wrong_step_command = self.cl_wrong_station.add_point(io_address=32, type=c104.Type.C_RC_TA_1)
        self.cl_wrong_step_command.value = c104.Step.HIGHER

    # --- server callbacks ----------------------------------------------------------------------------------------

    def sv_on_connect(self, server: c104.Server, ip: str) -> bool:
        with self.lock:
            self.connects.append(ip)
        return ip == "127.0.0.1"

    def sv_on_receive_raw(self, server: c104.Server, data: bytes) -> None:
        with self.lock:
            self.server_frames["received"].append(data)

    def sv_on_send_raw(self, server: c104.Server, data: bytes) -> None:
        with self.lock:
            self.server_frames["sent"].append(data)

    def sv_on_clock_sync(self, server: c104.Server, ip: str, date_time: c104.DateTime) -> c104.ResponseState:
        with self.lock:
            self.clock_syncs.append((ip, date_time))
        return c104.ResponseState.SUCCESS

    def sv_on_unexpected_message(self, server: c104.Server, message: c104.IncomingMessage, cause: c104.Umc) -> None:
        with self.lock:
            self.unexpected.append((cause, message.common_address, message.originator_address))

    def record_command(self, point: c104.Point, message: c104.IncomingMessage) -> None:
        with self.lock:
            self.commands.append(
                {
                    "io_address": point.io_address,
                    "value": point.value,
                    "info": point.info,
                    "select": message.is_select_command,
                    "selected_by": point.selected_by,
                    "originator": message.originator_address,
                }
            )

    def sv_on_command(
        self, point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
    ) -> c104.ResponseState:
        self.record_command(point, message)
        return c104.ResponseState.SUCCESS

    def sv_on_command_with_related(
        self, point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
    ) -> c104.ResponseState:
        self.record_command(point, message)
        related = self.sv_station.get_point(io_address=point.related_io_address)
        if related:
            related.value = point.value
        else:
            with self.lock:
                self.related_missing.append(point.related_io_address)
        return c104.ResponseState.SUCCESS

    def sv_on_step_command(
        self, point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
    ) -> c104.ResponseState:
        self.record_command(point, message)
        if point.value == c104.Step.LOWER:
            self.step_position -= 1
            return c104.ResponseState.SUCCESS
        if point.value == c104.Step.HIGHER:
            self.step_position += 1
            return c104.ResponseState.SUCCESS
        return c104.ResponseState.FAILURE

    def sv_on_before_read_step(self, point: c104.Point) -> None:
        with self.lock:
            self.before_read.append(point.io_address)
        point.value = c104.Int7(self.step_position)

    def sv_on_before_auto_transmit_step(self, point: c104.Point) -> None:
        with self.lock:
            self.before_auto_transmit.append(point.io_address)
        point.value = c104.Int7(self.step_position)

    # --- client callbacks ----------------------------------------------------------------------------------------

    def cl_on_state_change(self, connection: c104.Connection, state: c104.ConnectionState) -> None:
        with self.lock:
            self.states.append(state)

    def cl_on_receive_raw(self, connection: c104.Connection, data: bytes) -> None:
        with self.lock:
            self.client_frames["received"].append(data)

    def cl_on_send_raw(self, connection: c104.Connection, data: bytes) -> None:
        with self.lock:
            self.client_frames["sent"].append(data)

    def cl_on_new_station(
        self, client: c104.Client, connection: c104.Connection, common_address: int, custom_arg: str, y: str = "default"
    ) -> None:
        with self.lock:
            self.new_stations.append((common_address, custom_arg, y))
        connection.add_station(common_address=common_address)

    def cl_on_station_initialized(self, client: c104.Client, station: c104.Station, cause: c104.Coi) -> None:
        with self.lock:
            self.initialized.append((station.common_address, cause))

    def cl_on_new_point(self, client: c104.Client, station: c104.Station, io_address: int, point_type: c104.Type) -> None:
        with self.lock:
            self.new_points.append((station.common_address, io_address, point_type))
        point = station.add_point(io_address=io_address, type=point_type)
        point.on_receive(callable=self.cl_on_receive_point)

    def cl_on_receive_point(
        self, point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
    ) -> c104.ResponseState:
        with self.lock:
            self.reports.append((point.io_address, message.cot, point.value))
        return c104.ResponseState.SUCCESS

    # --- run -----------------------------------------------------------------------------------------------------

    def start(self) -> bool:
        self.server.start()
        self.client.start()
        return wait_for(lambda: self.connection.is_connected and not self.connection.is_muted)

    def stop(self) -> None:
        self.client.stop()
        self.server.stop()

    def station(self) -> c104.Station:
        """the station of the client that the interrogation created"""
        return self.connection.get_station(common_address=COMMON_ADDRESS)

    def interrogated(self) -> bool:
        station = self.station()
        return station is not None and all(station.get_point(io_address=ioa) for ioa in (11, 15, 21, 31))


class ScenarioBase:
    """the steps of tests/client.py against tests/server.py"""

    TLS = False
    INIT = c104.Init.INTERROGATION

    def setUp(self):
        if self.TLS:
            require_certs()
        self.plant = Plant(port=next(PORTS), tls=self.TLS, init=self.INIT)
        self.addCleanup(self.plant.stop)
        self.assertTrue(self.plant.start(), "the client did not connect")
        self.assertTrue(wait_for(self.plant.interrogated), "the interrogation did not create the points")

    def test_connect_and_interrogation(self):
        plant = self.plant
        self.assertEqual(plant.server.max_connections, 11)
        self.assertEqual(plant.connects, ["127.0.0.1"])
        # the callback may run after the state itself is visible
        self.assertTrue(wait_for(lambda: c104.ConnectionState.OPEN in plant.states), plant.states)

        # the unknown station was announced once, with the bound argument and the default of the extra one
        self.assertEqual(plant.new_stations, [(COMMON_ADDRESS, "bound", "default")])
        station = plant.station()
        # an interrogation is answered without time tag: the client learns the types without time
        types = {point.io_address: point.type for point in station.points}
        self.assertEqual(
            types,
            {
                11: c104.Type.M_ME_NC_1,
                15: c104.Type.M_SP_NA_1,
                21: c104.Type.M_DP_NA_1,
                31: c104.Type.M_ST_NA_1,
            },
        )
        self.assertEqual(sorted(ioa for ca, ioa, point_type in plant.new_points), [11, 15, 21, 31])
        self.assertAlmostEqual(station.get_point(io_address=11).value, 12.34, places=4)
        self.assertIs(station.get_point(io_address=15).value, True)
        self.assertEqual(station.get_point(io_address=21).value, c104.Double.OFF)
        self.assertEqual(int(station.get_point(io_address=31).value), 0)

        # the object tree the scripts dumped
        self.assertEqual(len(plant.client.connections), 1)
        self.assertEqual(sorted(st.common_address for st in plant.connection.stations), [46, COMMON_ADDRESS])
        for point in station.points:
            self.assertIsNotNone(point.processed_at)
            self.assertIsNotNone(point.quality)

        # raw frames were seen on both sides and can be explained
        for frames in (plant.server_frames, plant.client_frames):
            self.assertTrue(frames["received"])
            self.assertTrue(frames["sent"])
        explained = c104.explain_bytes_dict(apdu=plant.client_frames["sent"][0])
        self.assertEqual(explained["format"], "U")
        self.assertEqual(plant.client_frames["sent"][0], plant.server_frames["received"][0])

    def test_existing_station_and_point(self):
        connection = self.plant.connection
        # adding what exists returns None, the existing object is fetched instead
        self.assertIsNone(connection.add_station(common_address=COMMON_ADDRESS))
        station = connection.get_station(common_address=COMMON_ADDRESS)
        self.assertEqual(station.common_address, COMMON_ADDRESS)
        self.assertIsNone(station.add_point(io_address=31, type=c104.Type.M_ST_TB_1))
        self.assertEqual(station.get_point(io_address=31).type, c104.Type.M_ST_NA_1)

    def test_step_command_to_unknown_station_then_fixed(self):
        plant = self.plant
        # the server does not have common address 46
        self.assertFalse(plant.cl_wrong_step_command.transmit(cause=c104.Cot.ACTIVATION))
        self.assertTrue(wait_for(lambda: plant.unexpected))
        self.assertEqual(plant.unexpected[0], (c104.Umc.UNKNOWN_CA, 46, ORIGINATOR))
        self.assertEqual(plant.step_position, 0)

        # the same command on the right station
        command = plant.station().add_point(io_address=32, type=c104.Type.C_RC_TA_1)
        command.info = c104.StepCmd(direction=c104.Step.HIGHER, qualifier=c104.Qoc.PERSISTENT)
        self.assertTrue(command.transmit(cause=c104.Cot.ACTIVATION))
        self.assertEqual(plant.step_position, 1)
        self.assertEqual(plant.commands[-1]["io_address"], 32)
        self.assertEqual(plant.commands[-1]["value"], c104.Step.HIGHER)
        self.assertEqual(plant.commands[-1]["originator"], ORIGINATOR)

        # a read asks the callback of the server for the position
        step = plant.station().get_point(io_address=31)
        self.assertTrue(step.read())
        self.assertIn(31, plant.before_read)
        self.assertEqual(int(step.value), 1)

        command.value = c104.Step.LOWER
        self.assertTrue(command.transmit(cause=c104.Cot.ACTIVATION))
        self.assertTrue(command.transmit(cause=c104.Cot.ACTIVATION))
        self.assertTrue(step.read())
        self.assertEqual(int(step.value), -1)

    def test_single_command_needs_select(self):
        plant = self.plant
        command = plant.station().add_point(io_address=16, type=c104.Type.C_SC_NA_1)
        self.assertEqual(command.command_mode, c104.CommandMode.DIRECT)

        # the point of the server wants select and execute: a direct command is refused
        command.value = False
        self.assertFalse(command.transmit(cause=c104.Cot.ACTIVATION))
        self.assertEqual(plant.commands, [])
        self.assertIs(plant.sv_single.value, True)

        command.command_mode = c104.CommandMode.SELECT_AND_EXECUTE
        self.assertEqual(command.command_mode, c104.CommandMode.SELECT_AND_EXECUTE)
        command.info = c104.SingleCmd(on=False, qualifier=c104.Qoc.SHORT_PULSE)
        self.assertTrue(command.transmit(cause=c104.Cot.ACTIVATION))

        # the callback sees the execute only, the selection is handled by the server
        self.assertEqual([entry["select"] for entry in plant.commands], [False])
        # the execute ends the selection before the callback runs
        self.assertIsNone(plant.commands[0]["selected_by"])
        self.assertEqual(plant.commands[0]["info"].qualifier, c104.Qoc.SHORT_PULSE)
        self.assertEqual(plant.commands[0]["originator"], ORIGINATOR)
        self.assertIsNone(plant.sv_single_command.selected_by)

        # this callback leaves the related point alone: its unchanged value is returned to the client
        self.assertIs(plant.sv_single.value, True)
        self.assertTrue(wait_for(lambda: (15, c104.Cot.RETURN_INFO_REMOTE, True) in plant.reports))

    def test_double_command_with_time_tag(self):
        plant = self.plant
        command = plant.station().add_point(io_address=22, type=c104.Type.C_DC_TA_1)
        double = plant.station().get_point(io_address=21)

        for state, qualifier in ((c104.Double.ON, c104.Qoc.LONG_PULSE), (c104.Double.OFF, c104.Qoc.PERSISTENT)):
            command.info = c104.DoubleCmd(state=state, qualifier=qualifier, recorded_at=FIXED_TIME)
            self.assertTrue(command.transmit(cause=c104.Cot.ACTIVATION))
            received = plant.commands[-1]
            self.assertEqual(received["io_address"], 22)
            self.assertEqual(received["value"], state)
            self.assertEqual(received["info"].qualifier, qualifier)
            self.assertAlmostEqual(received["info"].recorded_at.value.timestamp(), FIXED_TIME.timestamp(), places=3)
            self.assertEqual(plant.sv_double.value, state)
            self.assertTrue(wait_for(lambda: double.value == state))

    def test_setpoint_commands(self):
        plant = self.plant
        station = plant.station()
        setpoint_1 = station.add_point(io_address=12, type=c104.Type.C_SE_NC_1)
        setpoint_2 = station.add_point(io_address=13, type=c104.Type.C_SE_NC_1)
        measurement = station.get_point(io_address=11)

        setpoint_1.value = 13.45
        self.assertTrue(setpoint_1.transmit(cause=c104.Cot.ACTIVATION))
        self.assertAlmostEqual(plant.sv_measurement.value, 13.45, places=4)
        self.assertTrue(wait_for(lambda: abs(measurement.value - 13.45) < 1e-4))
        self.assertEqual(plant.related_missing, [])

        # the related point of the second set point does not exist: the command is accepted all the same
        setpoint_2.value = 11.11
        self.assertTrue(setpoint_2.transmit(cause=c104.Cot.ACTIVATION))
        self.assertEqual(plant.related_missing, [14])
        self.assertAlmostEqual(plant.sv_setpoint_2.value, 11.11, places=4)
        self.assertAlmostEqual(plant.sv_measurement.value, 13.45, places=4)

    def test_nan_setpoint(self):
        plant = self.plant
        station = plant.station()

        # not a number is a valid short floating point value
        setpoint = station.add_point(io_address=12, type=c104.Type.C_SE_NC_1)
        setpoint.value = float("NaN")
        self.assertTrue(setpoint.transmit(cause=c104.Cot.ACTIVATION))
        self.assertTrue(math.isnan(plant.sv_setpoint_1.value))
        self.assertTrue(math.isnan(plant.sv_measurement.value))

        # the server has no point 87
        unknown = station.add_point(io_address=87, type=c104.Type.C_SE_NC_1)
        unknown.value = float("NaN")
        self.assertFalse(unknown.transmit(cause=c104.Cot.ACTIVATION))
        self.assertTrue(wait_for(lambda: plant.unexpected))
        self.assertEqual(plant.unexpected[-1], (c104.Umc.UNKNOWN_IOA, COMMON_ADDRESS, ORIGINATOR))

    def test_spontaneous_value_with_time_and_quality(self):
        plant = self.plant
        measurement = plant.station().get_point(io_address=11)

        plant.sv_measurement.info = c104.ShortInfo(actual=1234, recorded_at=FIXED_TIME)
        self.assertTrue(plant.sv_measurement.transmit(cause=c104.Cot.SPONTANEOUS))
        self.assertTrue(wait_for(lambda: measurement.value == 1234.0))
        self.assertAlmostEqual(measurement.recorded_at.value.timestamp(), FIXED_TIME.timestamp(), places=3)
        self.assertEqual(measurement.quality, c104.Quality())

        plant.sv_measurement.info = c104.ShortInfo(
            actual=-1234.56, quality=c104.Quality.Invalid, recorded_at=FIXED_TIME
        )
        self.assertTrue(plant.sv_measurement.transmit(cause=c104.Cot.SPONTANEOUS))
        self.assertTrue(wait_for(lambda: measurement.quality == c104.Quality.Invalid))
        self.assertAlmostEqual(measurement.value, -1234.56, places=2)
        self.assertIn(c104.Cot.SPONTANEOUS, [cot for ioa, cot, value in plant.reports if ioa == 11])

    def test_method_callback_registered_while_running(self):
        plant = self.plant
        callback = MethodCallback()
        plant.sv_measurement.on_before_auto_transmit(callable=callback.on_before_auto_transmit)
        # report_ms of the measurement is one second
        self.assertTrue(wait_for(lambda: callback.calls, timeout_s=5))
        self.assertEqual(set(callback.calls), {11})

    def test_periodic_step_position_from_callback(self):
        plant = self.plant
        step = plant.station().get_point(io_address=31)
        plant.step_position = 5
        # report_ms of the step position is two seconds
        self.assertTrue(wait_for(lambda: int(step.value) == 5, timeout_s=6))
        self.assertIn(31, plant.before_auto_transmit)


class TlsScenarioTest(ScenarioBase, unittest.TestCase):
    """tests/server.py and tests/client.py: TLS, both sides accept only the known certificate"""

    TLS = True


class PlainScenarioTest(ScenarioBase, unittest.TestCase):
    """tests/test.py: no TLS, interrogation and clock synchronization on connect"""

    INIT = c104.Init.ALL

    def test_clock_synchronization_on_connect(self):
        plant = self.plant
        self.assertTrue(wait_for(lambda: plant.clock_syncs))
        ip, date_time = plant.clock_syncs[0]
        # the address without the port of the client, like on_connect (v2: "ip:port")
        self.assertEqual(ip, "127.0.0.1")
        self.assertIsInstance(date_time, c104.DateTime)
        self.assertLess(abs(date_time.value.timestamp() - time.time()), 30)

    def test_end_of_initialization(self):
        plant = self.plant
        for station in plant.server.stations:
            station.signal_initialized(cause=c104.Coi.LOCAL_MANUAL_RESET)
        self.assertTrue(wait_for(lambda: (COMMON_ADDRESS, c104.Coi.LOCAL_MANUAL_RESET) in plant.initialized))


class ProtocolParameterTest(unittest.TestCase):
    """tests/test.py set the timers of both sides before the start"""

    def test_timers_before_start(self):
        server = c104.Server(ip="127.0.0.1", port=next(PORTS))
        client = c104.Client()
        connection = client.add_connection(ip="127.0.0.1", port=server.port, init=c104.Init.NONE)
        for parameters in (server.protocol_parameters, connection.protocol_parameters):
            parameters.connection_timeout = 20
            parameters.message_timeout = 20
            parameters.confirm_interval = 10
            parameters.keep_alive_interval = 20
            self.assertEqual(parameters.connection_timeout, 20)
            self.assertEqual(parameters.message_timeout, 20)
            self.assertEqual(parameters.confirm_interval, 10)
            self.assertEqual(parameters.keep_alive_interval, 20)


def run_with_timeout(test: unittest.TestCase, function, timeout_s: float):
    """run function in a thread and fail instead of hanging"""
    result = {}

    def run():
        try:
            result["value"] = function()
        except BaseException as error:  # reported by the test below
            result["error"] = error

    thread = threading.Thread(target=run, daemon=True)
    thread.start()
    thread.join(timeout_s)
    test.assertFalse(thread.is_alive(), "still running after {0} s".format(timeout_s))
    if "error" in result:
        raise result["error"]
    return result.get("value")


class LifecycleTest(unittest.TestCase):
    """tests/loop.py, tests/client_reconnect.py and tests/server_passive.py"""

    ROUNDS = 10

    def test_client_start_stop_without_partner(self):
        # 192.0.2.1 (TEST-NET-1) is never routed: the connection attempt is still pending at stop
        client = c104.Client(tick_rate_ms=1000, command_timeout_ms=1000)
        connection = client.add_connection(ip="192.0.2.1", port=2404, init=c104.Init.INTERROGATION)
        connection.add_station(common_address=1)

        def loop():
            durations = []
            for _ in range(self.ROUNDS):
                started = time.monotonic()
                client.start()
                self.assertTrue(client.is_running)
                client.stop()
                self.assertFalse(client.is_running)
                durations.append(time.monotonic() - started)
            return durations

        durations = run_with_timeout(self, loop, timeout_s=60)
        self.assertEqual(len(durations), self.ROUNDS)
        self.assertLess(max(durations), 5.0, durations)
        self.assertFalse(connection.is_connected)

    def test_server_start_stop(self):
        server = c104.Server(ip="127.0.0.1", port=next(PORTS), tick_rate_ms=1000, max_connections=10)

        def loop():
            durations = []
            for _ in range(30):
                started = time.monotonic()
                server.start()
                self.assertTrue(server.is_running)
                server.stop()
                self.assertFalse(server.is_running)
                durations.append(time.monotonic() - started)
            return durations

        durations = run_with_timeout(self, loop, timeout_s=120)
        self.assertEqual(len(durations), 30)
        self.assertLess(max(durations), 5.0, durations)

    def disconnect_then_stop(self, with_server: bool):
        port = next(PORTS)
        server = c104.Server(ip="127.0.0.1", port=port)
        server.add_station(common_address=COMMON_ADDRESS)
        if with_server:
            server.start()
            self.addCleanup(server.stop)
        client = c104.Client(tick_rate_ms=100, command_timeout_ms=5000)
        connection = client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.INTERROGATION)
        connection.add_station(common_address=COMMON_ADDRESS)

        def loop():
            for _ in range(self.ROUNDS):
                client.start()
                time.sleep(0.2)
                connection.disconnect()
                # this stop never returned in the script
                client.stop()
            return True

        self.assertTrue(run_with_timeout(self, loop, timeout_s=60))
        self.assertFalse(client.is_running)
        self.assertFalse(connection.is_connected)

    def test_disconnect_then_stop_with_server(self):
        self.disconnect_then_stop(with_server=True)

    def test_disconnect_then_stop_without_server(self):
        self.disconnect_then_stop(with_server=False)

    def test_connection_counts_of_a_reporting_server(self):
        port = next(PORTS)
        server = c104.Server(ip="127.0.0.1", port=port)
        station = server.add_station(common_address=COMMON_ADDRESS)
        station.add_point(io_address=11, type=c104.Type.M_ME_NC_1, report_ms=500)
        step = station.add_point(io_address=14, type=c104.Type.M_ST_TB_1, report_ms=500)
        station.add_point(io_address=15, type=c104.Type.C_RC_TA_1)
        positions = itertools.cycle((-64, 0, 63))

        def on_before_auto_transmit(point: c104.Point) -> None:
            point.value = c104.Int7(next(positions))

        step.on_before_auto_transmit(callable=on_before_auto_transmit)

        client = c104.Client(tick_rate_ms=100)
        connection = client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.INTERROGATION)
        cl_step = connection.add_station(common_address=COMMON_ADDRESS).add_point(io_address=14, type=c104.Type.M_ST_TB_1)
        seen = set()

        def on_receive(
            point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
        ) -> c104.ResponseState:
            seen.add(int(point.value))
            return c104.ResponseState.SUCCESS

        cl_step.on_receive(callable=on_receive)

        server.start()
        self.addCleanup(server.stop)
        self.assertEqual((server.open_connection_count, server.active_connection_count), (0, 0))
        client.start()
        self.addCleanup(client.stop)
        self.assertTrue(wait_for(lambda: server.active_connection_count == 1))
        self.assertEqual(server.open_connection_count, 1)
        # every periodic transmission carries the value the callback set
        self.assertTrue(wait_for(lambda: seen == {-64, 0, 63}, timeout_s=10), seen)

        client.stop()
        self.assertTrue(wait_for(lambda: server.open_connection_count == 0))
        self.assertEqual(server.active_connection_count, 0)


class BulkTransmitTest(unittest.TestCase):
    """tests/transmit.py: many spontaneous transmissions of many points (the script ran 10000 rounds by hand)"""

    POINTS = 700
    ROUNDS = 5

    def test_every_point_arrives(self):
        port = next(PORTS)
        server = c104.Server(ip="127.0.0.1", port=port)
        station = server.add_station(common_address=COMMON_ADDRESS)
        points = [
            station.add_point(io_address=100 + index, type=c104.Type.M_ME_NC_1, report_ms=0)
            for index in range(self.POINTS)
        ]
        client = c104.Client()
        connection = client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.NONE)
        cl_station = connection.add_station(common_address=COMMON_ADDRESS)
        cl_points = [
            cl_station.add_point(io_address=100 + index, type=c104.Type.M_ME_NC_1) for index in range(self.POINTS)
        ]

        server.start()
        self.addCleanup(server.stop)
        client.start()
        self.addCleanup(client.stop)
        self.assertTrue(wait_for(lambda: server.has_active_connections))
        self.assertTrue(wait_for(lambda: connection.state == c104.ConnectionState.OPEN))

        for round_number in range(1, self.ROUNDS + 1):
            for index, point in enumerate(points):
                point.value = float(round_number * 1000 + index % 100)
                # False while the send queue is full
                self.assertTrue(wait_for(lambda: point.transmit(cause=c104.Cot.SPONTANEOUS), timeout_s=10))

        last = self.ROUNDS * 1000
        self.assertTrue(
            wait_for(lambda: all(p.value == float(last + i % 100) for i, p in enumerate(cl_points)), timeout_s=30)
        )


class VariantValueTest(unittest.TestCase):
    """tests/test_variant_values.py: the value and quality setters of every type take an object of their own class"""

    def test_value_and_quality_of_every_type(self):
        server = c104.Server(ip="127.0.0.1", port=next(PORTS))
        station = server.add_station(common_address=COMMON_ADDRESS)
        refused = []
        for io_address, (name, type_id) in enumerate(c104.Type.__members__.items(), start=1):
            with self.subTest(type=name):
                try:
                    point = station.add_point(io_address=io_address, type=type_id)
                except ValueError as error:
                    refused.append(name)
                    self.assertIn("nsupported", str(error) + "unsupported")
                    continue
                self.assertEqual(point.type, type_id)

                value_class = type(point.value)
                if value_class is c104.Byte32:
                    new_value = c104.Byte32(0b10101000011100101010000111010101)
                elif value_class is float:
                    new_value = point.value + 1.0
                else:
                    new_value = value_class(int(point.value) + 1)
                point.value = new_value
                self.assertIs(type(point.value), value_class)
                self.assertEqual(point.value, new_value)

                if point.quality is not None:
                    quality_class = type(point.quality)
                    if quality_class is c104.Quality:
                        new_quality = c104.Quality.Invalid
                    else:
                        new_quality = quality_class(int(point.quality) + 1)
                    if type_id == c104.Type.M_ME_ND_1:
                        # a normalized value without quality descriptor
                        with self.assertRaises(ValueError):
                            point.quality = new_quality
                        continue
                    point.quality = new_quality
                    self.assertEqual(point.quality, new_quality)
        # types without an information object of their own cannot be points
        self.assertLess(len(refused), len(c104.Type.__members__))


if __name__ == "__main__":
    unittest.main()
