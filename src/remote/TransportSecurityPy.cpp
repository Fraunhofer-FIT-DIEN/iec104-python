/**
 * Copyright 2020-2026 Fraunhofer Institute for Applied Information Technology
 * FIT
 *
 * This file is part of iec104-python.
 * iec104-python is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * iec104-python is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with iec104-python. If not, see <https://www.gnu.org/licenses/>.
 *
 *  See LICENSE file for the complete license text.
 *
 *
 * @file TransportSecurityPy.cpp
 * @brief python bindings of TransportSecurity
 *
 * @package iec104-python
 * @namespace
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "bindings.h"

using namespace pybind11::literals;

void init_transport_security(py::module_ &m) {
  py::class_<Remote::TransportSecurity,
             std::shared_ptr<Remote::TransportSecurity>>(
      m, "TransportSecurity",
      "This class is responsible for configuring transport layer security "
      "(TLS) for both servers and clients. Once an instance is assigned to a "
      "client or server, it becomes read-only and cannot be modified further. "
      "An instance can be shared by several servers or by several clients, but "
      "not by a server and a client (ValueError).")
      .def(
          py::init(&Remote::TransportSecurity::create),
          R"def(__init__(self: c104.TransportSecurity, validate: bool = True, only_known: bool = True) -> None

Create a transport layer configuration

Parameters
----------
validate: bool
    validate the certificate chain of communication partners against the configured CA certificates, including the validity period
only_known: bool
    accept communication only from partners with certificate added to the list of allowed remote certificates

**Warning:** ``validate=False`` together with ``only_known=False`` performs **no peer authentication** at all: any peer
presenting a certificate chain is accepted, which is equivalent to anonymous TLS. Keep at least one of both enabled.

With ``validate=True`` and ``only_known=False`` every device holding a certificate issued by one of the configured CAs is
accepted, so any device certified by the same CA can impersonate the partner. Clients should additionally call
**set_hostname_verification()** to bind the connection to the expected server certificate, or use ``only_known=True``
together with **add_allowed_remote_certificate()**.

Example
-------
>>> tls = c104.TransportSecurity(validate=True, only_known=False)
>>> tls.set_ca_certificate(cert="certs/ca.crt")
>>> tls.set_hostname_verification(hostname="server.example.com")
)def",
          "validate"_a = true, "only_known"_a = true)
      .def(
          "set_certificate", &Remote::TransportSecurity::setCertificate,
          R"def(set_certificate(self: c104.TransportSecurity, cert: str, key: str, passphrase: str = "") -> None

load x509 certificate from file with (optional encrypted) key from file used to encrypt the connection

Parameters
----------
cert: str
    path to certificate file
key: str
    path to certificates private key file
passphrase: str
    password required to decrypt the certificates private key file

Returns
-------
None

Raises
------
ValueError
    config is readonly and cannot be modified further
ValueError
    failed to load the certificate file, the private key file or failed decrypting the private key
ValueError
    a certificate has already been set, or a previous attempt failed after the private key was loaded

The own certificate can be set only once per instance, it cannot be replaced. If loading the certificate fails after
the private key was accepted, the instance becomes unusable: further calls raise and passing it to a client or server
raises a ValueError. Create a new **c104.TransportSecurity** instance in both cases.

Example
-------
>>> tls = c104.TransportSecurity(validate=True, only_known=False)
>>> tls.set_certificate(cert="certs/server.crt", key="certs/server.key")
)def",
          "cert"_a, "key"_a, "passphrase"_a = "")
      .def(
          "set_ca_certificate", &Remote::TransportSecurity::setCACertificate,
          R"def(set_ca_certificate(self: c104.TransportSecurity, cert: str) -> None

load x509 certificate of trusted authority from file

Parameters
----------
cert: str
    path to certificate authorities certificate file

Returns
-------
None

Raises
------
ValueError
    config is readonly and cannot be modified further
ValueError
    failed to load the certificate file

Example
-------
>>> tls = c104.TransportSecurity(validate=True, only_known=False)
>>> tls.set_ca_certificate(cert="certs/ca.crt")
)def",
          "cert"_a)
      .def(
          "set_ciphers", &Remote::TransportSecurity::setCipherSuites,
          R"def(set_ciphers(self: c104.TransportSecurity, ciphers: list[c104.TlsCipher]) -> None

set the list of accepted TLS cipher suites

When configuring minimum and maximum TLS versions together with cipher suites, it's crucial to ensure that the selected cipher suites are **compatible** with the specified TLS versions.

Parameters
----------
ciphers: list[c104.TlsCipher]
    accepted TLS cipher suites

Returns
-------
None

Raises
------
ValueError
    config is readonly and cannot be modified further
ValueError
    list is empty or contains a cipher suite without encryption (``*_WITH_NULL_*``)

Only cipher suites compiled into the bundled mbedtls can be negotiated, others are skipped during the handshake. If none
of the configured suites is available, every handshake fails.

Example
-------
>>> tls = c104.TransportSecurity(validate=True, only_known=False)
>>> tls.set_ciphers(ciphers=[
>>>   c104.TlsCipher.ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,
>>>   c104.TlsCipher.ECDHE_RSA_WITH_AES_128_GCM_SHA256,
>>>   c104.TlsCipher.ECDHE_ECDSA_WITH_AES_256_GCM_SHA384,
>>>   c104.TlsCipher.ECDHE_RSA_WITH_AES_256_GCM_SHA384,
>>>   c104.TlsCipher.ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256,
>>>   c104.TlsCipher.ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
>>>   c104.TlsCipher.DHE_RSA_WITH_AES_128_GCM_SHA256,
>>>   c104.TlsCipher.DHE_RSA_WITH_AES_256_GCM_SHA384,
>>>   c104.TlsCipher.DHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
>>>   c104.TlsCipher.TLS1_3_AES_128_GCM_SHA256,
>>>   c104.TlsCipher.TLS1_3_AES_256_GCM_SHA384,
>>>   c104.TlsCipher.TLS1_3_CHACHA20_POLY1305_SHA256
>>> ])
)def",
          "ciphers"_a)
      .def(
          "set_hostname_verification",
          &Remote::TransportSecurity::setHostnameVerification,
          R"def(set_hostname_verification(self: c104.TransportSecurity, hostname: str | None = None) -> None

set up hostname verification

Configure a hostname to verify the peers certificate by validating the SAN records, or the CN if the certificate has no SAN records (with wildcard support).

Parameters
----------
hostname: str, optional
    The hostname that belongs to the peers certificate. If ``None``, verification is disabled.

Returns
-------
None

Raises
------
ValueError
    config is readonly and cannot be modified further
ValueError
    empty string provided, use ``None`` to disable hostname validation

Example
-------
>>> tls = c104.TransportSecurity(validate=True, only_known=False)
>>> tls.set_hostname_verification(hostname="example.com")
)def",
          "hostname"_a = std::nullopt)
      .def(
          "set_renegotiation_time",
          &Remote::TransportSecurity::setRenegotiationTime,
          R"def(set_renegotiation_time(self: c104.TransportSecurity, interval: datetime.timedelta | None = None) -> None

sets the renegotiation interval

This defines how often the TLS connection should renegotiate. If no interval is
specified (None), it disables automatic, locally initiated renegotiation.
Per default no automatic renegotiation is performed.

**Note:** this setting only controls the periodic renegotiation initiated by this side. Renegotiation requested by the
peer is still accepted by the underlying TLS library (lib60870 offers no option to refuse it), including peers that do not
support secure renegotiation (RFC 5746). TLS 1.3 connections are not affected, TLS 1.3 has no renegotiation.

Parameters
----------
interval: datetime.timedelta, optional
    The interval as a ``datetime.timedelta`` object. If ``None``, automatic renegotiation is disabled.

Returns
-------
None

Raises
------
ValueError
    config is readonly and cannot be modified further
ValueError
    interval is not between 5 minutes and 1 day

Example
-------
>>> tls = c104.TransportSecurity(validate=True, only_known=False)
>>> tls.set_renegotiation_time(interval=datetime.timedelta(minutes=30))
)def",
          "interval"_a = std::nullopt)
      .def(
          "set_resumption_interval",
          &Remote::TransportSecurity::setResumptionInterval,
          R"def(set_resumption_interval(self: c104.TransportSecurity, interval: datetime.timedelta | None = None) -> None

sets the session resumption interval for the TLS configuration.

This interval determines the frequency at which session resumption can occur,
allowing faster reconnections. If no interval is specified (None), session
resumption will be disabled.
Per default session resumption is set to 6 hours.

Parameters
----------
interval: datetime.timedelta, optional
    The interval as a ``datetime.timedelta`` object. If ``None``, session resumption is disabled.

Returns
-------
None

Raises
------
ValueError
    config is readonly and cannot be modified further
ValueError
    interval is not between 5 minutes and 7 days

Example
-------
>>> tls = c104.TransportSecurity(validate=True, only_known=False)
>>> tls.set_resumption_interval(interval=datetime.timedelta(hours=6))
)def",
          "interval"_a = std::nullopt)
      .def(
          "add_allowed_remote_certificate",
          &Remote::TransportSecurity::addAllowedRemoteCertificate,
          R"def(add_allowed_remote_certificate(self: c104.TransportSecurity, cert: str) -> None

add a trusted communication partners x509 certificate from file

Parameters
----------
cert: str
    path to trusted communication partners certificate file

Returns
-------
None

Raises
------
ValueError
    config is readonly and cannot be modified further
ValueError
    failed to load the certificate file

Example
-------
>>> tls = c104.TransportSecurity(validate=True, only_known=False)
>>> tls.add_allowed_remote_certificate(cert="certs/client2.crt")
)def",
          "cert"_a)
      .def(
          "set_version",
          // validate the integer before a TLSConfigVersion exists: a
          // c104.TlsVersion may hold any integer (SEC-27)
          [](Remote::TransportSecurity &self, const py::handle &min,
             const py::handle &max) {
            const auto version = [](const py::handle &value) {
              const auto tlsVersion =
                  py::module_::import("c104").attr("TlsVersion");
              if (!py::isinstance(value, tlsVersion)) {
                throw py::type_error("expected c104.TlsVersion");
              }
              return Remote::TransportSecurity::versionFromInt(
                  value.attr("value").cast<long long>());
            };
            self.setVersion(version(min), version(max));
          },
          R"def(set_version(self: c104.TransportSecurity, min: c104.TlsVersion = c104.TlsVersion.NOT_SELECTED, max: c104.TlsVersion = c104.TlsVersion.NOT_SELECTED) -> None

sets the supported min and/or max TLS version

When configuring minimum and maximum TLS versions together with cipher suites, it's crucial to ensure that the selected cipher suites are **compatible** with the specified TLS versions.

Parameters
----------
min: c104.TlsVersion
    minimum required TLS version for communication, ``NOT_SELECTED`` keeps the TLS 1.2 floor
max: c104.TlsVersion
    maximum allowed TLS version for communication, ``NOT_SELECTED`` means no upper limit

Returns
-------
None

Raises
------
ValueError
    config is readonly and cannot be modified further
ValueError
    a version below TLS 1.2 is requested (not supported by the bundled mbedtls) or max is lower than min

Example
-------
>>> tls = c104.TransportSecurity(validate=True, only_known=False)
>>> tls.set_version(min=c104.TlsVersion.TLS_1_2, max=c104.TlsVersion.TLS_1_3)
)def",
          "min"_a = TLS_VERSION_NOT_SELECTED,
          "max"_a = TLS_VERSION_NOT_SELECTED)
      .def(
          "on_event", &Remote::TransportSecurity::setOnEventCallback,
          R"def(on_event(self: c104.TransportSecurity, callable: collections.abc.Callable[[c104.TransportSecurity, c104.TlsEventLevel, int, str, str], None]) -> None

set python callback that will be executed on TLS security events

TLS security events are reported for failed handshakes (e.g. certificate not trusted, expired or revoked, common name
mismatch, no shared cipher), insecure TLS versions, and session establishment, renegotiation and resumption.
The callback only reports events, it cannot change the decision taken by the TLS layer. Unlike the other settings,
the callback can also be set or changed after the configuration has been passed to a client or server.
The callback runs on a thread of its own, shortly after the event, and events arrive in the order they were raised.
The TLS layer raises them while it holds internal locks, so the callback is not called from there: it may send without waiting and disconnect.

Parameters
----------
callable: collections.abc.Callable[[c104.TransportSecurity, c104.TlsEventLevel, int, str, str], None]
    callback function reference, or None to remove the callback

Returns
-------
None

Raises
------
ValueError
    callable signature does not match exactly

**Callable signature**

Callable Parameters
-------------------
tls: c104.TransportSecurity
    transport security instance
level: c104.TlsEventLevel
    severity of the event
code: int
    lib60870 TLS event code (TLS_EVENT_CODE_* in lib60870's tls_config.h), e.g. 14 for certificate not trusted
message: str
    human-readable description of the event
peer: str
    address of the remote peer, or an empty string if unknown

Callable Returns
----------------
None

If the callable raises an exception, the exception is passed to **sys.unraisablehook** with the callable as object and
the callable stays registered.

The callable runs on an internal thread and must not wait: **Server.stop()**, **Client.stop()** and every call that waits for a
response of the remote side raise a **RuntimeError** in a callable; call them from another thread instead.
**Connection.connect()**, **Connection.disconnect()**, **Client.disconnect_all()**, **Client.reconnect_all()** and
**Client.remove_connection()** may be called: closing the connection the callable runs for is completed on a separate
thread after the call returned.

Dropping the last reference to the **c104.TransportSecurity** instance, the **c104.Server**, the **c104.Client** or a
**c104.Connection** from within the callable is safe. The TLS layer reports events from its handshake and connection
threads, which the library cannot attribute to a single owner, so the handler holds a wildcard thread-owner marker: the
teardown is deferred to a neutral thread and the TLS configuration stays alive until the native teardown completed. The
callable also stays registered and can be invoked again for later events of the same configuration.

Example
-------
>>> def tls_on_event(tls: c104.TransportSecurity, level: c104.TlsEventLevel, code: int, message: str, peer: str) -> None:
>>>     print("TLS {0} ({1}) from {2}: {3}".format(level, code, peer, message))
>>>
>>> tls = c104.TransportSecurity(validate=True, only_known=False)
>>> tls.on_event(callable=tls_on_event)
)def",
          "callable"_a)
      .def("__repr__", &Remote::TransportSecurity::toString);
}
