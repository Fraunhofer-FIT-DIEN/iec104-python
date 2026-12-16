"""Raw frames: write octets to the socket as they are (ticket I5b of the v3 plan)."""

import threading
import time
import unittest
from pathlib import Path

import c104

CERTS = Path(__file__).resolve().parent / "certs"

TESTFR_ACT = bytes.fromhex("68 04 43 00 00 00")
TESTFR_CON = bytes.fromhex("68 04 83 00 00 00")
# I format, N(S)=0, N(R)=0: station interrogation for common address 1
INTERROGATION = bytes.fromhex("64 01 06 00 01 00 00 00 00 14")
I_FRAME = bytes([0x68, 4 + len(INTERROGATION), 0, 0, 0, 0]) + INTERROGATION
# read command for IOA 11 of common address 1
READ = bytes.fromhex("66 01 05 00 01 00 0b 00 00")


def wait_for(predicate, timeout_s=10.0, interval_s=0.05):
    deadline = time.time() + timeout_s
    while time.time() < deadline:
        if predicate():
            return True
        time.sleep(interval_s)
    return False


class RawFrameBase(unittest.TestCase):
    PORT = 0

    def transport_security(self, server: bool):
        return None

    def setUp(self):
        self.lock = threading.Lock()
        self.sv_received = []
        self.sv_sent = []
        self.cl_received = []
        self.cl_sent = []
        self.sv_asdus = []
        self.sv_hook = lambda server, peer, data: False
        self.cl_hook = lambda connection, data: False

        def sv_on_receive_raw(server: c104.Server, data: bytes) -> None:
            with self.lock:
                self.sv_received.append(data)

        def sv_on_send_raw(server: c104.Server, data: bytes) -> None:
            with self.lock:
                self.sv_sent.append(data)

        def cl_on_receive_raw(connection: c104.Connection, data: bytes) -> None:
            with self.lock:
                self.cl_received.append(data)

        def cl_on_send_raw(connection: c104.Connection, data: bytes) -> None:
            with self.lock:
                self.cl_sent.append(data)

        def sv_on_receive_asdu(server: c104.Server, peer: c104.Peer, asdu: bytes) -> bool:
            with self.lock:
                self.sv_asdus.append(asdu)
            return self.sv_hook(server, peer, asdu)

        def cl_on_receive_asdu(connection: c104.Connection, asdu: bytes) -> bool:
            return self.cl_hook(connection, asdu)

        self.callbacks = (
            sv_on_receive_raw,
            sv_on_send_raw,
            cl_on_receive_raw,
            cl_on_send_raw,
            sv_on_receive_asdu,
            cl_on_receive_asdu,
        )

        self.server = c104.Server(ip="127.0.0.1", port=self.PORT, transport_security=self.transport_security(True))
        self.station = self.server.add_station(common_address=1)
        self.point = self.station.add_point(io_address=11, info=c104.SingleInfo(True))
        self.server.on_receive_raw(callable=sv_on_receive_raw)
        self.server.on_send_raw(callable=sv_on_send_raw)
        self.server.on_receive_asdu(callable=sv_on_receive_asdu)
        self.server.start()

        self.client = c104.Client(transport_security=self.transport_security(False))
        self.connection = self.client.add_connection(ip="127.0.0.1", port=self.PORT, init=c104.Init.NONE)
        self.connection.on_receive_raw(callable=cl_on_receive_raw)
        self.connection.on_send_raw(callable=cl_on_send_raw)
        self.connection.on_receive_asdu(callable=cl_on_receive_asdu)
        self.cl_station = self.connection.add_station(common_address=1)
        self.cl_point = self.cl_station.add_point(io_address=11, info=c104.SingleInfo(False))
        self.client.start()
        self.assertTrue(wait_for(lambda: self.connection.is_connected))
        self.assertTrue(wait_for(lambda: self.server.active_connection_count == 1))
        self.peer = self.server.peers[0]

    def tearDown(self):
        self.client.stop()
        self.server.stop()

    def seen(self, where, wanted):
        def check():
            with self.lock:
                return wanted in where

        return wait_for(check)

    def exchange_test_frames(self):
        # client -> server: the server answers the test frame, nobody counted it
        self.assertTrue(self.connection.send_raw(frame=TESTFR_ACT))
        self.assertTrue(self.seen(self.cl_sent, TESTFR_ACT))
        self.assertTrue(self.seen(self.sv_received, TESTFR_ACT))
        self.assertTrue(self.seen(self.cl_received, TESTFR_CON))
        # server -> client
        self.assertTrue(self.server.send_raw(frame=TESTFR_ACT, peer=self.peer))
        self.assertTrue(self.seen(self.sv_sent, TESTFR_ACT))
        self.assertTrue(self.seen(self.cl_received, TESTFR_ACT))
        self.assertTrue(self.seen(self.sv_received, TESTFR_CON))
        # the connection is still usable
        self.assertTrue(self.connection.is_connected)
        self.assertTrue(self.cl_point.read())
        self.assertTrue(self.cl_point.value)


