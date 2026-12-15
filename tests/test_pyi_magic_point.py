"""Magic point: fixed address, changing information class (ticket I1 of the v3 plan)."""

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


class MagicPointTest(unittest.TestCase):
    def setUp(self):
        self.server = c104.Server(ip="127.0.0.1", port=25390)
        self.station = self.server.add_station(common_address=1)

    def test_starts_without_information(self):
        point = self.station.add_magic_point(io_address=99)
        self.assertTrue(point.is_magic)
        self.assertIsNone(point.info)
        self.assertIsNone(point.type)
        self.assertIsNone(point.value)
        self.assertFalse(point.timestamped)
        self.assertIn("type=None, magic=True", repr(point))
        self.assertIs(self.station.get_point(io_address=99), point)
        self.assertIsNone(self.station.add_magic_point(io_address=99))
        self.assertIsNone(self.station.add_point(io_address=99, info=c104.SingleInfo(True)))
        with self.assertRaises(ValueError):
            self.station.add_magic_point(io_address=16777216)
        with self.assertRaises(ValueError):
            point.transmit(cause=c104.Cot.SPONTANEOUS)

    def test_normal_point_is_not_magic(self):
        point = self.station.add_point(io_address=1, info=c104.SingleInfo(True))
        self.assertFalse(point.is_magic)
        with self.assertRaises(ValueError):
            point.info = c104.ShortInfo(1.0)

    def test_information_class_changes(self):
        point = self.station.add_magic_point(io_address=99)
        point.info = c104.SingleInfo(True)
        self.assertEqual(point.type, c104.Type.M_SP_NA_1)
        self.assertIs(point.value, True)
        point.info = c104.ShortInfo(1.5, recorded_at=c104.DateTime.now())
        self.assertEqual(point.type, c104.Type.M_ME_TF_1)
        self.assertTrue(point.timestamped)
        self.assertEqual(point.value, 1.5)
        point.info = c104.SingleCmd(True)
        self.assertEqual(point.type, c104.Type.C_SC_NA_1)
        self.assertFalse(point.timestamped)
        point.info = c104.BinaryCounterInfo(7)
        self.assertEqual(point.type, c104.Type.M_IT_NA_1)
        # value and quality act on the current information
        point.value = 8
        self.assertEqual(point.info.value, 8)
        with self.assertRaises((TypeError, ValueError)):
            point.info = None
        self.assertEqual(point.type, c104.Type.M_IT_NA_1)

    def test_options_of_regular_operation_are_refused(self):
        point = self.station.add_magic_point(io_address=99)
        point.info = c104.ShortInfo(1.5)
        self.assertFalse(point.interrogation_enabled)
        self.assertEqual(point.report_ms, 0)
        with self.assertRaises(ValueError):
            point.interrogation_enabled = True
        with self.assertRaises(ValueError):
            point.report_ms = 1000
        with self.assertRaises(ValueError):
            point.groups = [1]
        with self.assertRaises(ValueError):
            point.spontaneous_on_change = True
        with self.assertRaises(ValueError):
            point.double_transmission = True
        with self.assertRaises(ValueError):
            point.related_io_address = 1
        with self.assertRaises(ValueError):
            c104.Batch(cause=c104.Cot.SPONTANEOUS, points=[point])
        point.info = c104.SingleCmd(True)
        with self.assertRaises(ValueError):
            point.command_mode = c104.CommandMode.SELECT_AND_EXECUTE

    def test_client_side(self):
        client = c104.Client()
        station = client.add_connection(ip="127.0.0.1", port=25390, init=c104.Init.NONE).add_station(1)
        point = station.add_magic_point(io_address=99)
        self.assertTrue(point.is_magic)
        self.assertIsNone(point.info)
        point.info = c104.DoubleCmd(c104.Double.ON)
        self.assertEqual(point.type, c104.Type.C_DC_NA_1)


class MagicPointLoopbackTest(unittest.TestCase):
    def setUp(self):
        self.server = c104.Server(ip="127.0.0.1", port=25391)
        self.station = self.server.add_station(common_address=1)
        self.station.add_point(io_address=10, info=c104.SingleInfo(True))
        self.magic = self.station.add_magic_point(io_address=99)
        self.unexpected = []
        self.lock = threading.Lock()

        def on_unexpected(server: c104.Server, message: c104.IncomingMessage, cause: c104.Umc) -> None:
            with self.lock:
                self.unexpected.append((message.io_address, cause))

        self.on_unexpected = on_unexpected
        self.server.on_unexpected_message(callable=on_unexpected)
        self.server.start()
        self.client = c104.Client()
        self.connection = self.client.add_connection(ip="127.0.0.1", port=25391, init=c104.Init.NONE)
        self.cl_station = self.connection.add_station(common_address=1)
        self.client.start()
        self.assertTrue(wait_for(lambda: self.connection.is_connected))

    def tearDown(self):
        self.client.stop()
        self.server.stop()

    def test_not_part_of_interrogation(self):
        self.magic.info = c104.ShortInfo(1.5)
        self.assertTrue(self.connection.interrogation(common_address=1))
        self.assertTrue(wait_for(lambda: self.cl_station.get_point(io_address=10) is not None))
        self.assertIsNone(self.cl_station.get_point(io_address=99))
        self.magic.info = c104.BinaryCounterInfo(7)
        self.assertTrue(self.connection.counter_interrogation(common_address=1))
        self.assertIsNone(self.cl_station.get_point(io_address=99))

    def test_transmits_the_current_class(self):
        cl_point = self.cl_station.add_point(io_address=99, info=c104.ShortInfo(0.0))
        self.magic.info = c104.ShortInfo(2.5)
        self.assertTrue(self.magic.transmit(cause=c104.Cot.SPONTANEOUS))
        self.assertTrue(wait_for(lambda: cl_point.value == 2.5))

    def test_other_class_is_a_mismatch(self):
        # I1: a received type other than the current one is refused as for every point
        self.magic.info = c104.ShortInfo(1.5)
        command = self.cl_station.add_point(io_address=99, info=c104.SingleCmd(True))
        self.assertFalse(command.transmit(cause=c104.Cot.ACTIVATION))
        self.assertTrue(wait_for(lambda: len(self.unexpected) > 0))
        with self.lock:
            self.assertEqual(self.unexpected[0], (99, c104.Umc.MISMATCHED_TYPE_ID))
        self.assertEqual(self.magic.type, c104.Type.M_ME_NC_1)


if __name__ == "__main__":
    unittest.main()
