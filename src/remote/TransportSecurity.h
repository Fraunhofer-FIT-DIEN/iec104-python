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
 * @file TransportSecurity.h
 * @brief manage transport layer security for 60870-5-104 communication
 *
 * @package iec104-python
 * @namespace Remote
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#ifndef C104_REMOTE_TRANSPORTSECURITY_H
#define C104_REMOTE_TRANSPORTSECURITY_H

#include "module/Callback.h"
#include "tls_config.h"
#include "types.h"
#include <chrono>

namespace Remote {
/**
 * @class TransportSecurity
 * @brief Manages the configuration and enforcement of TLS security settings for
 * secure communication.
 *
 * This class provides functionalities for managing certificates, configuring
 * TLS settings, enforcing secure communication protocols, and handling
 * TLS-related events. It is designed to ensure secure transport protocols are
 * adhered to, supporting features like cipher suite customization, session
 * renegotiation intervals, and restricting communication to trusted parties.
 */
class TransportSecurity
    : public std::enable_shared_from_this<TransportSecurity> {
public:
  /// @brief role of the Server or Client that uses a configuration
  enum class Role { SERVER, CLIENT };

  // noncopyable
  TransportSecurity(const TransportSecurity &) = delete;
  TransportSecurity &operator=(const TransportSecurity &) = delete;

  /**
   * @brief Creates a new instance of the TransportSecurity object with the
   * specified configuration.
   * @param validate Whether to enable validation for the TransportSecurity
   * instance. Default is true.
   * @param only_known Whether to restrict communication to only known and
   * trusted certificates. Default is true.
   * @return A shared pointer to the newly created TransportSecurity instance.
   */
  [[nodiscard]] static std::shared_ptr<TransportSecurity>
  create(bool validate = true, bool only_known = true) {
    // Not using std::make_shared because the constructor is private.
    return std::shared_ptr<TransportSecurity>(
        new TransportSecurity(validate, only_known));
  }

  /**
   * @brief Destructor for the TransportSecurity class.
   *
   * Clean up the TLS configuration structures. A Server or Client that still
   * references this instance keeps the TLS configuration alive until its
   * native teardown completed, so lib60870 never dispatches an event into a
   * destroyed configuration.
   */
  ~TransportSecurity();

  /**
   * @brief Handles TLS-related events during the TransportSecurity lifetime.
   *
   * lib60870 calls this handler directly on the handshake or connection thread,
   * which carries no callback key of its own. The handler therefore declares a
   * wildcard thread-owner marker (see Module::ScopedThreadOwner) before it
   * resolves the instance: a python on_event callback may drop the last Server,
   * Client, Connection or TransportSecurity reference, and that teardown must
   * be deferred to a neutral thread instead of running on this call stack.
   *
   * @param parameter A pointer to user-defined data or context associated with
   * the event.
   * @param eventLevel The severity level of the TLS event.
   * @param eventCode A code representing the specific type of TLS event.
   * @param msg A descriptive message providing details about the event.
   * @param con The associated TLS connection instance for the event.
   */
  static void eventHandler(void *parameter, TLSEventLevel eventLevel,
                           int eventCode, const char *msg, TLSConnection con);

  /**
   * @brief wait until every queued TLS event was delivered to its callback
   *
   * on_event callbacks run on a worker thread, not on the lib60870 thread
   * that raised the event.
   *
   * @param timeout how long to wait
   * @return true if no event is pending or running anymore
   */
  static bool flushEvents(std::chrono::milliseconds timeout);

  /**
   * @brief part of the shutdown of the module: wait until the worker thread
   * of the events is idle, so that it does not ask for the GIL while the
   * interpreter is finalized. Call after Module::beginShutdown() and after
   * clients and servers are stopped.
   */
  static void flushEventsForShutdown();

  /**
   * @brief load x509 certificate from file with (optional encrypted) key from
   * file used to encrypt the connection
   *
   * lib60870 cannot clear an already loaded own certificate or key, so this
   * can succeed only once per instance. If loading fails after the key was
   * accepted, the instance is unusable: further calls and get() throw.
   *
   * @param cert path to certificate file
   * @param key path to certificate private key file
   * @param passphrase passphrase to decrypt the certificate private key
   * @throws std::invalid_argument if a certificate is already configured, a
   * previous attempt failed, or loading the certificate, the key or
   * decrypting the key fails
   */
  void setCertificate(const std::string &cert, const std::string &key,
                      const std::string &passphrase = "");

  /**
   * @brief load x509 certificate of trusted authority from file
   * @param cert path to certificate file
   * @throws std::invalid_argument if loading the certificate fails
   */
  void setCACertificate(const std::string &cert);

  /**
   * @brief Set the list of allowed TLS cipher suites for communication.
   * @param ciphers A vector of TLSCipherSuite representing the allowed cipher
   * suites.
   * @throws std::invalid_argument if the configuration has already been
   * finalized or if the provided cipher list is empty.
   */
  void setCipherSuites(const std::vector<TLSCipherSuite> &ciphers);

  /**
   * @brief Set the interval for automatic TLS session renegotiation.
   * @param interval The desired renegotiation interval in milliseconds. If no
   * value is provided, automatic renegotiation is disabled by default.
   * @throws std::invalid_argument if the configuration has already been passed
   * to a client or server and can no longer be modified.
   */
  void setRenegotiationTime(
      const std::optional<std::chrono::milliseconds> &interval);

  /**
   * @brief Set the interval for session resumption in TLS configuration.
   * @param interval The desired session resumption interval in seconds. If no
   * value is provided, session resumption is disabled.
   * @throws std::invalid_argument if the configuration has already been
   * finalized or made read-only.
   */
  void
  setResumptionInterval(const std::optional<std::chrono::seconds> &interval);

  /**
   * @brief add a trusted communication partners x509 certificate from file
   * @param cert path to certificate file
   * @throws std::invalid_argument if loading the certificate fails
   */
  void addAllowedRemoteCertificate(const std::string &cert);

  /**
   * @brief configure hostname verification
   * @param hostname set the hostname that must match the peers certificate or
   * NULL to disable verification
   * @throws std::invalid_argument if loading the certificate fails
   */
  void setHostnameVerification(std::optional<std::string> hostname);

  /**
   * @brief set the supported min and/or max TLS version
   * @param min minimum required TLS version for communication
   * @param max maximum allowed TLS version for communication
   */
  void setVersion(TLSConfigVersion min = TLS_VERSION_NOT_SELECTED,
                  TLSConfigVersion max = TLS_VERSION_NOT_SELECTED);

  /**
   * @brief convert an integer (python c104.TlsVersion) into a TLS version
   * @throws std::invalid_argument if value is no TLSConfigVersion member
   */
  static TLSConfigVersion versionFromInt(long long value);

  /**
   * @brief set python callback that is executed on TLS security events
   * @param callable python callback or None to unset
   * @throws std::invalid_argument if the callable signature does not match
   */
  void setOnEventCallback(py::object &callable);

  /**
   * @brief Retrieves the current TLS configuration for use by client and server
   * instances.
   *
   * Invoking this method transitions the associated TransportSecurity object to
   * a readonly state. This transition is required because the client and server
   * will invoke setupComplete, after which modifications are no longer allowed.
   *
   * The first caller binds the configuration to its role: lib60870 switches a
   * configuration to client mode when a client connection is created
   * (TLSConfiguration_setClientMode), so one instance can never serve a
   * Server and a Client. Several users of the same role may share an
   * instance.
   *
   * @param role the role of the caller
   * @return The current TLSConfiguration object containing the TLS security
   * settings.
   * @throws std::invalid_argument if loading the own certificate failed
   * partway, the configuration would otherwise run with a broken identity,
   * or if the configuration is already used for the other role
   */
  TLSConfiguration get(Role role);

  /**
   * @brief test if a cipher suite offers no encryption (*_WITH_NULL_*)
   * @param cipher cipher suite to test
   * @return true if the suite transmits plaintext
   */
  static bool isNullCipherSuite(TLSCipherSuite cipher);

  /**
   * @brief test if a value is a declared TLSCipherSuite member (pybind11
   * enums accept any integer, 0 terminates lib60870's cipher list)
   * @param cipher cipher suite to test
   * @return true if the value is a known cipher suite
   */
  static bool isKnownCipherSuite(TLSCipherSuite cipher);

private:
  /**
   * @brief Constructs a TransportSecurity instance with specified validation
   * and certificate policies.
   *
   * Initializes the configuration for TLS settings, setting up event handlers
   * and defining certificate chain and time validation preferences. It also
   * configures whether to restrict communication strictly to known
   * certificates.
   *
   * @param validate A boolean value indicating whether certificate chain and
   * time validation should be enforced.
   * @param only_known A boolean value specifying whether only known
   * certificates should be allowed for secure communication.
   * @return An instance of TransportSecurity configured with the specified
   * security policies.
   */
  TransportSecurity(bool validate, bool only_known);

  /// @brief actual configuration structure
  TLSConfiguration config{nullptr};

  /// @brief toggle, if this config can still be modified or not
  std::atomic_bool readonly{false};

  /// @brief role bound by the first get(), guarded by config_mutex
  std::optional<Role> boundRole;

  /// @brief progress of the one-shot own certificate + key load
  enum class OwnCertificateState { NONE, LOADED, FAILED };

  /// @brief own certificate state, guarded by config_mutex
  OwnCertificateState ownCertificateState{OwnCertificateState::NONE};

  /// @brief serializes all setters against each other and against get(), so
  /// the readonly check and the modification of config are atomic
  std::mutex config_mutex;

  /**
   * @brief throw if the configuration is readonly, caller holds config_mutex
   * @throws std::invalid_argument if get() was already called
   */
  void assertWritable() const;

  /// @brief python callback for TLS security events
  Module::Callback<void> py_onEvent{
      "TransportSecurity.on_event",
      "(tls: c104.TransportSecurity, level: c104.TlsEventLevel, code: int, "
      "message: str, peer: str) -> None"};

public:
  /**
   * @brief Converts the TransportSecurity object to its string representation.
   *
   * This method generates a string containing the memory address of the
   * TransportSecurity object. Useful for debugging and logging purposes.
   *
   * @return A string describing the TransportSecurity object, including its
   * memory address.
   */
  std::string toString() const {
    std::ostringstream oss;
    oss << "<c104.TransportSecurity at " << std::hex << std::showbase
        << reinterpret_cast<std::uintptr_t>(this) << ">";
    return oss.str();
  };
};
} // namespace Remote

#endif // C104_REMOTE_TRANSPORTSECURITY_H
