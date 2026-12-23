"""The tutorial scripts of examples/tutorials run and print what the documentation shows."""

import _thread
import contextlib
import importlib.util
import io
import socket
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


def loopback_addresses_missing(*addresses):
    """the addresses of 127.0.0.0/8 this computer does not answer on: macOS knows 127.0.0.1 only, unless the others
    were added (sudo ifconfig lo0 alias 127.0.0.2 up)"""
    missing = []
    for address in addresses:
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as probe:
            try:
                probe.bind((address, 0))
            except OSError:
                missing.append(address)
    return missing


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
        # once per connect, and once more if the announced start of the server arrives after the initialization
        self.assertIn(output.count("SV  clock synchronization received"), (2, 3, 4))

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

    def test_timestamps(self):
        output = run_main(load("timestamps", PORT=25419))
        self.assertLines(
            output,
            # step 1
            "UTC+1      2026-07-01T13:00:00.250+01:00, offset 1:00:00, equal: True",
            "naive      same moment as naive.astimezone(): True",
            "flags      2026-07-01T12:00:00.250+00:00 IV SB, equal: False",
            "flags off  2026-07-01T12:00:00.250+00:00, equal: True",
            "1999       ValueError",
            # step 2
            "SV  IOA 10 is Type.M_ME_TF_1, IOA 11 is Type.M_ME_NC_1",
            "CL  <-- IOA 10 Type.M_ME_NC_1 Cot.SPONTANEOUS: no time tag",
            "CL  <-- IOA 10 Type.M_ME_NC_1 Cot.INTERROGATED_BY_STATION: no time tag",
            "SV  ValueError: Cause of transmission PERIODIC does not allow a time tag",
            # step 3
            "CL  <-- IOA 10 Type.M_ME_TF_1 Cot.SPONTANEOUS: 2026-07-01T12:00:00.250+00:00 (read-only)",
            "CL  <-- IOA 10 Type.M_ME_TF_1 Cot.SPONTANEOUS: 2026-07-01T12:00:00.250+00:00 IV (read-only)",
            "SV  IOA 10 recorded less than a second ago",
            "SV  IOA 11 recorded_at is None",
            "CL  IOA 11 recorded_at is read-only: True, arrived less than a second ago",
            "CL  ValueError: DateTime is read-only",
            # step 4: read as UTC first, then with the time zone of the station
            "CL  <-- IOA 10 Type.M_ME_TF_1 Cot.SPONTANEOUS: 2026-07-01T14:00:00.250+00:00 (read-only)",
            "CL  <-- IOA 10 Type.M_ME_TF_1 Cot.SPONTANEOUS: 2026-07-01T14:00:00.250+02:00 SU (read-only)",
            "CL  the same moment as measured: True, in UTC: 2026-07-01 12:00:00.250000+00:00",
            # step 5
            "SV  clock synchronized: False\nCL  <-- IOA 10 Type.M_ME_TF_1 Cot.SPONTANEOUS: "
            "2026-07-01T14:00:00.250+02:00 SU IV (read-only)",
            "UTC offset 2:00:00, my clock differs by less than a second",
            "CL  --> clock synchronization: confirmed\nSV  clock synchronized: True",
            # step 6
            "SV  <-- IOA 20 Type.C_SC_NA_1: True, no time tag\nCL  --> Type.C_SC_NA_1: confirmed",
            "SV  <-- IOA 20 Type.C_SC_TA_1: False, with time tag\nCL  --> Type.C_SC_TA_1: confirmed",
            "SV  dropped Type.C_SC_TA_1, its time tag is 30 s old",
            "CL  --> Type.C_SC_TA_1, 30 s old: NO ANSWER",
            "CL  --> Type.C_SC_NA_1: REFUSED",
            "CL  --> test command with time tag: mirrored",
        )
        # step 3: only the second time tag taken from processed_at is flagged as substituted
        tagged = [line for line in output.splitlines() if line.startswith("CL  <-- IOA 11 Type.M_ME_TF_1")]
        self.assertEqual([" SB " in line for line in tagged], [False, False, True])
        # step 6: the late and the refused command did not reach the application
        self.assertEqual(output.count("SV  <-- IOA 20 "), 2)

    def test_counters(self):
        output = run_main(load("counters", PORT=25420 + 5))
        self.assertLines(
            output,
            # step 1: a group, and a point that is left out of every interrogation
            "CL  <-- IOA 200 Cot.INTERROGATED_BY_GROUP_1: Double.ON",
            "CL  <-- IOA 101 Cot.INTERROGATED_BY_GROUP_3: 232.0",
            "CL  <-- IOA 101 Cot.INTERROGATED_BY_STATION: 232.0",
            # step 2 and 3: the running value, then the frozen reading
            "CL  <-- IOA 300 Cot.REQUESTED_BY_GENERAL_COUNTER: counter 1500, sequence 0",
            "SV  running value 1525, frozen value 1500",
            "CL  <-- IOA 300 Cot.REQUESTED_BY_GENERAL_COUNTER: counter 1500, sequence 1",
            "CL  <-- IOA 300 Cot.SPONTANEOUS: counter 1525, sequence 2",
            # step 4
            "CL  --> freeze: REFUSED",
            "CL  --> freeze with reset: confirmed\nSV  running value 0, frozen value 1525",
            "CL  <-- IOA 300 Cot.REQUESTED_BY_GENERAL_COUNTER: counter 1525, sequence 3",
            # step 5
            "CL  <-- IOA 301 Cot.REQUESTED_BY_GROUP_2_COUNTER: counter 0, sequence 1",
        )
        self.assertNotIn("IOA 201 Cot.INTERROGATED_BY_STATION", output)
        self.assertNotIn("IOA 300 Cot.INTERROGATED", output)
        self.assertEqual(output.count("Cot.REQUESTED_BY_GROUP_2_COUNTER"), 1)

    def test_files(self):
        output = run_main(load("files", PORT=25420 + 6))
        self.assertLines(
            output,
            "CL  directory: 1000/1 (24 octets), 1002/3 (40 octets)",
            "CL  2 sections: [b'relay=7SJ82\\n', b'ratio=400/1\\n']",
            "SV  upload of file 1001/1 with 35 octets announced: accepted\nSV  file 1001/1 stored, 3 section(s)",
            "CL  --> file 1001/1: stored",
            "SV  upload of file 1003/3 with 10 octets announced: refused",
            "CL  --> file 1003/3, 10 octets: REFUSED",
            "CL  --> file 1003/1, 2000 octets: REFUSED",
            "CL  --> delete 1002/3: confirmed",
            "CL  <-- the server reports: 1000/1 (24 octets), 1001/1 (35 octets)",
            "SV  download of file 1002/3: refused\nCL  FileTransferError: ",
        )
        # the file beyond max_file_size was refused without asking the application
        self.assertEqual(output.count("announced"), 2)
        self.assertTrue(output.rstrip().endswith("CL  directory: 1000/1 (24 octets), 1001/1 (35 octets)"))

    def test_redundancy(self):
        missing = loopback_addresses_missing("127.0.0.2", "127.0.0.3")
        if missing:
            self.skipTest("no loopback address {0}".format(", ".join(missing)))
        output = run_main(load("redundancy", PORT=25420 + 7, PORT_TWO_MASTERS=25420 + 8))
        steps = output.split("--- step ")
        self.assertEqual(len(steps), 6)
        # step 1: one of two open connections is started and carries the report
        self.assertLines(
            steps[1],
            "CL  127.0.0.1 ACTIVE, 127.0.0.2 standby",
            "SV  open connections: 2, active: 1",
            "CL  <-- via 127.0.0.1: Cot.SPONTANEOUS 231.0",
        )
        # step 2: after the switch the report takes the other way, and only that one
        self.assertLines(
            steps[2],
            "CL  --> activate 127.0.0.2: done",
            "CL  127.0.0.1 standby, 127.0.0.2 ACTIVE",
            "CL  <-- via 127.0.0.2: Cot.SPONTANEOUS 232.0",
            "CL  --> activate 127.0.0.1: done",
        )
        self.assertEqual(steps[2].count("Cot.SPONTANEOUS"), 1)
        # step 3: the standby takes over and runs its interrogation
        self.assertLines(
            steps[3],
            "CL  127.0.0.1 ACTIVE, 127.0.0.2 standby",
            "CL  <-- via 127.0.0.2: Cot.INTERROGATED_BY_STATION 232.0",
            "CL  127.0.0.1 closed, 127.0.0.2 ACTIVE",
            "CL  <-- via 127.0.0.2: Cot.SPONTANEOUS 233.0",
        )
        # step 4: both reports were kept and arrive in their order, on whichever way opened first
        self.assertLines(steps[4], "SV  report 234.0: taken", "SV  report 235.0: taken", "SV  waiting messages: 2")
        kept = [line.split(": ", 1)[1] for line in steps[4].splitlines() if "Cot.SPONTANEOUS" in line]
        self.assertEqual(kept, ["Cot.SPONTANEOUS 234.0", "Cot.SPONTANEOUS 235.0"])
        # step 5: each control station gets the report once
        self.assertLines(
            steps[5],
            "SV  groups ['control-centre', 'backup-centre'], active connections: 2",
            "CL  <-- via 127.0.0.1: Cot.SPONTANEOUS 240.0",
            "CL  <-- via 127.0.0.2: Cot.SPONTANEOUS 240.0",
        )
        self.assertEqual(steps[5].count("Cot.SPONTANEOUS 240.0"), 2)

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


    def test_asyncio(self):
        output = run_main(load("asyncio_steps", PORT=25416))
        self.assertLines(
            output,
            "CL  connected: ConnectionState.OPEN",
            "CL  voltage read: 230.0 V",
            "CL  fan on: confirmed after 1.",
            "CL  the event loop kept running meanwhile: True",
            "CL  <-- IOA 100 Cot.SPONTANEOUS: 229.0 V (handled in the event loop)",
            "SV  breaker 311: Double.ON",
            "CL  two breakers: confirmed [True, True] after 1.",
            "CL  states: Double.ON, Double.ON",
        )

    def test_tls(self):
        tls_steps = load("tls_steps", PORT=25417)
        if not (tls_steps.CERTS / "client2.key").exists():
            self.skipTest("TLS test certificates missing in {0}".format(tls_steps.CERTS))
        output = run_main(tls_steps)
        results = [line.split(": ", 1)[1] for line in output.splitlines() if ": connected" in line or ": NO " in line]
        connected, refused = "connected, voltage 230.5 V", "NO CONNECTION"
        self.assertEqual(results, [connected, refused, connected, refused, connected, refused, connected, refused])
        self.assertLines(
            output,
            "CL  TLS event 31: Alarm: Certificate validation: Certificate Common Name (CN) does not match",
            "SV  TLS event 13: Alarm: certificate validation: trusted individual certificate not available",
            "SV  TLS event 2: Alarm: Unsecure communication",
        )


