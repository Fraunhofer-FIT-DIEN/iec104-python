"""Counter interrogation with groups, freeze and reset (tickets D3 and D4 of the v3 plan)."""

import datetime
import threading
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


class CounterPropertiesTest(unittest.TestCase):
    def test_option_default_off(self):
        server = c104.Server(ip="127.0.0.1", port=25200)
        self.assertFalse(server.counter_freeze_enabled)
        server.counter_freeze_enabled = True
        self.assertTrue(server.counter_freeze_enabled)

    def test_frozen_value_none_until_frozen(self):
        self.assertIsNone(c104.BinaryCounterInfo(5).frozen_value)

    def test_local_freeze_and_option_validation(self):
        server = c104.Server(ip="127.0.0.1", port=25209)
        station = server.add_station(common_address=1)
        counter = station.add_point(io_address=1, info=c104.BinaryCounterInfo(7))
        self.assertFalse(counter.transmit_on_freeze)
        counter.transmit_on_freeze = True
        self.assertTrue(counter.transmit_on_freeze)
        counter.freeze()  # no connection: nothing to send, no error
        self.assertEqual(counter.info.frozen_value, 7)
        counter.freeze(reset=True)
        self.assertEqual(counter.value, 0)
        single = station.add_point(io_address=2, info=c104.SingleInfo(True))
        with self.assertRaises(ValueError):
            single.freeze()
        with self.assertRaises(ValueError):
            single.transmit_on_freeze = True

        client = c104.Client()
        connection = client.add_connection(ip="127.0.0.1", port=25209, init=c104.Init.NONE)
        cl_counter = connection.add_station(common_address=1).add_point(io_address=1, info=c104.BinaryCounterInfo(0))
        with self.assertRaises(ValueError):
            cl_counter.freeze()
        with self.assertRaises(ValueError):
            cl_counter.transmit_on_freeze = True


