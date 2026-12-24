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


class MagicPointMirrorTest(unittest.TestCase):
    """Ticket I2: a magic point of a server takes every command and mirrors it."""

    def setUp(self):
        self.server = c104.Server(ip="127.0.0.1", port=25392)
        self.station = self.server.add_station(common_address=1)
        self.magic = self.station.add_magic_point(io_address=99)
        self.lock = threading.Lock()
        self.frames = []
        self.calls = []
        self.unexpected = []
        self.answer = c104.ResponseState.SUCCESS

        def on_receive(
            point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
        ) -> c104.ResponseState:
            with self.lock:
                self.calls.append((previous_info, message.type))
            return self.answer

        def on_unexpected(server: c104.Server, message: c104.IncomingMessage, cause: c104.Umc) -> None:
            with self.lock:
                self.unexpected.append(cause)

        def on_raw(connection: c104.Connection, data: bytes) -> None:
            frame = c104.explain_bytes_dict(apdu=data)
            if frame.get("format") == "I":
                with self.lock:
                    self.frames.append((frame["type"], frame["cot"], frame["firstInformationObjectAddress"]))

        self.callbacks = (on_receive, on_unexpected, on_raw)
        self.magic.on_receive(callable=on_receive)
        self.server.on_unexpected_message(callable=on_unexpected)
        self.server.start()
        self.client = c104.Client()
        self.connection = self.client.add_connection(ip="127.0.0.1", port=25392, init=c104.Init.NONE)
        self.connection.on_receive_raw(callable=on_raw)
        self.cl_station = self.connection.add_station(common_address=1)
        self.client.start()
        self.assertTrue(wait_for(lambda: self.connection.is_connected))

    def tearDown(self):
        self.client.stop()
        self.server.stop()

    def seen(self, frame):
        def check():
            with self.lock:
                return frame in self.frames

        return wait_for(check)

    def test_every_command_is_confirmed_and_returned(self):
        T, C = c104.Type, c104.Cot
        cases = [
            (c104.SingleCmd, (True,), T.C_SC_NA_1, T.M_SP_NA_1, T.C_SC_TA_1, T.M_SP_TB_1, C.RETURN_INFO_REMOTE),
            (c104.DoubleCmd, (c104.Double.ON,), T.C_DC_NA_1, T.M_DP_NA_1, T.C_DC_TA_1, T.M_DP_TB_1, C.RETURN_INFO_REMOTE),
            (c104.StepCmd, (c104.Step.HIGHER,), T.C_RC_NA_1, T.M_ST_NA_1, T.C_RC_TA_1, T.M_ST_TB_1, C.RETURN_INFO_REMOTE),
            (c104.BinaryCmd, (0x12345678,), T.C_BO_NA_1, T.M_BO_NA_1, T.C_BO_TA_1, T.M_BO_TB_1, C.SPONTANEOUS),
            (c104.NormalizedCmd, (0.5,), T.C_SE_NA_1, T.M_ME_NA_1, T.C_SE_TA_1, T.M_ME_TD_1, C.SPONTANEOUS),
            (c104.ScaledCmd, (100,), T.C_SE_NB_1, T.M_ME_NB_1, T.C_SE_TB_1, T.M_ME_TE_1, C.SPONTANEOUS),
            (c104.ShortCmd, (1.5,), T.C_SE_NC_1, T.M_ME_NC_1, T.C_SE_TC_1, T.M_ME_TF_1, C.SPONTANEOUS),
        ]
        sender = self.cl_station.add_magic_point(io_address=99)
        for cls, args, plain, plain_return, timed, timed_return, cause in cases:
            for stamp in (False, True):
                command, returned = (timed, timed_return) if stamp else (plain, plain_return)
                with self.subTest(command=command):
                    sender.info = cls(*args, recorded_at=c104.DateTime.now()) if stamp else cls(*args)
                    self.assertEqual(sender.type, command)
                    self.assertTrue(sender.transmit(cause=C.ACTIVATION))
                    # the point took the command, with its form
                    self.assertEqual(self.magic.type, command)
                    self.assertEqual(self.magic.timestamped, stamp)
                    self.assertIsInstance(self.magic.info, cls)
                    # confirmation in the type of the request, state in the monitoring type
                    self.assertTrue(self.seen((command, C.ACTIVATION_CON, 99)))
                    self.assertTrue(self.seen((returned, cause, 99)))
                    # the sending magic point takes the return information (I3)
                    self.assertTrue(wait_for(lambda: sender.type == returned))
        with self.lock:
            self.assertEqual(len(self.calls), 14)
            # no information before the first command, then the previous command
            self.assertIsNone(self.calls[0][0])
            self.assertIsInstance(self.calls[1][0], c104.SingleCmd)
            self.assertEqual(self.unexpected, [])
        self.assertEqual(self.station.points, (self.magic,))

    def test_rejected_command_leaves_the_point_untouched(self):
        self.answer = c104.ResponseState.FAILURE
        command = self.cl_station.add_point(io_address=99, info=c104.SingleCmd(True))
        self.assertFalse(command.transmit(cause=c104.Cot.ACTIVATION))
        self.assertIsNone(self.magic.info)
        self.assertFalse(self.magic.timestamped)
        self.magic.info = c104.ShortInfo(2.5)
        self.assertFalse(command.transmit(cause=c104.Cot.ACTIVATION))
        self.assertEqual(self.magic.type, c104.Type.M_ME_NC_1)
        self.assertEqual(self.magic.value, 2.5)
        with self.lock:
            self.assertNotIn((c104.Type.M_SP_NA_1, c104.Cot.RETURN_INFO_REMOTE, 99), self.frames)

    def test_select_is_confirmed_without_selection(self):
        command = self.cl_station.add_point(
            io_address=99, info=c104.SingleCmd(True), command_mode=c104.CommandMode.SELECT_AND_EXECUTE
        )
        self.assertTrue(command.transmit(cause=c104.Cot.ACTIVATION))
        self.assertIsNone(self.magic.selected_by)
        with self.lock:
            # the select does not reach the point, the execute does
            self.assertEqual(len(self.calls), 1)
        self.assertTrue(self.seen((c104.Type.M_SP_NA_1, c104.Cot.RETURN_INFO_REMOTE, 99)))

    def test_parameter_is_loaded(self):
        parameter = self.cl_station.add_point(io_address=99, info=c104.ShortParameter(0.5, c104.Kpa.THRESHOLD))
        self.assertTrue(parameter.transmit(cause=c104.Cot.ACTIVATION))
        self.assertEqual(self.magic.type, c104.Type.P_ME_NC_1)
        self.assertEqual(self.magic.value, 0.5)
        self.assertTrue(self.seen((c104.Type.P_ME_NC_1, c104.Cot.ACTIVATION_CON, 99)))

    def test_read_answers_with_the_current_information(self):
        reader = self.cl_station.add_point(io_address=99, info=c104.ShortInfo(0.0))
        # nothing to read yet
        self.assertFalse(reader.read())
        self.magic.info = c104.ShortInfo(3.5)
        self.assertTrue(reader.read())
        self.assertEqual(reader.value, 3.5)
        # a command cannot be read
        self.magic.info = c104.SingleCmd(True)
        self.assertFalse(reader.read())


