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
 * @file TransportSecurity.cpp
 * @brief manage transport layer security for 60870-5-104 communication
 *
 * @package iec104-python
 * @namespace Remote
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "TransportSecurity.h"

#include "Helper.h"
#include "module/ThreadOwner.h"

#include "module/Shutdown.h"

#include <condition_variable>
#include <deque>
#include <functional>
#include <thread>

using namespace Remote;

namespace {

/**
 * @brief calls TransportSecurity.on_event on a thread of its own
 *
 * lib60870 raises TLS events inside the handshake (server: on the thread that
 * accepts connections, with the lock of the open connections held; client:
 * with the state lock of the connection held) and inside a write (state lock
 * held). Python code that sends or closes from there would wait for a lock
 * its own thread holds, and a slow handler would stall the handshake of every
 * client. The events are queued and delivered from one worker thread, in the
 * order they were raised.
 */
class EventDispatcher {
public:
  void post(std::function<void()> event) {
    {
      std::lock_guard<std::mutex> const lock(mutex);
      if (queue.size() >= MAX_PENDING) {
        // a handler that does not return must not grow the queue forever
        ++dropped;
        return;
      }
      queue.push_back(std::move(event));
      if (!started) {
        started = true;
        std::thread([this]() { run(); }).detach();
      }
    }
    wake.notify_one();
  }

  bool flush(const std::chrono::milliseconds timeout) {
    std::unique_lock<std::mutex> lock(mutex);
    return idle.wait_for(lock, timeout,
                         [this]() { return queue.empty() && !busy; });
  }

private:
  static constexpr std::size_t MAX_PENDING = 1024;

  void run() {
    std::unique_lock<std::mutex> lock(mutex);
    for (;;) {
      wake.wait(lock, [this]() { return !queue.empty(); });
      auto event = std::move(queue.front());
      queue.pop_front();
      busy = true;
      lock.unlock();
      try {
        event();
      } catch (const std::exception &) {
        // the callback wrapper reports python errors itself. No catch-all:
        // python ends a thread that asks for the GIL during finalization by a
        // forced unwind, which must pass
      }
      // may drop the last reference of a TransportSecurity: not under the lock
      event = nullptr;
      lock.lock();
      busy = false;
      if (queue.empty()) {
        idle.notify_all();
      }
    }
  }

  std::mutex mutex;
  std::condition_variable wake;
  std::condition_variable idle;
  std::deque<std::function<void()>> queue;
  std::size_t dropped{0};
  bool started{false};
  bool busy{false};
};

EventDispatcher &eventDispatcher() {
  // never destroyed: the worker thread is detached and outlives static
  // destruction
  static auto *const instance = new EventDispatcher();
  return *instance;
}

} // namespace

bool TransportSecurity::flushEvents(const std::chrono::milliseconds timeout) {
  // the worker needs the GIL for the callback
  Module::ScopedGilRelease const scoped("TransportSecurity.flushEvents");
  return eventDispatcher().flush(timeout);
}

void TransportSecurity::flushEventsForShutdown() {
  // Module::beginShutdown() was called: queued events are dropped, only a
  // handler that already runs is waited for, so that the worker thread does
  // not ask for the GIL of an interpreter that is being finalized
  flushEvents(std::chrono::seconds(5));
}

static void debug_handler(void *ctx, int level, const char *file, int line,
                          const char *str) {
  fprintf(stderr, "[c104.TransportSecurity] TLS(%d): %s", level, str);
}

