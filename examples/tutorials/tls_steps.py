"""TLS: from an encrypted connection to a list of known partners.

Step 1: encrypt, both sides show a certificate of the same authority
Step 2: the client checks the name of the server; TLS events tell why a handshake failed
Step 3: only known partners
Step 4: TLS version and cipher suites

The certificates are created by bin/gen-certs.sh in tests/certs (see the tutorial page).
"""

import threading
import time
from pathlib import Path

import c104

PORT = 2404
CERTS = Path(__file__).resolve().parent.parent.parent / "tests" / "certs"


def path(name: str) -> str:
    file = CERTS / name
    if not file.exists():
        raise FileNotFoundError("{0} is missing, create the certificates with bin/gen-certs.sh".format(file))
    return str(file)


# --- step 1 ------------------------------------------------------------------------------------------------------


def step_1_server() -> c104.TransportSecurity:
    # validate: the certificate of the partner must be issued by the authority below and must not be expired
    tls = c104.TransportSecurity(validate=True, only_known=False)
    # who am I: the own certificate and its private key
    tls.set_certificate(cert=path("server1.crt"), key=path("server1.key"))
    # whom do I trust: the certificate of the authority that issued the certificates of the partners
    tls.set_ca_certificate(cert=path("ca.crt"))
    return tls


def step_1_client(name: str = "client1") -> c104.TransportSecurity:
    tls = c104.TransportSecurity(validate=True, only_known=False)
    tls.set_certificate(cert=path(name + ".crt"), key=path(name + ".key"))
    tls.set_ca_certificate(cert=path("ca.crt"))
    return tls


# --- step 2 ------------------------------------------------------------------------------------------------------


def step_2_client(hostname: str) -> c104.TransportSecurity:
    tls = step_1_client()
    # the certificate of the server must carry this name: a subject alternative name, or the common name without any
    tls.set_hostname_verification(hostname=hostname)
    return tls


class Events:
    """collects the TLS incidents of one side"""

    def __init__(self, side: str):
        self.side = side
        self.lock = threading.Lock()
        self.incidents = []

    def on_event(
        self, tls: c104.TransportSecurity, level: c104.TlsEventLevel, code: int, message: str, peer: str
    ) -> None:
        """called in a thread of c104 for every TLS event of this configuration"""
        if level != c104.TlsEventLevel.INCIDENT:
            return
        with self.lock:
            # a client tries again every second: keep every incident once
            if (code, message) not in self.incidents:
                self.incidents.append((code, message))

    def print(self) -> None:
        with self.lock:
            for code, message in sorted(self.incidents):
                print("{0}  TLS event {1}: {2}".format(self.side, code, message))


# --- step 3 ------------------------------------------------------------------------------------------------------


def step_3_server() -> c104.TransportSecurity:
    # only_known: the certificate of the partner must be in the list below
    tls = c104.TransportSecurity(validate=True, only_known=True)
    tls.set_certificate(cert=path("server1.crt"), key=path("server1.key"))
    tls.set_ca_certificate(cert=path("ca.crt"))
    tls.add_allowed_remote_certificate(cert=path("client1.crt"))
    return tls


def step_3_client(name: str) -> c104.TransportSecurity:
    tls = c104.TransportSecurity(validate=True, only_known=True)
    tls.set_certificate(cert=path(name + ".crt"), key=path(name + ".key"))
    tls.set_ca_certificate(cert=path("ca.crt"))
    tls.add_allowed_remote_certificate(cert=path("server1.crt"))
    return tls


# --- step 4 ------------------------------------------------------------------------------------------------------


def step_4_harden(tls: c104.TransportSecurity) -> c104.TransportSecurity:
    tls.set_version(min=c104.TlsVersion.TLS_1_3, max=c104.TlsVersion.TLS_1_3)
    tls.set_ciphers(
        ciphers=[
            c104.TlsCipher.TLS1_3_AES_256_GCM_SHA384,
            c104.TlsCipher.TLS1_3_CHACHA20_POLY1305_SHA256,
        ]
    )
    return tls


def step_4_old_client() -> c104.TransportSecurity:
    tls = step_3_client("client1")
    tls.set_version(max=c104.TlsVersion.TLS_1_2)
    return tls


# --- one attempt: a server, a client, and what the client gets ----------------------------------------------------


def attempt(title: str, server_tls: c104.TransportSecurity, client_tls, timeout_s: float = 3.0) -> bool:
    """start a server and a client with the two configurations and report whether the client got a value"""
    server_events, client_events = Events("SV"), Events("CL")
    server_tls.on_event(callable=server_events.on_event)
    if client_tls is not None:
        client_tls.on_event(callable=client_events.on_event)

    server = c104.Server(ip="127.0.0.1", port=PORT, transport_security=server_tls)
    server.add_station(common_address=47).add_point(io_address=100, info=c104.ShortInfo(230.5))
    client = c104.Client(transport_security=client_tls)
    connection = client.add_connection(ip="127.0.0.1", port=PORT, init=c104.Init.NONE)
    voltage = connection.add_station(common_address=47).add_point(io_address=100, info=c104.ShortInfo(0.0))

    server.start()
    client.start()
    try:
        deadline = time.monotonic() + timeout_s
        while connection.state != c104.ConnectionState.OPEN and time.monotonic() < deadline:
            time.sleep(0.05)
        connected = connection.state == c104.ConnectionState.OPEN and voltage.read()
    finally:
        client.stop()
        server.stop()
    if connected:
        print("{0}: connected, voltage {1} V".format(title, voltage.value))
    else:
        print("{0}: NO CONNECTION".format(title))
    server_events.print()
    client_events.print()
    return connected


def main():
    print("--- step 1: encrypted, both sides with a certificate of the same authority")
    attempt("client 1", step_1_server(), step_1_client())
    attempt("a client without TLS", step_1_server(), None)

    print("--- step 2: the client checks the name of the server")
    attempt("expected name 'Local Test Server 1'", step_1_server(), step_2_client("Local Test Server 1"))
    attempt("expected name 'rtu7.example.com'", step_1_server(), step_2_client("rtu7.example.com"))

    print("--- step 3: only known partners")
    attempt("client 1", step_3_server(), step_3_client("client1"))
    attempt("client 2", step_3_server(), step_3_client("client2"))

    print("--- step 4: TLS 1.3 only")
    attempt("client with TLS 1.3", step_4_harden(step_3_server()), step_4_harden(step_3_client("client1")))
    attempt("client with TLS 1.2 at most", step_4_harden(step_3_server()), step_4_old_client())


if __name__ == "__main__":
    main()