class MagicPointClientTest(unittest.TestCase):
    """Ticket I3: a magic point of a client takes every monitoring type."""

    def setUp(self):
        self.server = c104.Server(ip="127.0.0.1", port=25393)
        self.station = self.server.add_station(common_address=1)
        self.source = self.station.add_magic_point(io_address=99)
        self.lock = threading.Lock()
        self.calls = []
        self.unexpected = []
        self.answer = c104.ResponseState.SUCCESS

        def on_receive(
            point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
        ) -> c104.ResponseState:
            with self.lock:
                self.calls.append((previous_info, message.type))
            return self.answer

        def on_unexpected(connection: c104.Connection, message: c104.IncomingMessage, cause: c104.Umc) -> None:
            with self.lock:
                self.unexpected.append(cause)

        self.callbacks = (on_receive, on_unexpected)
        self.server.start()
        self.client = c104.Client()
        self.connection = self.client.add_connection(ip="127.0.0.1", port=25393, init=c104.Init.NONE)
        self.connection.on_unexpected_message(callable=on_unexpected)
        self.cl_station = self.connection.add_station(common_address=1)
        self.magic = self.cl_station.add_magic_point(io_address=99)
        self.magic.on_receive(callable=on_receive)
        self.client.start()
        self.assertTrue(wait_for(lambda: self.connection.is_connected))

    def tearDown(self):
        self.client.stop()
        self.server.stop()

    def count(self):
        with self.lock:
            return len(self.calls)

    def test_every_monitoring_type_is_taken(self):
        T = c104.Type
        now = c104.DateTime.now
        cases = [
            (c104.SingleInfo(True), T.M_SP_NA_1),
            (c104.SingleInfo(False, recorded_at=now()), T.M_SP_TB_1),
            (c104.DoubleInfo(c104.Double.ON), T.M_DP_NA_1),
            (c104.DoubleInfo(c104.Double.OFF, recorded_at=now()), T.M_DP_TB_1),
            (c104.StepInfo(3, False), T.M_ST_NA_1),
            (c104.StepInfo(-3, True, recorded_at=now()), T.M_ST_TB_1),
            (c104.BinaryInfo(0x12345678), T.M_BO_NA_1),
            (c104.BinaryInfo(0x1, recorded_at=now()), T.M_BO_TB_1),
            (c104.NormalizedInfo(0.5), T.M_ME_NA_1),
            (c104.NormalizedInfo(-0.5, recorded_at=now()), T.M_ME_TD_1),
            (c104.ScaledInfo(100), T.M_ME_NB_1),
            (c104.ScaledInfo(-100, recorded_at=now()), T.M_ME_TE_1),
            (c104.ShortInfo(1.5), T.M_ME_NC_1),
            (c104.ShortInfo(-1.5, recorded_at=now()), T.M_ME_TF_1),
            (c104.BinaryCounterInfo(7), T.M_IT_NA_1),
            (c104.BinaryCounterInfo(8, recorded_at=now()), T.M_IT_TB_1),
            (c104.ProtectionEventInfo(c104.EventState.ON, c104.UInt16(1)), T.M_EP_TD_1),
            (c104.ProtectionStartInfo(c104.StartEvents.PhaseL1, c104.UInt16(2)), T.M_EP_TE_1),
            (c104.ProtectionCircuitInfo(c104.OutputCircuits.PhaseL1, c104.UInt16(3)), T.M_EP_TF_1),
            (c104.StatusAndChanged(c104.PackedSingle.I0, c104.PackedSingle.I1), T.M_PS_NA_1),
        ]
        self.assertIsNone(self.magic.info)
        for number, (info, expected) in enumerate(cases, start=1):
            with self.subTest(type=expected):
                self.source.info = info
                self.assertEqual(self.source.type, expected)
                self.assertTrue(self.source.transmit(cause=c104.Cot.SPONTANEOUS))
                self.assertTrue(wait_for(lambda: self.count() == number))
                self.assertEqual(self.magic.type, expected)
                self.assertIsInstance(self.magic.info, type(info))
                self.assertEqual(repr(self.magic.value), repr(info.value))
                self.assertEqual(self.magic.timestamped, self.source.timestamped)
        with self.lock:
            # no information before the first message, then the previous one
            self.assertIsNone(self.calls[0][0])
            self.assertIsInstance(self.calls[1][0], c104.SingleInfo)
            self.assertEqual([call[1] for call in self.calls], [case[1] for case in cases])
            self.assertEqual(self.unexpected, [])
        self.assertEqual(self.cl_station.points, (self.magic,))

    def test_rejected_message_leaves_the_point_untouched(self):
        self.answer = c104.ResponseState.FAILURE
        self.source.info = c104.ShortInfo(1.5, recorded_at=c104.DateTime.now())
        self.assertTrue(self.source.transmit(cause=c104.Cot.SPONTANEOUS))
        self.assertTrue(wait_for(lambda: self.count() == 1))
        self.assertIsNone(self.magic.info)
        self.assertFalse(self.magic.timestamped)
        self.magic.info = c104.SingleInfo(True)
        self.assertTrue(self.source.transmit(cause=c104.Cot.SPONTANEOUS))
        self.assertTrue(wait_for(lambda: self.count() == 2))
        self.assertEqual(self.magic.type, c104.Type.M_SP_NA_1)
        self.assertIs(self.magic.value, True)

    def test_test_frame_is_shown_but_not_stored(self):
        self.source.info = c104.ShortInfo(1.5)
        self.assertTrue(self.source.transmit(cause=c104.Cot.SPONTANEOUS, test=True))
        self.assertTrue(wait_for(lambda: self.count() == 1))
        self.assertIsNone(self.magic.info)
        with self.lock:
            self.assertEqual(self.calls[0], (None, c104.Type.M_ME_NC_1))

    def test_read_takes_whatever_is_there(self):
        self.source.info = c104.DoubleInfo(c104.Double.ON)
        self.assertTrue(self.magic.read())
        self.assertEqual(self.magic.type, c104.Type.M_DP_NA_1)
        self.source.info = c104.ScaledInfo(42)
        self.assertTrue(self.magic.read())
        self.assertEqual(self.magic.type, c104.Type.M_ME_NB_1)
        self.assertEqual(int(self.magic.value), 42)

    def test_confirmed_parameter_is_taken(self):
        self.magic.info = c104.ShortParameter(0.5, c104.Kpa.THRESHOLD)
        self.assertTrue(self.magic.transmit(cause=c104.Cot.ACTIVATION))
        self.assertEqual(self.source.type, c104.Type.P_ME_NC_1)
        self.assertEqual(self.magic.type, c104.Type.P_ME_NC_1)
        self.assertEqual(self.magic.value, 0.5)
        with self.lock:
            self.assertEqual(self.unexpected, [])

    def test_transmit_keeps_the_checks_of_direction_and_cause(self):
        """Ticket I4: the information set last is sent, with the checks of every point."""
        C = c104.Cot
        with self.assertRaisesRegex(ValueError, "without information"):
            self.source.transmit(cause=C.SPONTANEOUS)
        with self.assertRaisesRegex(ValueError, "without information"):
            self.magic.transmit(cause=C.ACTIVATION)
        # server: a monitoring type with a cause of the control direction
        self.source.info = c104.ShortInfo(1.5)
        with self.assertRaises(ValueError):
            self.source.transmit(cause=C.ACTIVATION)
        # the time tag of one transmission, the point keeps its form
        self.assertTrue(self.source.transmit(cause=C.SPONTANEOUS, timestamp=True))
        self.assertTrue(wait_for(lambda: self.magic.type == c104.Type.M_ME_TF_1))
        self.assertEqual(self.source.type, c104.Type.M_ME_NC_1)
        # a class with time tag only
        self.source.info = c104.ProtectionEventInfo(c104.EventState.ON, c104.UInt16(1))
        with self.assertRaises(ValueError):
            self.source.transmit(cause=C.SPONTANEOUS, timestamp=False)
        # server: a command is a reply only
        self.source.info = c104.SingleCmd(True)
        with self.assertRaises(ValueError):
            self.source.transmit(cause=C.SPONTANEOUS)
        # client: no monitoring type in control direction, not even without strict
        self.magic.info = c104.SingleInfo(True)
        for strict in (True, False):
            with self.assertRaises(ValueError):
                self.magic.transmit(cause=C.SPONTANEOUS, strict=strict)
        with self.assertRaises(ValueError):
            self.magic.transmit(cause=C.ACTIVATION)
        # client: one command class after the other at one address
        self.magic.info = c104.SingleCmd(True)
        self.assertTrue(self.magic.transmit(cause=C.ACTIVATION))
        self.assertEqual(self.source.type, c104.Type.C_SC_NA_1)
        # the return information of the command replaces the information of the magic point
        self.assertTrue(wait_for(lambda: self.magic.type == c104.Type.M_SP_NA_1))
        self.magic.info = c104.ShortCmd(2.5)
        self.assertTrue(self.magic.transmit(cause=C.ACTIVATION, timestamp=True))
        self.assertEqual(self.source.type, c104.Type.C_SE_TC_1)
        self.assertEqual(self.source.value, 2.5)

    def test_regular_point_still_refuses_another_class(self):
        regular = self.cl_station.add_point(io_address=98, info=c104.SingleInfo(False))
        other = self.station.add_magic_point(io_address=98)
        other.info = c104.ShortInfo(1.5)
        self.assertTrue(other.transmit(cause=c104.Cot.SPONTANEOUS))

        def mismatch():
            with self.lock:
                return c104.Umc.MISMATCHED_TYPE_ID in self.unexpected

        self.assertTrue(wait_for(mismatch))
        self.assertIs(regular.value, False)


if __name__ == "__main__":
    unittest.main()