class CounterLoopbackTest(unittest.TestCase):
    def setUp(self):
        self.received = []
        self.recorded = {}
        self.lock = threading.Lock()
        for port in range(25201, 25209):
            self.server = c104.Server(ip="127.0.0.1", port=port, tick_rate_ms=100)
            self.clients = []
            self.connections = []
            for _ in range(2):
                client = c104.Client(tick_rate_ms=100, command_timeout_ms=3000)
                connection = client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.NONE)
                self.clients.append(client)
                self.connections.append(connection)
            self.sv_points = {}
            for ca in (5, 6):
                sv_station = self.server.add_station(common_address=ca)
                for ioa, groups in ((1, [1]), (2, [])):
                    point = sv_station.add_point(io_address=ioa, info=c104.BinaryCounterInfo(100 * ca + ioa))
                    point.groups = groups
                    self.sv_points[(ca, ioa)] = point
                for index, connection in enumerate(self.connections):
                    cl_station = connection.add_station(common_address=ca)
                    for ioa in (1, 2):
                        cl_station.add_point(io_address=ioa, info=c104.BinaryCounterInfo(0)).on_receive(
                            callable=self.recorder(index)
                        )
            self.server.start()
            for client in self.clients:
                client.start()
            if all(wait_for(lambda c=c: c.is_connected, 3.0) for c in self.connections):
                return
            self.stop()
        self.fail("no loopback connection")

    def recorder(self, index):
        def record(point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage) -> c104.ResponseState:
            with self.lock:
                self.received.append((index, point.station.common_address, point.io_address, message.cot, point.value))
                self.recorded[(index, point.station.common_address, point.io_address)] = point.info.recorded_at
            return c104.ResponseState.SUCCESS

        return record

    def stop(self):
        for client in self.clients:
            client.stop()
        self.server.stop()

    def tearDown(self):
        self.stop()

    def take(self):
        time.sleep(0.2)
        with self.lock:
            out = sorted(self.received)
            self.received.clear()
        return out

    def test_freeze_refused_while_option_off(self):
        self.assertFalse(
            self.connections[0].counter_interrogation(common_address=5, freeze=c104.Frz.FREEZE_WITHOUT_RESET)
        )
        self.assertIsNone(self.sv_points[(5, 1)].info.frozen_value)

    def test_freeze_persists_across_reads_and_masters(self):
        self.server.counter_freeze_enabled = True
        # completes on ACT_CON, no ACT_TERM follows
        self.assertTrue(
            self.connections[0].counter_interrogation(common_address=5, freeze=c104.Frz.FREEZE_WITH_RESET)
        )
        self.assertEqual(self.take(), [])
        self.assertEqual(self.sv_points[(5, 1)].info.frozen_value, 501)
        self.assertEqual(self.sv_points[(5, 1)].value, 0)
        self.sv_points[(5, 1)].value = 42
        for index in (0, 1, 0):
            self.assertTrue(self.connections[index].counter_interrogation(common_address=5))
            got = self.take()
            self.assertEqual(
                got,
                [
                    (index, 5, 1, c104.Cot.REQUESTED_BY_GENERAL_COUNTER, 501),
                    (index, 5, 2, c104.Cot.REQUESTED_BY_GENERAL_COUNTER, 502),
                ],
            )

    def test_reset_only(self):
        self.server.counter_freeze_enabled = True
        self.assertTrue(
            self.connections[0].counter_interrogation(
                common_address=5, qualifier=c104.Rqt.GROUP_1, freeze=c104.Frz.COUNTER_RESET
            )
        )
        self.assertEqual(self.sv_points[(5, 1)].value, 0)
        self.assertEqual(self.sv_points[(5, 2)].value, 502)  # not in group 1

    def test_group_read(self):
        self.assertTrue(self.connections[0].counter_interrogation(common_address=5, qualifier=c104.Rqt.GROUP_1))
        self.assertEqual(self.take(), [(0, 5, 1, c104.Cot.REQUESTED_BY_GROUP_1_COUNTER, 501)])

    def test_global_read(self):
        self.assertTrue(self.connections[0].counter_interrogation(common_address=0xFFFF))
        self.assertEqual(len(self.take()), 4)

    # ---- D4: operating modes of IEC 60870-5-101 7.4.8

    def spontaneous(self, value):
        return [(index, 5, 1, c104.Cot.SPONTANEOUS, value) for index in (0, 1)]

    def test_mode_a_local_freeze_spontaneous(self):
        point = self.sv_points[(5, 1)]
        point.timestamped = True
        point.info = c104.BinaryCounterInfo(
            501, recorded_at=datetime.datetime(2020, 1, 1, tzinfo=datetime.timezone.utc)
        )
        point.transmit_on_freeze = True
        before = datetime.datetime.now(datetime.timezone.utc) - datetime.timedelta(seconds=1)
        point.freeze(reset=True)
        self.assertTrue(wait_for(lambda: len(self.received) >= 2, 3.0))
        self.assertEqual(self.take(), self.spontaneous(501))
        # the time tag is the time of the freeze, not the running value's recorded_at
        for index in (0, 1):
            self.assertGreaterEqual(self.recorded[(index, 5, 1)].value, before)
        self.assertEqual(point.value, 0)

    def test_mode_b_local_freeze_read(self):
        point = self.sv_points[(5, 1)]
        point.freeze()
        point.value = 600
        self.assertEqual(self.take(), [])
        self.assertTrue(self.connections[0].counter_interrogation(common_address=5, qualifier=c104.Rqt.GROUP_1))
        self.assertEqual(self.take(), [(0, 5, 1, c104.Cot.REQUESTED_BY_GROUP_1_COUNTER, 501)])

    def test_mode_c_command_freeze_read(self):
        self.server.counter_freeze_enabled = True
        self.assertTrue(
            self.connections[0].counter_interrogation(
                common_address=5, qualifier=c104.Rqt.GROUP_1, freeze=c104.Frz.FREEZE_WITHOUT_RESET
            )
        )
        self.sv_points[(5, 1)].value = 600
        self.assertEqual(self.take(), [])
        self.assertTrue(self.connections[1].counter_interrogation(common_address=5, qualifier=c104.Rqt.GROUP_1))
        self.assertEqual(self.take(), [(1, 5, 1, c104.Cot.REQUESTED_BY_GROUP_1_COUNTER, 501)])

    def test_mode_d_command_freeze_spontaneous(self):
        self.server.counter_freeze_enabled = True
        self.sv_points[(5, 1)].transmit_on_freeze = True
        self.assertTrue(
            self.connections[0].counter_interrogation(common_address=5, freeze=c104.Frz.FREEZE_WITH_RESET)
        )
        self.assertTrue(wait_for(lambda: len(self.received) >= 2, 3.0))
        # only the point with transmit_on_freeze, to every client
        self.assertEqual(self.take(), self.spontaneous(501))
        # a reset alone is no freeze and sends nothing
        self.assertTrue(self.connections[0].counter_interrogation(common_address=5, freeze=c104.Frz.COUNTER_RESET))
        self.assertEqual(self.take(), [])


if __name__ == "__main__":
    unittest.main()