bool TransportSecurity::isNullCipherSuite(const TLSCipherSuite cipher) {
  switch (cipher) {
  case TLSCipherSuite::RSA_WITH_NULL_MD5:
  case TLSCipherSuite::RSA_WITH_NULL_SHA:
  case TLSCipherSuite::PSK_WITH_NULL_SHA:
  case TLSCipherSuite::DHE_PSK_WITH_NULL_SHA:
  case TLSCipherSuite::RSA_PSK_WITH_NULL_SHA:
  case TLSCipherSuite::RSA_WITH_NULL_SHA256:
  case TLSCipherSuite::PSK_WITH_NULL_SHA256:
  case TLSCipherSuite::PSK_WITH_NULL_SHA384:
  case TLSCipherSuite::DHE_PSK_WITH_NULL_SHA256:
  case TLSCipherSuite::DHE_PSK_WITH_NULL_SHA384:
  case TLSCipherSuite::RSA_PSK_WITH_NULL_SHA256:
  case TLSCipherSuite::RSA_PSK_WITH_NULL_SHA384:
  case TLSCipherSuite::ECDH_ECDSA_WITH_NULL_SHA:
  case TLSCipherSuite::ECDHE_ECDSA_WITH_NULL_SHA:
  case TLSCipherSuite::ECDH_RSA_WITH_NULL_SHA:
  case TLSCipherSuite::ECDHE_RSA_WITH_NULL_SHA:
  case TLSCipherSuite::ECDHE_PSK_WITH_NULL_SHA:
  case TLSCipherSuite::ECDHE_PSK_WITH_NULL_SHA256:
  case TLSCipherSuite::ECDHE_PSK_WITH_NULL_SHA384:
    return true;
  default:
    return false;
  }
}

bool TransportSecurity::isKnownCipherSuite(const TLSCipherSuite cipher) {
  return TLSCipherSuite_toString(cipher) != "UNKNOWN";
}

void TransportSecurity::eventHandler(void *parameter, TLSEventLevel eventLevel,
                                     int eventCode, const char *msg,
                                     TLSConnection con) {
  // lib60870 raises TLS events directly on the handshake or connection thread,
  // so the caller carries no callback key to mark. Declare a wildcard marker
  // before the shared_ptr is resolved: this thread can never name the object a
  // python callback may drop the last reference of, and it must not tear that
  // object down while the handler, the resolved shared_ptr and the lib60870
  // call stack are still using it.
  Module::ScopedThreadOwner const owner(Module::ScopedThreadOwner::ANY);

  std::shared_ptr<TransportSecurity> instance{};
  try {
    instance = static_cast<TransportSecurity *>(parameter)->shared_from_this();
  } catch (const std::bad_weak_ptr &e) {
    if (DEBUG_ANY(Debug::Server | Debug::Client)) {
      std::cout << "[c104.TransportSecurity] failed to handle event: instance "
                   "already removed"
                << std::endl;
    }
    return;
  }

  char peerAddrBuf[60] = {0};
  const char *peerAddr = nullptr;
  const char *tlsVersion = "unknown";

  if (con) {
    peerAddr = TLSConnection_getPeerAddress(con, peerAddrBuf);
    tlsVersion = TLSConfigVersion_toString(TLSConnection_getTLSVersion(con));
  }
  if (!peerAddr) {
    peerAddr = "";
  }
  if (!msg) {
    msg = "";
  }

  if (DEBUG_ANY(Debug::Server | Debug::Client)) {
    printf("[c104.TransportSecurity] %s (t: %i, c: %i, version: %s remote-ip: "
           "%s)\n",
           msg, eventLevel, eventCode, tlsVersion, peerAddr);
  }

  // no python once the shutdown began: PyGILState_Ensure() would block this
  // lib60870 thread forever during finalization while the interpreter (or a
  // destructor) joins it
  if (Module::isShuttingDown()) {
    return;
  }

  if (instance->py_onEvent.is_set()) {
    // not on this thread: lib60870 holds a lock here, see EventDispatcher
    eventDispatcher().post([instance, eventLevel, eventCode,
                            message = std::string(msg),
                            peer = std::string(peerAddr)]() {
      if (Module::isShuttingDown() || !instance->py_onEvent.is_set()) {
        return;
      }
      DEBUG_PRINT(Debug::Callback, "CALLBACK TransportSecurity.on_event");
      Module::ScopedGilAcquire const scoped("TransportSecurity.on_event");
      // a raising handler is reported via sys.unraisablehook and stays
      // registered; the TLS decision itself is made by lib60870 and unaffected
      instance->py_onEvent.call(instance, eventLevel, eventCode, message, peer);
    });
  }
}

