"""Collection properties return tuples (ticket C4 of the v3 plan, DEC-15)."""

import unittest

import c104


class CollectionTupleTest(unittest.TestCase):
    def setUp(self):
        self.server = c104.Server(ip="127.0.0.1", port=24800)
        self.station = self.server.add_station(common_address=1)
        self.point = self.station.add_point(io_address=1, info=c104.SingleInfo(True))
        self.client = c104.Client()
        self.connection = self.client.add_connection(ip="127.0.0.1", port=24800, init=c104.Init.NONE)
        self.cl_station = self.connection.add_station(common_address=1)

    def test_tuples(self):
        batch = c104.Batch(cause=c104.Cot.SPONTANEOUS, points=[self.point])
        for value, item in (
            (self.server.stations, self.station),
            (self.station.points, self.point),
            (self.client.connections, self.connection),
            (self.connection.stations, self.cl_station),
            (batch.points, self.point),
        ):
            self.assertIsInstance(value, tuple)
            self.assertEqual(len(value), 1)
            self.assertIn(item, value)
            with self.assertRaises(AttributeError):
                value.append(item)

    def test_snapshot(self):
        before = self.station.points
        self.station.add_point(io_address=2, info=c104.SingleInfo(False))
        self.assertEqual(len(before), 1)
        self.assertEqual(len(self.station.points), 2)
        self.assertEqual(c104.Server(ip="127.0.0.1", port=24801).stations, ())


if __name__ == "__main__":
    unittest.main()
