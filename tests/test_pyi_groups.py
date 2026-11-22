"""Interrogation and counter interrogation groups (ticket D1 of the v3 plan)."""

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


if __name__ == "__main__":
    unittest.main()