void TransportSecurity::setOnEventCallback(py::object &callable) {
  py_onEvent.reset(callable);
}

TransportSecurity::TransportSecurity(const bool validate,
                                     const bool only_known) {
  config = TLSConfiguration_create();
  if (!config) {
    throw std::runtime_error("Failed to create TLS configuration");
  }
  TLSConfiguration_setEventHandler(config, &TransportSecurity::eventHandler,
                                   this);
  TLSConfiguration_setChainValidation(config, validate);
  TLSConfiguration_setTimeValidation(config, validate);
  TLSConfiguration_setAllowOnlyKnownCertificates(config, only_known);

  if (DEBUG_ANY(Debug::Server | Debug::Client)) {
    std::cout << "[c104.TransportSecurity] Created" << std::endl;
  }
}

TransportSecurity::~TransportSecurity() {
  TLSConfiguration_destroy(config);

  if (DEBUG_ANY(Debug::Server | Debug::Client)) {
    std::cout << "[c104.TransportSecurity] Removed" << std::endl;
  }
}

void TransportSecurity::assertWritable() const {
  // caller holds config_mutex, so no setter can run concurrently with get()
  if (readonly.load()) {
    throw std::invalid_argument(
        "The configuration has already been passed to a client or server and "
        "can no longer be modified.");
  }
}

void TransportSecurity::setCertificate(const std::string &cert,
                                       const std::string &key,
                                       const std::string &passphrase) {
  std::lock_guard<std::mutex> const lock(config_mutex);
  assertWritable();
  if (cert.empty()) {
    throw std::invalid_argument("Missing value for cert argument");
  }
  if (!file_exists(cert)) {
    throw std::invalid_argument(
        "Provided certificate filepath does not exist: " + cert);
  }
  if (key.empty()) {
    throw std::invalid_argument("Missing value for key argument");
  }
  if (!file_exists(key)) {
    throw std::invalid_argument("Provided key filepath does not exist: " + key);
  }

  // lib60870 offers no way to clear the own certificate chain or key: a second
  // key load is rejected by mbedtls and a second certificate load would be
  // appended to the chain, so the own identity can be configured only once
  if (ownCertificateState == OwnCertificateState::LOADED) {
    throw std::invalid_argument(
        "The own certificate has already been set and cannot be replaced, "
        "create a new TransportSecurity instance instead.");
  }
  if (ownCertificateState == OwnCertificateState::FAILED) {
    throw std::invalid_argument(
        "A previous attempt to load the own certificate failed and left the "
        "configuration in an unusable state, create a new TransportSecurity "
        "instance instead.");
  }

  // a failed key load leaves the key context empty (mbedtls frees it), so the
  // call can be retried
  if (!TLSConfiguration_setOwnKeyFromFile(
          config, key.c_str(),
          passphrase.empty() ? nullptr : passphrase.c_str())) {
    throw std::invalid_argument(
        passphrase.empty()
            ? "Failed to load the private key file (invalid key file or "
              "passphrase required to decrypt the key): " +
                  key
            : "Failed to load the private key file (invalid key file or "
              "invalid passphrase to decrypt the key): " +
                  key);
  }

  // the key is set now and cannot be unset again: any failure from here on
  // poisons the instance, so it is never used with a half-loaded identity
  if (!TLSConfiguration_setOwnCertificateFromFile(config, cert.c_str())) {
    ownCertificateState = OwnCertificateState::FAILED;
    throw std::invalid_argument("Failed to load the certificate file: " + cert);
  }
  ownCertificateState = OwnCertificateState::LOADED;
}

