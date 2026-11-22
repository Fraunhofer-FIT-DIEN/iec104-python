"""Activation termination options of server and client (tickets D6 and D7 of the v3 plan)."""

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


class TerminationDefaultsTest(unittest.TestCase):
    def test_defaults(self):
        server = c104.Server(ip="127.0.0.1", port=25230)
        self.assertTrue(server.send_activation_termination)
        self.assertTrue(server.setpoint_activation_termination)
        self.assertFalse(server.bitstring_activation_termination)
        connection = c104.Client().add_connection(ip="127.0.0.1", port=25230)
        self.assertFalse(connection.await_activation_termination)
        self.assertTrue(connection.await_setpoint_termination)
        self.assertFalse(connection.await_bitstring_termination)


class TerminationLoopbackTest(unittest.TestCase):
    def setUp(self):
        for port in range(25231, 25239):
            self.server = c104.Server(ip="127.0.0.1", port=port, tick_rate_ms=100)
            sv_station = self.server.add_station(common_address=5)
            sv_station.add_point(io_address=1, info=c104.SingleCmd(False))
            sv_station.add_point(io_address=2, info=c104.ShortCmd(0.0))
            sbo = sv_station.add_point(io_address=3, info=c104.SingleCmd(False))
            sbo.command_mode = c104.CommandMode.SELECT_AND_EXECUTE
            self.client = c104.Client(tick_rate_ms=100, command_timeout_ms=1000)
            self.connection = self.client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.NONE)
            cl_station = self.connection.add_station(common_address=5)
            self.single = cl_station.add_point(io_address=1, info=c104.SingleCmd(True))
            self.setpoint = cl_station.add_point(io_address=2, info=c104.ShortCmd(1.5))
            self.sbo = cl_station.add_point(io_address=3, info=c104.SingleCmd(True))
            self.sbo.command_mode = c104.CommandMode.SELECT_AND_EXECUTE
            self.server.start()
            self.client.start()
            if wait_for(lambda: self.connection.is_connected, 3.0):
                return
            self.stop()
        self.fail("no loopback connection")

    def stop(self):
        self.client.stop()
        self.server.stop()

    def tearDown(self):
        self.stop()

    def test_direct_command_completes_on_act_con_by_default(self):
        self.server.send_activation_termination = False  # a v2 server
        self.assertTrue(self.single.transmit(cause=c104.Cot.ACTIVATION))

    def test_await_activation_termination(self):
        self.connection.await_activation_termination = True
        self.assertTrue(self.single.transmit(cause=c104.Cot.ACTIVATION))
        self.assertTrue(self.setpoint.transmit(cause=c104.Cot.ACTIVATION))
        # a server without ACT_TERM in direct mode: the command times out
        self.server.send_activation_termination = False
        self.assertFalse(self.single.transmit(cause=c104.Cot.ACTIVATION))

    def test_setpoint_termination_optional(self):
        self.connection.await_activation_termination = True
        self.server.setpoint_activation_termination = False
        self.assertFalse(self.setpoint.transmit(cause=c104.Cot.ACTIVATION))
        self.connection.await_setpoint_termination = False
        self.assertTrue(self.setpoint.transmit(cause=c104.Cot.ACTIVATION))

    def test_select_and_execute_waits_for_termination(self):
        self.assertTrue(self.sbo.transmit(cause=c104.Cot.ACTIVATION))

    def test_cancel_selection(self):
        # D7: without a selection the server answers with a negative DEACT_CON
        self.assertFalse(self.sbo.cancel_selection())
        with self.assertRaises(ValueError):
            self.single.cancel_selection()


if __name__ == "__main__":
    unittest.main()