class RawFrameTest(RawFrameBase):
    PORT = 25400

    def test_test_frames_in_both_directions(self):
        self.exchange_test_frames()

    def test_i_frame_reaches_the_server_uncounted(self):
        self.assertTrue(self.connection.send_raw(frame=I_FRAME))
        self.assertTrue(self.seen(self.sv_asdus, INTERROGATION))
        # the server acknowledges a frame the connection never counted: the connection ends
        self.assertTrue(self.seen(self.cl_sent, I_FRAME))

    def test_several_frames_in_one_call(self):
        self.assertTrue(self.connection.send_raw(frame=TESTFR_ACT + TESTFR_ACT))

        def two_confirmations():
            with self.lock:
                return self.cl_received.count(TESTFR_CON) >= 2

        self.assertTrue(wait_for(two_confirmations))

    def test_frame_length_is_checked(self):
        for frame in (b"", bytes(65536)):
            with self.assertRaises(ValueError):
                self.connection.send_raw(frame=frame)
            with self.assertRaises(ValueError):
                self.server.send_raw(frame=frame, peer=self.peer)

    def test_server_needs_a_peer(self):
        with self.assertRaises(TypeError):
            self.server.send_raw(frame=TESTFR_ACT, peer=None)
        with self.assertRaises(TypeError):
            self.server.send_raw(frame=TESTFR_ACT)

    def test_closed_ends_send_nothing(self):
        self.client.stop()
        self.assertTrue(wait_for(lambda: not self.peer.is_open))
        self.assertFalse(self.connection.send_raw(frame=TESTFR_ACT))
        self.assertFalse(self.server.send_raw(frame=TESTFR_ACT, peer=self.peer))
        self.server.stop()
        self.assertFalse(self.server.send_raw(frame=TESTFR_ACT, peer=self.peer))

    def test_peer_of_another_server_is_refused(self):
        other = c104.Server(ip="127.0.0.1", port=25402)
        self.assertFalse(other.send_raw(frame=TESTFR_ACT, peer=self.peer))
        other.start()
        try:
            self.assertFalse(other.send_raw(frame=TESTFR_ACT, peer=self.peer))
        finally:
            other.stop()

    def test_send_from_the_callback_of_the_same_connection(self):
        done = threading.Event()
        results = []

        def cl_hook(connection, data):
            if data[0] == c104.Type.M_SP_NA_1.value and not done.is_set():
                done.set()
                # the communication thread holds the lock of the connection here: both are sent after the return
                results.append(connection.send_asdu(asdu=READ))
                results.append(connection.send_raw(frame=TESTFR_ACT))
            return False

        self.cl_hook = cl_hook
        self.assertTrue(self.point.transmit(cause=c104.Cot.SPONTANEOUS))
        self.assertTrue(done.wait(10))
        self.assertTrue(self.seen(self.sv_asdus, READ))
        self.assertTrue(self.seen(self.cl_received, TESTFR_CON))
        self.assertEqual(results, [True, True])

    def test_send_from_the_callback_of_the_server(self):
        results = []

        def sv_hook(server, peer, data):
            if data == READ:
                results.append(server.send_raw(frame=TESTFR_ACT, peer=peer))
            return False

        self.sv_hook = sv_hook
        self.assertTrue(self.connection.send_asdu(asdu=READ))
        self.assertTrue(self.seen(self.cl_received, TESTFR_ACT))
        self.assertTrue(self.seen(self.sv_received, TESTFR_CON))
        self.assertEqual(results, [True])


class RawFrameTlsTest(RawFrameBase):
    PORT = 25401

    def transport_security(self, server: bool):
        tls = c104.TransportSecurity(validate=True, only_known=False)
        name = "server1" if server else "client1"
        tls.set_certificate(cert=str(CERTS / f"{name}.crt"), key=str(CERTS / f"{name}.key"))
        tls.set_ca_certificate(cert=str(CERTS / "ca.crt"))
        return tls

    def test_test_frames_pass_through_tls(self):
        self.exchange_test_frames()


del RawFrameBase

if __name__ == "__main__":
    unittest.main()
