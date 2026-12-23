#!/usr/bin/env python3
"""
Copyright 2026 Fraunhofer Institute for Applied Information Technology FIT

This file is part of iec104-python.
... (GPL header)

Subprocess regression test for SECURITY.md L26 / SECURITY-PLAN.md SEC-37: the
interpreter could hang at exit while TransportSecurity.on_event was registered
and a peer was still handshaking. The lib60870 handshake thread raised the TLS
event during finalization, blocked in PyGILState_Ensure() forever, while the
interpreter (or a destructor) waited for that thread.

The c104 atexit hook now marks the shutdown (no python from lib60870 threads
anymore) and stops live servers and clients while the interpreter is still
fully alive.

The child starts a TLS server with an on_event handler, keeps failing
handshakes going from a daemon thread (each raises a TLS event) and exits
without stopping anything. A hang shows up as subprocess.TimeoutExpired.

Not covered: peers that start a handshake and then stay silent. lib60870 has
no handshake timeout, so Server.stop() (and ~Server) wait for such a peer
with or without on_event; that is the upstream defect tracked as SEC-38.

Run like the other suites, from a directory other than the repo root:
    cd /tmp && python3 -m unittest discover -s \
        /path/to/iec104-python/tests -p 'test_shutdown_tls.py' -v
"""

import os
import shutil
import subprocess
import sys
import tempfile
import unittest

CHILD_TIMEOUT_S = 30.0
PORT = 26413
CERTS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "certs")

_CHILD = """
import socket
import time

import c104

events = []


def on_event(tls: c104.TransportSecurity, level: c104.TlsEventLevel, code: int, message: str, peer: str) -> None:
    events.append((level, code))
    time.sleep(0.05)


tls = c104.TransportSecurity(validate=True, only_known=False)
tls.set_certificate(cert={cert!r}, key={key!r})
tls.set_ca_certificate(cert={ca!r})
tls.on_event(callable=on_event)

server = c104.Server(ip="127.0.0.1", port={port}, transport_security=tls)
server.start()

# a daemon thread keeps opening connections that send garbage instead of a
# ClientHello: every failed handshake raises a TLS event, so events are still
# being raised while the interpreter exits
import threading


def hammer():
    while True:
        try:
            s = socket.create_connection(("127.0.0.1", {port}), timeout=1)
            s.sendall(b"GET / HTTP/1.0 garbage, not a ClientHello " * 4)
            s.close()
        except OSError:
            pass


threading.Thread(target=hammer, daemon=True).start()
deadline = time.monotonic() + 10
while not events and time.monotonic() < deadline:
    time.sleep(0.05)
assert events, "no TLS event was raised"
time.sleep(0.5)
print("CHILD_READY", flush=True)
# exit without stop(): the atexit hook has to clean up
""".format(
    cert=os.path.join(CERTS, "server1.crt"),
    key=os.path.join(CERTS, "server1.key"),
    ca=os.path.join(CERTS, "ca.crt"),
    port=PORT,
)


class ShutdownTlsTestCase(unittest.TestCase):
    def test_exit_with_on_event_and_pending_handshakes(self):
        workdir = tempfile.mkdtemp(prefix="c104-shutdown-tls-")
        try:
            result = subprocess.run(
                [sys.executable, "-c", _CHILD],
                cwd=workdir,
                capture_output=True,
                text=True,
                timeout=CHILD_TIMEOUT_S,
            )
        except subprocess.TimeoutExpired as e:
            self.fail(
                "child did not exit within {0:.0f} s\nstdout:\n{1}\nstderr:\n{2}".format(
                    CHILD_TIMEOUT_S, e.stdout, e.stderr
                )
            )
        finally:
            shutil.rmtree(workdir, ignore_errors=True)

        detail = "returncode={0}\nstdout:\n{1}\nstderr:\n{2}".format(
            result.returncode, result.stdout, result.stderr
        )
        self.assertEqual(result.returncode, 0, detail)
        self.assertIn("CHILD_READY", result.stdout, detail)
        self.assertNotIn("Fatal Python error", result.stderr, detail)


if __name__ == "__main__":
    unittest.main()