class ProxyTutorialTest(unittest.TestCase):
    """every step runs as a user starts it, between two outstations and a 104 client, and is stopped like Ctrl+C"""

    def run_step(self, step, port, control_station, single=False):
        outstation = load("proxy_outstation")
        self.outstations = {47: outstation.build(port + 1, 47), 48: outstation.build(port + 2, 48)}
        for server in self.outstations.values():
            server.start()
        targets = {ca: ("127.0.0.1", port + ca - 46) for ca in self.outstations}
        if single:
            proxy = load("proxy_{0}".format(step), PORT=port, OUTSTATION=targets[47])
        else:
            proxy = load("proxy_{0}".format(step), PORT=port, OUTSTATIONS=targets)
        errors = []
        self.port = port

        def act():
            client = c104.Client(command_timeout_ms=5000)
            connection = client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.INTERROGATION)
            client.start()
            try:
                self.assertTrue(wait_for(lambda: connection.state == c104.ConnectionState.OPEN, 15))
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
                proxy.main()
        finally:
            try:
                helper.join(60)
            except KeyboardInterrupt:
                helper.join(60)
            for server in self.outstations.values():
                server.stop()
        if errors:
            raise errors[0]
        return output.getvalue()

    def value(self, connection, common_address, io_address):
        station = connection.get_station(common_address=common_address)
        point = station.get_point(io_address=io_address) if station else None
        return point.value if point is not None and not point.quality.is_any() else None

    def assertImage(self, connection, expected):
        for (common_address, io_address), value in expected.items():
            self.assertTrue(
                wait_for(lambda: self.value(connection, common_address, io_address) == value),
                "CA {0} IOA {1}: {2}".format(
                    common_address, io_address, self.value(connection, common_address, io_address)
                ),
            )

    def process(self, common_address, io_address):
        station = self.outstations[common_address].get_station(common_address=common_address)
        return station.get_point(io_address=io_address)

    def command(self, kind, io_address, value):
        control_station = load("control_station", SERVER=("127.0.0.1", self.port))
        return control_station.command(kind, io_address, value)

    def test_step_1_everything_passes(self):
        def control_station(connection):
            self.assertImage(connection, {(47, 100): 230.0, (47, 103): 100.0, (47, 200): False})
            self.process(47, 100).value = 233.5
            self.assertImage(connection, {(47, 100): 233.5})
            self.assertTrue(self.command("single", 300, "on"))
            self.assertImage(connection, {(47, 200): True})
            self.assertTrue(self.command("setpoint", 400, "60"))
            self.assertImage(connection, {(47, 103): 60.0})
            self.assertFalse(self.command("setpoint", 400, "150"))

        output = self.run_step(1, 25440, control_station, single=True)
        self.assertIn("--> Type.C_IC_NA_1 Cot.ACTIVATION, CA 65535", output)
        self.assertIn("<-- Type.C_SE_NC_1 Cot.ACTIVATION_CON, negative, CA 47", output)

    def test_step_2_routes_and_rule(self):
        def control_station(connection):
            self.assertImage(connection, {(47, 100): 230.0, (48, 100): 230.0, (48, 103): 100.0})
            self.process(48, 100).value = 228.5
            self.assertImage(connection, {(48, 100): 228.5, (47, 100): 230.0})
            self.assertTrue(self.command("single", 300, "on"))
            self.assertImage(connection, {(47, 200): True, (48, 200): False})
            self.assertFalse(self.command("setpoint", 400, "60"))
            self.assertEqual(self.process(47, 103).value, 100.0)

        output = self.run_step(2, 25443, control_station)
        self.assertIn("-X> Type.C_SE_NC_1 Cot.ACTIVATION, CA 47: refused by the proxy", output)

    def mirrored_image(self, connection):
        self.assertImage(
            connection,
            {(47, 100): 230.0, (47, 103): 100.0, (48, 100): 230.0, (48, 200): False, (1, 47): True, (1, 48): True},
        )
        # hidden by the proxy
        self.assertIsNone(connection.get_station(common_address=48).get_point(io_address=103))
        self.process(48, 100).value = 228.5
        self.assertImage(connection, {(48, 100): 228.5})

    def test_step_3_process_image(self):
        def control_station(connection):
            self.mirrored_image(connection)
            self.outstations[47].stop()
            voltage = connection.get_station(common_address=47).get_point(io_address=100)
            outdated = c104.Quality.Invalid | c104.Quality.NonTopical
            self.assertTrue(wait_for(lambda: voltage.quality == outdated, 15))
            self.assertImage(connection, {(1, 47): False, (1, 48): True, (48, 100): 228.5})
            self.outstations[47].start()
            self.assertTrue(wait_for(lambda: not voltage.quality.is_any(), 15))
            self.assertImage(connection, {(1, 47): True})

        output = self.run_step(3, 25446, control_station)
        self.assertIn("new: CA 47 IOA 103 Type.M_ME_NC_1", output)
        self.assertNotIn("new: CA 48 IOA 103", output)
        self.assertIn("outstation 47: LOST", output)

    def test_step_4_commands(self):
        def control_station(connection):
            self.mirrored_image(connection)
            self.assertTrue(self.command("single", 300, "on"))
            self.assertImage(connection, {(47, 200): True})
            self.assertTrue(self.command("setpoint", 400, "60"))
            self.assertImage(connection, {(47, 103): 60.0})
            # above the limit of the proxy: the outstation never sees it
            self.assertFalse(self.command("setpoint", 400, "90"))
            self.assertEqual(self.process(47, 103).value, 60.0)
            # within the limit of the proxy, refused by the outstation
            self.assertFalse(self.command("setpoint", 400, "-5"))

        output = self.run_step(4, 25449, control_station)
        self.assertIn("--> CA 47 IOA 300 = True: confirmed by the outstation", output)
        self.assertIn("-X> CA 47 IOA 400 = 90.0: refused by the proxy", output)
        self.assertIn("--> CA 47 IOA 400 = -5.0: REFUSED by the outstation", output)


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