void TransportSecurity::setCACertificate(const std::string &cert) {
  std::lock_guard<std::mutex> const lock(config_mutex);
  assertWritable();
  if (cert.empty()) {
    throw std::invalid_argument("Missing value for cert argument");
  }
  if (!file_exists(cert)) {
    throw std::invalid_argument(
        "Provided certificate filepath does not exist: " + cert);
  }
  // note: certificates parsed before a broken one in a PEM bundle stay loaded
  if (!TLSConfiguration_addCACertificateFromFile(config, cert.c_str())) {
    throw std::invalid_argument("Failed to load the CA certificate file: " +
                                cert);
  }
}

void TransportSecurity::setCipherSuites(
    const std::vector<TLSCipherSuite> &ciphers) {
  std::lock_guard<std::mutex> const lock(config_mutex);
  assertWritable();
  if (ciphers.empty()) {
    throw std::invalid_argument("Missing value for allowed ciphers");
  }
  // validate the complete list before touching the configuration
  for (const auto &cipher : ciphers) {
    if (!isKnownCipherSuite(cipher)) {
      // 0 would terminate lib60870's list and silently drop later suites
      throw std::invalid_argument("Unknown cipher suite " +
                                  std::to_string(static_cast<int>(cipher)) +
                                  ", use a member of c104.TlsCipher");
    }
    if (isNullCipherSuite(cipher)) {
      throw std::invalid_argument(
          "Cipher suites without encryption (*_WITH_NULL_*) are not allowed");
    }
  }

  TLSConfiguration_clearCipherSuiteList(config);

  for (const auto &cipher : ciphers) {
    TLSConfiguration_addCipherSuite(config, static_cast<int>(cipher));
  }
}

void TransportSecurity::setRenegotiationTime(
    const std::optional<std::chrono::milliseconds> &interval) {
  std::lock_guard<std::mutex> const lock(config_mutex);
  assertWritable();
  if (interval.has_value()) {
    if (interval.value() < std::chrono::minutes(5) ||
        interval.value() > std::chrono::hours(24)) {
      throw std::invalid_argument(
          "The value must be between 5 minutes and 1 day.");
    }
    TLSConfiguration_setRenegotiationTime(config, interval.value().count());
  } else {
    // default: no automatic renegotiation (-1)
    TLSConfiguration_setRenegotiationTime(config, -1);
  }
}

void TransportSecurity::setResumptionInterval(
    const std::optional<std::chrono::seconds> &interval) {
  std::lock_guard<std::mutex> const lock(config_mutex);
  assertWritable();
  if (interval.has_value()) {
    if (interval.value() < std::chrono::minutes(5) ||
        interval.value() > std::chrono::hours(168)) {
      throw std::invalid_argument(
          "The value must be between 5 minutes and 7 days.");
    }
    // default: 6 hours
    TLSConfiguration_enableSessionResumption(config, true);
    TLSConfiguration_setSessionResumptionInterval(config,
                                                  interval.value().count());
  } else {
    TLSConfiguration_enableSessionResumption(config, false);
  }
}

void TransportSecurity::addAllowedRemoteCertificate(const std::string &cert) {
  std::lock_guard<std::mutex> const lock(config_mutex);
  assertWritable();
  if (cert.empty()) {
    throw std::invalid_argument("Missing value for cert argument");
  }
  if (!file_exists(cert)) {
    throw std::invalid_argument(
        "Provided certificate filepath does not exist: " + cert);
  }
  if (!TLSConfiguration_addAllowedCertificateFromFile(config, cert.c_str())) {
    throw std::invalid_argument("Failed to load the certificate file: " + cert);
  }
}

