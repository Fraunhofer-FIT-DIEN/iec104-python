"""File transfer options and types of the server (ticket F1 of the v3 plan); the frame sequences are covered by
tests/test_server_file.cpp."""

from __future__ import annotations  # callback signatures with "X | None" on python 3.9

import datetime
import unittest

import c104


class FileServerTest(unittest.TestCase):
    def test_options(self):
        server = c104.Server(ip="127.0.0.1", port=25310)
        self.assertFalse(server.file_transfer_enabled)
        self.assertEqual(server.max_file_size, 1048576)
        self.assertEqual(server.max_file_sections, 255)
        self.assertEqual(server.file_transfer_timeout_ms, 3000)
        server.file_transfer_enabled = True
        server.max_file_size = 16777215
        server.max_file_sections = 1
        server.file_transfer_timeout_ms = 10000
        with self.assertRaises(ValueError):
            server.max_file_size = 16777216
        with self.assertRaises(ValueError):
            server.max_file_sections = 256
        with self.assertRaises(ValueError):
            server.file_transfer_timeout_ms = 0

    def test_callbacks(self):
        server = c104.Server(ip="127.0.0.1", port=25311)

        def on_request(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int) -> list[bytes] | None:
            return None

        server.on_file_request(callable=on_request)
        with self.assertRaises(ValueError):
            server.on_file_request(callable=lambda s, st, i, n: None)

    def test_file_info(self):
        created = datetime.datetime(2026, 1, 2, 3, 4, 5, tzinfo=datetime.timezone.utc)
        entry = c104.FileInfo(io_address=100, name_of_file=2, length=10, created_at=created, is_directory=True, status=31)
        self.assertEqual(entry.io_address, 100)
        self.assertEqual(entry.name_of_file, 2)
        self.assertEqual(entry.length, 10)
        self.assertTrue(entry.is_directory)
        self.assertEqual(entry.status, 31)
        self.assertEqual(entry.created_at.value, created)
        self.assertIsNone(c104.FileInfo(1, 1).created_at)
        for kwargs in ({"name_of_file": 0}, {"length": 16777216}, {"status": 32}):
            with self.assertRaises(ValueError):
                c104.FileInfo(**{"io_address": 1, "name_of_file": 1, **kwargs})

    def test_types(self):
        self.assertEqual(int(c104.Type.F_FR_NA_1), 120)
        self.assertEqual(int(c104.Type.F_SC_NB_1), 127)

    def test_directory_needs_server_station(self):
        client = c104.Client()
        station = client.add_connection(ip="127.0.0.1", port=25312).add_station(common_address=1)
        with self.assertRaises(ValueError):
            station.transmit_file_directory(entries=[c104.FileInfo(1, 1)])


if __name__ == "__main__":
    unittest.main()
