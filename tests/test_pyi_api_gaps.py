"""Local address, queued message count, transmit buffer and IPv6 literals (ticket G3 of the v3 plan)."""

import unittest

import c104


class ApiGapsTest(unittest.TestCase):
    def test_local_address(self):
        client = c104.Client()
        plain = client.add_connection(ip="127.0.0.1", port=25360)
        self.assertIsNone(plain.local_ip)
        self.assertEqual(plain.local_port, 0)
        bound = client.add_connection(ip="127.0.0.2", port=25360, local_ip="127.0.0.5", local_port=0)
        self.assertEqual(bound.local_ip, "127.0.0.5")
        port_only = client.add_connection(ip="127.0.0.3", port=25360, local_port=40123)
        self.assertEqual(port_only.local_ip, "0.0.0.0")
        self.assertEqual(port_only.local_port, 40123)
        for local_ip in ("::1", "localhost", "1.2.3"):
            with self.assertRaises(ValueError):
                client.add_connection(ip="127.0.0.4", port=25360, local_ip=local_ip)
        self.assertFalse(bound.is_transmit_buffer_full)

    def test_ipv6_refused(self):
        with self.assertRaises(ValueError):
            c104.Server(ip="::1", port=25361)
        with self.assertRaises(ValueError):
            c104.Client().add_connection(ip="::1", port=25361)

    def test_queued_message_count(self):
        server = c104.Server(ip="127.0.0.1", port=25362, mode=c104.ServerMode.SINGLE_REDUNDANCY_GROUP)
        server.auto_end_of_initialization = False
        point = server.add_station(common_address=5).add_point(io_address=11, type=c104.Type.M_SP_NA_1)
        self.assertEqual(server.queued_message_count, 0)
        server.start()
        try:
            self.assertTrue(point.transmit(cause=c104.Cot.SPONTANEOUS))
            self.assertEqual(server.queued_message_count, 1)
        finally:
            server.stop()
        # the events stay in the buffer over a restart, as in mode MULTIPLE_REDUNDANCY_GROUPS
        server.start()
        try:
            self.assertEqual(server.queued_message_count, 1)
        finally:
            server.stop()
        self.assertEqual(c104.Server(ip="127.0.0.1", port=25363).queued_message_count, 0)

    def test_queued_message_count_without_an_added_group(self):
        # MULTIPLE_REDUNDANCY_GROUPS without add_redundancy_group: one group for all clients, and it is counted
        server = c104.Server(ip="127.0.0.1", port=25364, mode=c104.ServerMode.MULTIPLE_REDUNDANCY_GROUPS)
        server.auto_end_of_initialization = False
        point = server.add_station(common_address=5).add_point(io_address=11, type=c104.Type.M_SP_NA_1)
        sent = 0
        for _ in range(2):  # the group is not created a second time by a restart, its events stay
            server.start()
            try:
                self.assertEqual(server.redundancy_groups, [])
                self.assertEqual(server.queued_message_count, sent)
                self.assertTrue(point.transmit(cause=c104.Cot.SPONTANEOUS))
                sent += 1
                self.assertEqual(server.queued_message_count, sent)
            finally:
                server.stop()


if __name__ == "__main__":
    unittest.main()
