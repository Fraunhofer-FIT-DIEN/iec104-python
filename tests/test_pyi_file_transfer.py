"""File transfer between a c104 client and a c104 server (tickets F1 and F2 of the v3 plan)."""

from __future__ import annotations  # callback signatures with "X | None" on python 3.9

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


FILES = {
    1: [bytes(range(256)) * 3, b"tail"],  # two sections, several segments
    2: [],  # empty file
    3: [b"x" * 10],  # exactly one segment
    4: [b"y" * 5000],  # larger than a small client limit
}


class FileTransferTest(unittest.TestCase):
    def setUp(self):
        self.received = {}
        self.queries = []
        self.directories = []
        self.slow = False
        self.lock = threading.Lock()

        def on_request(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int) -> list[bytes] | None:
            if self.slow:
                time.sleep(1.5)
            return FILES.get(name_of_file)

        def on_announced(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int, length: int) -> bool:
            return name_of_file != 9

        def on_received(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int, sections: list[bytes]) -> c104.ResponseState:
            with self.lock:
                self.received[name_of_file] = sections
            return c104.ResponseState.SUCCESS

        def on_directory(server: c104.Server, station: c104.Station, io_address: int) -> list[c104.FileInfo]:
            return [c104.FileInfo(100, nof, sum(len(s) for s in sections)) for nof, sections in FILES.items()]

        def on_delete(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int) -> bool:
            return name_of_file in FILES

        def on_query(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int, start: c104.DateTime | None, stop: c104.DateTime | None) -> bool:
            self.queries.append((name_of_file, start, stop))
            return True

        def on_file_directory(connection: c104.Connection, station: c104.Station, entries: tuple[c104.FileInfo, ...]) -> None:
            self.directories.append(entries)

        for port in range(25321, 25329):
            self.server = c104.Server(ip="127.0.0.1", port=port, tick_rate_ms=50)
            self.server.file_transfer_enabled = True
            self.server.on_file_request(callable=on_request)
            self.server.on_file_announced(callable=on_announced)
            self.server.on_file_received(callable=on_received)
            self.server.on_file_directory(callable=on_directory)
            self.server.on_file_delete(callable=on_delete)
            self.server.on_file_query(callable=on_query)
            self.sv_station = self.server.add_station(common_address=5)
            self.client = c104.Client(tick_rate_ms=50)
            self.connection = self.client.add_connection(ip="127.0.0.1", port=port, init=c104.Init.NONE)
            self.connection.add_station(common_address=5)
            self.connection.on_file_directory(callable=on_file_directory)
            self.server.start()
            self.client.start()
            if wait_for(lambda: self.connection.is_connected, 3.0):
                return
            self.client.stop()
            self.server.stop()
        self.fail("no loopback connection")

    def tearDown(self):
        self.client.stop()
        self.server.stop()

    def test_read_files(self):
        self.assertEqual(self.connection.read_file(5, 100, 1), FILES[1])
        self.assertEqual(self.connection.read_file(5, 100, 2), [])
        self.assertEqual(self.connection.read_file(5, 100, 3), FILES[3])

    def test_read_refused_and_limit(self):
        with self.assertRaises(c104.FileTransferError) as refused:
            self.connection.read_file(5, 100, 7)
        self.assertEqual(refused.exception.code, 0)
        self.connection.max_file_size = 1000
        with self.assertRaises(c104.FileTransferError):
            self.connection.read_file(5, 100, 4)
        # the server is ready for the next transfer
        self.assertEqual(self.connection.read_file(5, 100, 3), FILES[3])

    def test_read_timeout(self):
        self.slow = True
        with self.assertRaises(c104.FileTransferError):
            self.connection.read_file(5, 100, 1, timeout_ms=500)

    def test_write_files(self):
        self.assertTrue(self.connection.write_file(5, 100, 1, [b"a" * 700, b"bc"]))
        self.assertTrue(self.connection.write_file(5, 100, 2, b"single"))
        self.assertTrue(self.connection.write_file(5, 100, 3, b""))
        self.assertEqual(self.received[1], [b"a" * 700, b"bc"])
        self.assertEqual(self.received[2], [b"single"])
        self.assertEqual(self.received[3], [])
        # refused by the server, above its limit
        self.assertFalse(self.connection.write_file(5, 100, 9, b"no"))
        self.server.max_file_size = 10
        self.assertFalse(self.connection.write_file(5, 100, 1, b"0123456789a"))
        with self.assertRaises(ValueError):
            self.connection.write_file(5, 100, 1, [b"ok", b""])

    def test_directory_delete_query(self):
        entries = self.connection.read_directory(5)
        self.assertEqual([e.name_of_file for e in entries], [1, 2, 3, 4])
        self.assertEqual(entries[0].length, 772)
        self.assertTrue(self.connection.delete_file(5, 100, 1))
        self.assertFalse(self.connection.delete_file(5, 100, 8))
        self.assertTrue(self.connection.query_log(5, 100, 1))
        self.assertEqual(self.queries, [(1, None, None)])
        self.sv_station.transmit_file_directory([c104.FileInfo(100, 1, 1)])
        self.assertTrue(wait_for(lambda: len(self.directories) == 1, 3.0))
        self.assertEqual(self.directories[0][0].name_of_file, 1)

    def test_spontaneous_directory_arrives_as_a_whole(self):
        # addresses with gaps do not share an ASDU: three messages, one report
        entries = [c104.FileInfo(100, 1, 10), c104.FileInfo(102, 1, 20), c104.FileInfo(103, 2, 30), c104.FileInfo(200, 1)]
        self.sv_station.transmit_file_directory(entries)
        self.assertTrue(wait_for(lambda: len(self.directories) == 1, 3.0))
        time.sleep(0.3)
        self.assertEqual(len(self.directories), 1)
        self.assertEqual([(e.io_address, e.name_of_file, e.length) for e in self.directories[0]],
                         [(100, 1, 10), (102, 1, 20), (103, 2, 30), (200, 1, 0)])
        # the next directory starts anew
        self.sv_station.transmit_file_directory([c104.FileInfo(300, 1), c104.FileInfo(310, 1)])
        self.assertTrue(wait_for(lambda: len(self.directories) == 2, 3.0))
        self.assertEqual([e.io_address for e in self.directories[1]], [300, 310])

    def test_connection_loss(self):
        self.slow = True
        result = []

        def read():
            try:
                self.connection.read_file(5, 100, 1, timeout_ms=5000)
            except c104.FileTransferError as e:
                result.append(e)

        thread = threading.Thread(target=read)
        thread.start()
        time.sleep(0.3)
        # the connection is lost while the server prepares the file
        self.connection.disconnect()
        thread.join(10)
        self.assertFalse(thread.is_alive())
        self.assertEqual(len(result), 1)


if __name__ == "__main__":
    unittest.main()