void TransportSecurity::setHostnameVerification(
    std::optional<std::string> hostname) {
  std::lock_guard<std::mutex> const lock(config_mutex);
  assertWritable();
  if (hostname.has_value()) {
    if (hostname.value().empty()) {
      throw std::invalid_argument("Provided hostname is empty, please provide "
                                  "explicitly None to disable verification");
    }
    // c_str() would truncate at an embedded NUL and verify a different name
    if (hostname.value().find('\0') != std::string::npos) {
      throw std::invalid_argument("Provided hostname contains a NUL character");
    }
    // DNS limit: mbedtls_ssl_set_hostname() rejects longer names and lib60870
    // ignores that failure (the handshake then reports WITHOUT_HOSTNAME)
    if (hostname.value().size() > 255) {
      throw std::invalid_argument(
          "Provided hostname is longer than 255 bytes (UTF-8)");
    }
    if (!TLSConfiguration_setHostnameVerification(config,
                                                  hostname.value().c_str())) {
      throw std::invalid_argument(
          "Failed to set hostname verification, failed to allocate memory");
    }
  } else {
    TLSConfiguration_setHostnameVerification(config, nullptr);
  }
}

TLSConfigVersion TransportSecurity::versionFromInt(const long long value) {
  // pybind11 enums accept any integer: as minimum an unknown value removed
  // the version floor in lib60870, as maximum it broke every handshake.
  // TLSConfigVersion has no fixed underlying type, holding a value outside
  // its range is undefined behaviour, so the integer is checked first
  switch (value) {
  case TLS_VERSION_NOT_SELECTED:
  case TLS_VERSION_SSL_3_0:
  case TLS_VERSION_TLS_1_0:
  case TLS_VERSION_TLS_1_1:
  case TLS_VERSION_TLS_1_2:
  case TLS_VERSION_TLS_1_3:
    return static_cast<TLSConfigVersion>(value);
  default:
    throw std::invalid_argument("Unknown TLS version " + std::to_string(value) +
                                ", use a member of c104.TlsVersion");
  }
}

void TransportSecurity::setVersion(const TLSConfigVersion min,
                                   const TLSConfigVersion max) {
  std::lock_guard<std::mutex> const lock(config_mutex);
  assertWritable();
  // SSL 3.0, TLS 1.0 and TLS 1.1 do not exist in mbedtls 3.x, such a config
  // can never complete a handshake
  for (const auto value : {min, max}) {
    // unknown values are rejected by versionFromInt() at the python boundary
    if (value != TLS_VERSION_NOT_SELECTED && value < TLS_VERSION_TLS_1_2) {
      throw std::invalid_argument(
          "TLS versions below 1.2 are not supported, use TLS_1_2 or TLS_1_3");
    }
  }
  if (min != TLS_VERSION_NOT_SELECTED && max != TLS_VERSION_NOT_SELECTED &&
      max < min) {
    throw std::invalid_argument(
        "The maximum TLS version must not be lower than the minimum version");
  }
  // NOT_SELECTED as minimum keeps lib60870's TLS 1.2 floor instead of removing
  // it
  TLSConfiguration_setMinTlsVersion(
      config, min == TLS_VERSION_NOT_SELECTED ? TLS_VERSION_TLS_1_2 : min);
  TLSConfiguration_setMaxTlsVersion(config, max);
}

TLSConfiguration TransportSecurity::get(const Role role) {
  {
    std::lock_guard<std::mutex> const lock(config_mutex);
    if (ownCertificateState == OwnCertificateState::FAILED) {
      throw std::invalid_argument(
          "Loading the own certificate failed, the TransportSecurity "
          "configuration is unusable.");
    }
    // checked before anything touches the native configuration: a client
    // connection switches it to client mode for every server handshake too
    if (boundRole.has_value() && boundRole.value() != role) {
      throw std::invalid_argument(
          role == Role::SERVER
              ? "This TransportSecurity is already used by a Client, create a "
                "separate instance for the Server"
              : "This TransportSecurity is already used by a Server, create a "
                "separate instance for the Client");
    }
    boundRole = role;
    readonly.store(true);
    // set the debug handler for the whole lifetime of this configuration;
    // under config_mutex, a second get() writes the same native field
    if (DEBUG_ANY(Debug::Server | Debug::Client)) {
      TLSConfiguration_setDebugHandler(config, debug_handler);
    } else {
      TLSConfiguration_setDebugHandler(config, nullptr);
    }
  }
  return config;
}
