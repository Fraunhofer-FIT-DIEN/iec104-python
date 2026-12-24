"""Redundancy groups of the client, IEC 60870-5-104 clause 10 (ticket G2 of the v3 plan)."""

import time
import unittest

import c104


def wait_for(predicate, timeout_s=8.0, interval_s=0.05):
    deadline = time.time() + timeout_s
    while time.time() < deadline:
        if predicate():
            return True
        time.sleep(interval_s)
    return False


class ClientRedundancyTest(unittest.TestCase):
    def test_configuration(self):
        client = c104.Client()
        a = client.add_connection(ip="127.0.0.1", port=25350, init=c104.Init.NONE)
        b = client.add_connection(ip="127.0.0.2", port=25350, init=c104.Init.NONE)
        self.assertEqual(a.redundancy_group, ())
        self.assertFalse(a.is_started)
        with self.assertRaises(ValueError):
            a.activate()
        with self.assertRaises(ValueError):
            client.add_redundancy_group(connections=[a])
        client.add_redundancy_group(connections=[a, b])
        self.assertEqual(client.redundancy_groups, [(a, b)])
        self.assertEqual(b.redundancy_group, (a, b))
        with self.assertRaises(ValueError):
            client.add_redundancy_group(connections=[b, a])

    def test_switch_over(self):
        server = c104.Server(ip="0.0.0.0", port=25351, tick_rate_ms=50, mode=c104.ServerMode.SINGLE_REDUNDANCY_GROUP)
        server.auto_end_of_initialization = False
        server.add_station(common_address=5).add_point(io_address=11, type=c104.Type.M_SP_NA_1)
        client = c104.Client(tick_rate_ms=50)
        a = client.add_connection(ip="127.0.0.1", port=25351, init=c104.Init.INTERROGATION)
        b = client.add_connection(ip="127.0.0.2", port=25351, init=c104.Init.INTERROGATION)
        client.add_redundancy_group(connections=[a, b])
        server.start()
        client.start()
        try:
            self.assertTrue(wait_for(lambda: a.is_connected and b.is_connected and (a.is_started or b.is_started)))
            time.sleep(0.3)
            self.assertNotEqual(a.is_started, b.is_started)
            started, standby = (a, b) if a.is_started else (b, a)
            # manual switch-over and back
            self.assertTrue(standby.activate(timeout_ms=3000))
            self.assertFalse(started.is_started)
            self.assertTrue(started.is_connected)
            self.assertTrue(started.activate(timeout_ms=3000))
            # no callback waits, so activate() is refused in one
            refused = []
            # the timer runs for a point of the started connection only
            timer_point = started.get_station(common_address=5).get_point(io_address=11)

            def on_timer(point: c104.Point) -> None:
                try:
                    standby.activate(timeout_ms=3000)
                except RuntimeError as error:
                    refused.append(str(error))

            timer_point.on_timer(callable=on_timer, interval_ms=50)
            self.assertTrue(wait_for(lambda: refused))
            self.assertTrue(started.is_started)
            # connection loss of the started connection
            started.disconnect()
            self.assertTrue(wait_for(lambda: standby.is_started))
            self.assertEqual(server.active_connection_count, 1)
        finally:
            client.stop()
            server.stop()


if __name__ == "__main__":
    unittest.main()
