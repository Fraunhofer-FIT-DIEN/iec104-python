"""Interrogation and counter interrogation groups (tickets D1, D2 of the v3 plan)."""

import threading
import time
import unittest

import c104


class GroupTest(unittest.TestCase):
    def setUp(self):
        self.server = c104.Server(ip="127.0.0.1", port=25100)
        self.station = self.server.add_station(common_address=1)

    def test_round_trip(self):
        point = self.station.add_point(io_address=1, info=c104.SingleInfo(True))
        other = self.station.add_point(io_address=2, info=c104.ShortInfo(1.0))
        counter = self.station.add_point(io_address=3, info=c104.BinaryCounterInfo(1))
        self.assertEqual(point.groups, ())
        point.groups = [3, 1, 3]
        other.groups = (3,)
        counter.groups = [4]
        self.assertEqual(point.groups, (1, 3))
        self.assertEqual(counter.groups, (4,))
        self.assertEqual(self.station.get_group(3), (point, other))
        self.assertEqual(self.station.get_group(4, counter=True), (counter,))
        self.assertEqual(self.station.get_group(4), ())
        point.groups = []
        self.assertEqual(self.station.get_group(3), (other,))

    def test_validation(self):
        point = self.station.add_point(io_address=1, info=c104.SingleInfo(True))
        counter = self.station.add_point(io_address=2, info=c104.BinaryCounterInfo(1))
        command = self.station.add_point(io_address=3, info=c104.SingleCmd(True))
        with self.assertRaises(ValueError):
            point.groups = [17]
        with self.assertRaises(ValueError):
            counter.groups = [5]
        with self.assertRaises(ValueError):
            command.groups = [1]
        with self.assertRaises(TypeError):
            point.groups = ["1"]
        with self.assertRaises(ValueError):
            self.station.get_group(0)
        client = c104.Client()
        cl_station = client.add_connection(ip="127.0.0.1", port=25100, init=c104.Init.NONE).add_station(1)
        cl_point = cl_station.add_point(io_address=1, info=c104.SingleInfo(True))
        with self.assertRaises(ValueError):
            cl_point.groups = [1]

    def test_removal_and_interrogation_enabled(self):
        point = self.station.add_point(io_address=1, info=c104.SingleInfo(True))
        point.groups = [2]
        self.assertTrue(point.interrogation_enabled)
        point.interrogation_enabled = False
        self.assertFalse(point.interrogation_enabled)
        self.assertTrue(self.station.remove_point(io_address=1))
        self.assertEqual(self.station.get_group(2), ())


def wait_for(predicate, timeout_s=10.0, interval_s=0.05):
    deadline = time.time() + timeout_s
    while time.time() < deadline:
        if predicate():
            return True
        time.sleep(interval_s)
    return False


class GroupInterrogationLoopbackTest(unittest.TestCase):
    def setUp(self):
        self.received = []
        self.lock = threading.Lock()
        for port in range(25101, 25109):
            self.server = c104.Server(ip="127.0.0.1", port=port, tick_rate_ms=100)
            self.client = c104.Client(tick_rate_ms=100, command_timeout_ms=3000)
            self.connection = self.client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.NONE)
            for ca in (5, 6):
                sv_station = self.server.add_station(common_address=ca)
                cl_station = self.connection.add_station(common_address=ca)
                for ioa, groups in ((1, [2]), (2, [])):
                    sv_station.add_point(io_address=ioa, info=c104.SingleInfo(True)).groups = groups
                    cl_station.add_point(io_address=ioa, info=c104.SingleInfo(True)).on_receive(callable=self.record)
            self.server.start()
            self.client.start()
            if wait_for(lambda: self.connection.is_connected, 3.0) and wait_for(
                lambda: self.server.has_active_connections, 3.0
            ):
                return
            self.client.stop()
            self.server.stop()
        self.fail("no loopback connection")

    def record(self, point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage) -> c104.ResponseState:
        with self.lock:
            self.received.append((point.station.common_address, point.io_address, message.cot))
        return c104.ResponseState.SUCCESS

    def tearDown(self):
        self.client.stop()
        self.server.stop()

    def take(self):
        time.sleep(0.2)
        with self.lock:
            out = sorted(self.received)
            self.received.clear()
        return out

    def test_group_interrogation(self):
        self.assertTrue(self.connection.interrogation(common_address=5, qualifier=c104.Qoi.GROUP_2))
        self.assertEqual(self.take(), [(5, 1, c104.Cot.INTERROGATED_BY_GROUP_2)])

    def test_global_interrogation_waits_for_every_station(self):
        self.assertTrue(self.connection.interrogation(common_address=0xFFFF))
        # the command completes only after both stations terminated
        with self.lock:
            stations = {ca for ca, _, _ in self.received}
        self.assertEqual(stations, {5, 6})
        self.assertEqual(len(self.take()), 4)


if __name__ == "__main__":
    unittest.main()
