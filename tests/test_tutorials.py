"""The tutorial scripts of examples/tutorials run and print what the documentation shows."""

import _thread
import contextlib
import importlib.util
import io
import sys
import threading
import time
import unittest
from pathlib import Path

import c104

TUTORIALS = Path(__file__).resolve().parent.parent / "examples" / "tutorials"


def wait_for(predicate, timeout_s=10.0, interval_s=0.05):
    deadline = time.time() + timeout_s
    while time.time() < deadline:
        if predicate():
            return True
        time.sleep(interval_s)
    return False


def load(name, **constants):
    """import a tutorial script under its own name and replace its ports"""
    if str(TUTORIALS) not in sys.path:
        sys.path.insert(0, str(TUTORIALS))
    spec = importlib.util.spec_from_file_location("tutorial_" + name, TUTORIALS / (name + ".py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    for key, value in constants.items():
        setattr(module, key, value)
    return module


def run_main(module):
    output = io.StringIO()
    with contextlib.redirect_stdout(output):
        module.main()
    return output.getvalue()


class LoopbackTutorialTest(unittest.TestCase):
    def assertLines(self, output, *lines):
        for line in lines:
            self.assertIn(line, output)

    def test_first_steps_1(self):
        output = run_main(load("first_steps_1", PORT=25410))
        self.assertLines(output, "the voltage as 0.0 V", "knows it as 231.5 V")

    def test_first_steps_2(self):
        output = run_main(load("first_steps_2", PORT=25411))
        self.assertLines(
            output,
            "SV  connection request from 127.0.0.1: accepted",
            "ConnectionState.OPEN\n",
            "CL  voltage 231.5 V (before: 0.0 V), cause Cot.SPONTANEOUS",
            "CL  voltage 229.0 V (before: 231.5 V), cause Cot.SPONTANEOUS",
        )

    def test_first_steps_3(self):
        output = run_main(load("first_steps_3", PORT=25412))
        self.assertLines(
            output,
            "CL  IOA 100 = 230.0, cause Cot.INTERROGATED_BY_STATION",
            "--- after the first connect: 230.0 V, breaker Double.OFF",
            "ConnectionState.CLOSED_AWAIT_RECONNECT",
            "--- the server is down, the client still shows 230.0 V",
            "--- after the reconnect: 228.5 V, breaker Double.ON",
        )
        self.assertEqual(output.count("SV  clock synchronization received"), 2)

    def test_monitoring(self):
        output = run_main(load("monitoring", PORT=25413))
        self.assertLines(
            output,
            "IOA 101 Type.M_ME_NC_1 Cot.PERIODIC: 12.75",
            "IOA 200 Type.M_DP_NA_1 Cot.SPONTANEOUS: Double.ON",
            "IOA 102 Type.M_ME_TF_1 Cot.SPONTANEOUS: 41.5, recorded at",
            "NonTopical",
            "CL  --> threshold: confirmed",
            "IOA 122 Type.M_ME_NC_1 Cot.SPONTANEOUS: 10.75 (one of 3 objects in this message)",
        )
        # step 2: the same state is not sent twice; step 4: the threshold holds small changes back
        self.assertEqual(output.count("IOA 200 "), 2)
        self.assertEqual(
            [line.rsplit(" ", 1)[1] for line in output.splitlines() if "IOA 100 " in line],
            ["231.25", "232.25", "232.5", "232.75"],
        )

    def test_commands(self):
        output = run_main(load("commands", PORT=25414))
        self.assertLines(
            output,
            "SV  <-- fan on (before: off)",
            "CL  --> fan on: confirmed",
            "SV  <-- power limit 250.0 % refused",
            "CL  --> power limit 250 %: REFUSED",
            "CL  --> power limit 60 %: confirmed",
            "CL  <-- IOA 103 Cot.SPONTANEOUS: 60.0",
            "SV  <-- breaker Double.ON from originator 3",
            "CL  <-- IOA 200 Cot.RETURN_INFO_REMOTE: Double.ON",
            "CL  --> breaker on: confirmed",
        )

    def test_discovery(self):
        output = run_main(load("discovery", PORT=25415))
        self.assertLines(
            output,
            "CL  <-- CA 47 IOA 100 Cot.INTERROGATED_BY_STATION: 230.5",
            "CL  voltage read: 231.0 V",
            "CL  energy: 1234",
            "CL  <-- CA 47 IOA 200 Cot.INTERROGATED_BY_GROUP_2: Double.ON",
            "CL  CA 47 IOA 500 Type.M_IT_NA_1: 1234",
            "CL  CA 48 IOA 100 Type.M_ME_NC_1: 110.0",
            "CL  new station 48: ignored",
            "CL  new point 500 Type.M_IT_NA_1: ignored",
            "CL  stations: [47]",
            "CL  points: [200, 100, 101]",
        )
        self.assertEqual(output.count("INTERROGATED_BY_GROUP_2"), 1)


class ModbusGatewayTutorialTest(unittest.TestCase):
    """every step runs as a user starts it and is stopped like Ctrl+C; a 104 client plays the control station"""

    def run_step(self, step, port, plant_port, control_station, write_delay_s=0.0):
        modbus_tcp = load("modbus_tcp")
        plant = modbus_tcp.PlantSimulator("127.0.0.1", plant_port, write_delay_s=write_delay_s)
        threading.Thread(target=plant.serve_forever, daemon=True).start()
        gateway = load("modbus_gateway_{0}".format(step), PORT=port, PLANT=("127.0.0.1", plant_port))
        errors = []
        self.plant = plant
        self.port = port

        def act():
            client = c104.Client(command_timeout_ms=10000)
            connection = client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.INTERROGATION)
            client.start()
            try:
                control_station(connection)
            except BaseException as error:
                errors.append(error)
            finally:
                client.stop()
                _thread.interrupt_main()

        helper = threading.Thread(target=act)
        output = io.StringIO()
        try:
            helper.start()
            with contextlib.redirect_stdout(output):
                gateway.main()
        finally:
            try:
                helper.join(60)
            except KeyboardInterrupt:
                helper.join(60)
            try:
                plant.fail()
            except OSError:
                pass
        if errors:
            raise errors[0]
        return output.getvalue()

    def point(self, connection, io_address):
        station = connection.get_station(common_address=47)
        return station.get_point(io_address=io_address) if station else None

    def value(self, connection, io_address):
        point = self.point(connection, io_address)
        return point.value if point is not None and not point.quality.is_any() else None

    def assertImage(self, connection, expected):
        for io_address, value in expected.items():
            self.assertTrue(
                wait_for(
                    lambda: self.value(connection, io_address) is not None
                    and abs(self.value(connection, io_address) - value) < 0.01
                ),
                "IOA {0}: {1}".format(io_address, self.value(connection, io_address)),
            )

    def command(self, kind, io_address, value):
        control_station = load("control_station", SERVER=("127.0.0.1", self.port))
        return control_station.command(kind, io_address, value)

    def test_step_1_one_register(self):
        output = self.run_step(1, 25420, 25430, lambda connection: self.assertImage(connection, {100: 230.1}))
        self.assertIn("register 2301 -> 230.1 V", output)

    def test_step_2_table(self):
        self.run_step(
            2,
            25421,
            25431,
            lambda connection: self.assertImage(connection, {100: 230.1, 101: 5.0, 102: 40.0, 103: 100.0, 200: True}),
        )

    def test_step_3_failing_plant(self):
        def control_station(connection):
            self.assertImage(connection, {100: 230.1, 101: 5.0, 102: 40.0, 103: 100.0, 200: True})
            voltage = self.point(connection, 100)
            # a changed reading arrives with the time of the poll
            self.plant.registers[0] = 2310
            self.assertImage(connection, {100: 231.0})
            self.assertIsNotNone(voltage.recorded_at)
            self.plant.fail()
            self.assertTrue(wait_for(lambda: voltage.quality == c104.Quality.Invalid | c104.Quality.NonTopical))
            self.assertAlmostEqual(voltage.value, 231.0, places=2)

        output = self.run_step(3, 25422, 25432, control_station)
        self.assertIn("plant does not answer", output)

    def commands(self, connection):
        self.assertImage(connection, {103: 100.0, 200: True})
        self.assertTrue(self.command("single", 300, "off"))
        self.assertFalse(self.plant.coils[0])
        self.assertImage(connection, {200: False})
        self.assertTrue(self.command("setpoint", 400, "60"))
        self.assertEqual(self.plant.registers[10], 600)
        self.assertImage(connection, {103: 60.0})
        self.assertFalse(self.command("setpoint", 400, "150"))
        self.assertEqual(self.plant.registers[10], 600)

    def test_step_4_commands(self):
        output = self.run_step(4, 25423, 25433, self.commands)
        self.assertIn("command IOA 300 = False: done", output)
        self.assertIn("command IOA 400 = 150.0: REFUSED", output)

    def test_step_5_slow_plant(self):
        started = time.monotonic()
        output = self.run_step(5, 25424, 25434, self.commands, write_delay_s=1.0)
        self.assertGreater(time.monotonic() - started, 2.0)
        self.assertIn("command IOA 300 = False: done", output)
        self.assertIn("command IOA 400 = 150.0: REFUSED", output)


if __name__ == "__main__":
    unittest.main()
