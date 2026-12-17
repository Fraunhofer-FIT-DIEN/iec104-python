"""Commands issued in a callback of the same connection are sent after the callback returned."""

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


class CallbackSendTest(unittest.TestCase):
    def setUp(self):
        self.lock = threading.Lock()
        self.sv_types = []
        self.results = {}
        self.errors = {}
        self.action = None

        self.server = c104.Server(ip="127.0.0.1", port=25403)
        self.station = self.server.add_station(common_address=1)
        self.point = self.station.add_point(io_address=11, info=c104.SingleInfo(True))
        self.command = self.station.add_point(io_address=12, info=c104.SingleCmd(False))
        self.measurement = self.station.add_point(io_address=13, info=c104.ShortInfo(1.5), report_ms=1000)

        def sv_on_receive_asdu(server: c104.Server, peer: c104.Peer, asdu: bytes) -> bool:
            with self.lock:
                self.sv_types.append(asdu[0])
            return False

        def cl_on_receive(
            point: c104.Point, previous_info: c104.Information, message: c104.IncomingMessage
        ) -> c104.ResponseState:
            action, self.action = self.action, None
            if action:
                name, call = action
                try:
                    self.results[name] = call()
                except RuntimeError as error:
                    self.errors[name] = str(error)
            return c104.ResponseState.SUCCESS

        self.callbacks = (sv_on_receive_asdu, cl_on_receive)
        self.server.on_receive_asdu(callable=sv_on_receive_asdu)
        self.server.start()

        self.client = c104.Client()
        self.connection = self.client.add_connection(ip="127.0.0.1", port=25403, init=c104.Init.NONE)
        self.cl_station = self.connection.add_station(common_address=1)
        self.cl_point = self.cl_station.add_point(io_address=11, info=c104.SingleInfo(False))
        self.cl_command = self.cl_station.add_point(io_address=12, info=c104.SingleCmd(True))
        self.cl_measurement = self.cl_station.add_point(io_address=13, info=c104.ShortInfo(0.0))
        self.cl_point.on_receive(callable=cl_on_receive)
        self.client.start()
        self.assertTrue(wait_for(lambda: self.connection.is_connected))
        self.assertTrue(wait_for(lambda: self.server.active_connection_count == 1))

    def tearDown(self):
        self.client.stop()
        self.server.stop()

    def in_callback(self, name, call):
        """run call inside on_receive of the client point, on the communication thread of the connection"""
        self.action = (name, call)
        self.assertTrue(self.point.transmit(cause=c104.Cot.SPONTANEOUS))
        self.assertTrue(wait_for(lambda: name in self.results or name in self.errors), name)

    def server_saw(self, type_id):
        def check():
            with self.lock:
                return type_id in self.sv_types

        return wait_for(check)

    def test_commands_without_waiting_are_sent_after_the_callback(self):
        con = self.connection
        # by type identification: P_AC_NA_1 (113) has no member in c104.Type
        calls = {
            100: lambda: con.interrogation(common_address=1, wait_for_response=False),
            101: lambda: con.counter_interrogation(common_address=1, wait_for_response=False),
            103: lambda: con.clock_sync(common_address=1, wait_for_response=False),
            107: lambda: con.test(common_address=1, wait_for_response=False),
            113: lambda: self.cl_measurement.set_periodic_transmission(
                enabled=False, wait_for_response=False
            ),
        }
        for type_id, call in calls.items():
            with self.subTest(type=type_id):
                self.in_callback(str(type_id), call)
                self.assertEqual(self.errors, {})
                self.assertTrue(self.results[str(type_id)])
                self.assertTrue(self.server_saw(type_id))
        self.assertTrue(self.connection.is_connected)

    def test_waiting_for_the_response_is_refused(self):
        con = self.connection
        calls = {
            "interrogation": lambda: con.interrogation(common_address=1),
            "counter_interrogation": lambda: con.counter_interrogation(common_address=1),
            "clock_sync": lambda: con.clock_sync(common_address=1),
            "test": lambda: con.test(common_address=1),
            "read": self.cl_point.read,
            "transmit": lambda: self.cl_command.transmit(cause=c104.Cot.ACTIVATION),
            "file": lambda: con.read_file(common_address=1, io_address=1, name_of_file=1),
        }
        for name, call in calls.items():
            with self.subTest(call=name):
                self.in_callback(name, call)
                self.assertIn(name, self.errors)
                self.assertIn("callback of the same connection", self.errors[name])
        with self.lock:
            self.assertEqual(self.sv_types, [])
        # the connection still works from another thread
        self.assertTrue(self.cl_command.transmit(cause=c104.Cot.ACTIVATION))

    def test_mute_and_unmute_from_the_callback(self):
        self.in_callback("mute", self.connection.mute)
        self.assertTrue(self.results["mute"])
        self.assertTrue(wait_for(lambda: self.connection.is_muted))
        # a muted connection receives no user data: unmute from outside
        self.assertTrue(self.connection.unmute())
        self.assertTrue(wait_for(lambda: not self.connection.is_muted))
        self.in_callback("unmute", self.connection.unmute)
        self.assertTrue(self.results["unmute"])
        self.assertTrue(self.cl_point.read())


if __name__ == "__main__":
    unittest.main()
