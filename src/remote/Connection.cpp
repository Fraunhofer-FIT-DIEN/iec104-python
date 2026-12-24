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
 * @file Connection.cpp
 * @brief manage 60870-5-104 connection from scada to a remote terminal unit
 *
 * @package iec104-python
 * @namespace Remote
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include <algorithm>
#include <new>
#include <thread>

#include "Client.h"
#include "Connection.h"
#include "module/ScopedGilAcquire.h"
#include "module/ScopedGilRelease.h"
#include "module/ThreadOwner.h"
#include "remote/Helper.h"
#include "remote/message/IncomingMessage.h"
#include "remote/message/OutgoingMessage.h"
#include "transformer/Type.h"

using namespace Remote;
using namespace std::chrono_literals;

// Define static members
std::unordered_map<void *, std::weak_ptr<Connection>> Connection::instanceMap;
std::mutex Connection::instanceMapMutex;

namespace {
/**
 * @brief Report a contained failure of a handler or of a callback it drives.
 *
 * @details lib60870 calls the handlers of this class from its own threads and
 * an exception escaping them terminates the process. This function therefore
 * runs inside the catch block of such a handler and must not throw itself: the
 * message is built and printed inside its own try block, and truncated to a
 * bounded length so a peer-driven failure cannot flood the log.
 *
 * @param site short name of the operation that failed
 * @param context what the operation tried to do
 * @param what exception message, nullptr for a non-std exception
 */
void printContainedFailure(const char *site, const char *context,
                           const char *what) noexcept {
  try {
    std::string message = what ? what : "unknown exception";
    constexpr std::size_t maxMessageLength = 200;
    if (message.size() > maxMessageLength) {
      message.resize(maxMessageLength);
      message += "...";
    }
    std::cerr << "[c104.Connection] " << site << "] " << context << ": "
              << message << std::endl;
  } catch (...) {
    // a diagnostic must never throw out of the catch block of a C callback
  }
}
} // namespace

Connection::Connection(
    std::shared_ptr<Client> _client, const std::string &_ip,
    const uint_fast16_t _port, const uint_fast16_t command_timeout_ms,
    const ConnectionInit _init,
    std::shared_ptr<Remote::TransportSecurity> transport_security,
    const uint_fast8_t originator_address)
    : client(_client), security(std::move(transport_security)),
      instanceKey(Module::nextCallbackKey()),
      commandTimeout_ms(command_timeout_ms), ip(_ip), port(_port), init(_init) {
  Assert_IPv4(_ip);
  Assert_Port(_port);

  if (security) {
    connection = CS104_Connection_createSecure(
        ip.c_str(), _port, security->get(TransportSecurity::Role::CLIENT));
  } else {
    connection = CS104_Connection_create(ip.c_str(), _port);
  }
  connectionString = connectionStringFormatter(ip, _port);

  // IEC 60870-5-104 9.6 defaults: t0 = 30 s (lib60870 uses 10 s), t1 = 15 s,
  // t2 = 10 s, t3 = 20 s, k = 12, w = 8 (the others match lib60870)
  CS104_Connection_getAPCIParameters(connection)->t0 = 30;

  if (originator_address > 0) {
    setOriginatorAddress(originator_address);
  }

  void *key = instanceKey;
  CS104_Connection_setRawMessageHandler(connection,
                                        &Connection::rawMessageHandler, key);
  CS104_Connection_setConnectionHandler(connection,
                                        &Connection::connectionHandler, key);
  CS104_Connection_setASDUReceivedHandler(connection, &Connection::asduHandler,
                                          key);
  DEBUG_PRINT(Debug::Connection, "Created");
}

void Connection::setLocalAddress(const std::string &local_ip,
                                 const std::uint_fast16_t local_port) {
  if (local_ip == "localhost" || local_ip == "lo") {
    throw std::invalid_argument("IP " + local_ip + " is invalid!");
  }
  Assert_IPv4(local_ip);
  if (local_port > 65535) {
    throw std::invalid_argument("Port " + std::to_string(local_port) +
                                " is invalid!");
  }
  std::lock_guard<std::mutex> const params_lock(parameters_mutex);
  if (state.load() != CLOSED || everConnected.load()) {
    throw std::runtime_error(
        "The local address can only be set before the first connect");
  }
  localIp = local_ip;
  localPort = local_port;
  // lib60870 binds before every connect (CS104_Connection_connectAsync)
  CS104_Connection_setLocalAddress(connection, localIp.c_str(),
                                   static_cast<int>(localPort));
}

bool Connection::isTransmitBufferFull() const {
  if (!isOpen()) {
    return false;
  }
  return CS104_Connection_isTransmitBufferFull(connection);
}

Connection::~Connection() {
  // unregister first: lib60870 callbacks arriving from now on find no instance
  {
    std::lock_guard<std::mutex> lock(instanceMapMutex);
    instanceMap.erase(instanceKey);
  }

  {
    std::scoped_lock<Module::GilAwareMutex> const lock(stations_mutex);
    stations.clear();
  }

  if (Module::ScopedThreadOwner::isCurrentThreadOwnedBy(instanceKey)) {
    // The last reference was dropped on our own receive thread (python
    // callback inside a handler). CS104_Connection_destroy() joins that thread
    // and then frees memory it still executes on, so destroy on a neutral
    // thread once the handler returned. The tls configuration must outlive
    // the lib60870 connection.
    std::thread([connection = this->connection, security = this->security]() {
      CS104_Connection_destroy(connection);
    }).detach();
  } else {
    // joins the receive thread, which may be waiting for the GIL
    Module::ScopedGilRelease const scoped("Connection.destroy");
    CS104_Connection_destroy(connection);
  }
  connection = nullptr;

  DEBUG_PRINT(Debug::Connection, "Removed");
}

std::shared_ptr<Connection> Connection::getInstance(void *key) {
  std::lock_guard<std::mutex> lock(instanceMapMutex);
  auto it = instanceMap.find(key);
  if (it != instanceMap.end()) {
    return it->second.lock();
  }
  return {nullptr};
}

const void *Connection::getClientThreadTag() const {
  const auto owner = getClient();
  return owner ? owner->getReceiveThreadTag() : nullptr;
}

std::vector<std::shared_ptr<Connection>> Connection::getAllInstances() {
  std::vector<std::shared_ptr<Connection>> live;
  std::lock_guard<std::mutex> lock(instanceMapMutex);
  for (auto &entry : instanceMap) {
    if (auto connection = entry.second.lock()) {
      live.push_back(std::move(connection));
    }
  }
  return live;
}

std::string Connection::getConnectionString() const { return connectionString; }

std::string Connection::getIP() const { return ip; }

std::uint_fast16_t Connection::getPort() const { return port; }

ConnectionState Connection::getState() const { return state.load(); }

void Connection::setState(ConnectionState connectionState) {
  ConnectionState const prev = state.load();
  if (prev != connectionState) {
    state.store(connectionState);
    notifyStateChange(prev, connectionState);
  }
}

bool Connection::transition(ConnectionState expected,
                            const ConnectionState desired) {
  // connect(), disconnect() and the events of the receive thread decide on
  // the state they read: a plain store would overwrite a transition another
  // thread made in between and leave the connection in a state nobody leaves
  const ConnectionState prev = expected;
  if (prev == desired) {
    // nothing to change and nothing to notify
    return state.load() == desired;
  }
  if (!state.compare_exchange_strong(expected, desired)) {
    return false;
  }
  notifyStateChange(prev, desired);
  return true;
}

void Connection::notifyStateChange(ConnectionState prev,
                                   ConnectionState connectionState) {
  // the notification allocates and schedules: contain it here so a state
  // transition driven by lib60870 cannot throw into C, and so the limiter
  // token is always released (SECURITY.md M13)
  try {
    if (py_onStateChange.is_set()) {
      if (auto c = getClient()) {
        // the notification is bounded like the peer frame callbacks: a peer
        // that drives transitions faster than python can consume them must not
        // grow the client task queue without bound (SECURITY.md M13)
        auto token = c->acquireNotificationToken("on_state_change");
        if (token) {
          std::weak_ptr<Connection> weakSelf =
              shared_from_this(); // Weak reference to `this`
          c->scheduleTask([weakSelf, connectionState, token]() {
            auto self = weakSelf.lock();
            if (!self)
              return; // Prevent running if `this` was destroyed

            DEBUG_PRINT(Debug::Connection, "CALLBACK on_state_change");
            Module::ScopedGilAcquire const scoped("Connection.on_state_change");
            self->py_onStateChange.call(self, connectionState);
          });
        }
        // a dropped notification only loses the callback: the transition
        // itself was published by the caller before this notification was
        // attempted
      }
    }
    DEBUG_PRINT(Debug::Connection,
                "state] " + ConnectionState_toString(prev) + " -> " +
                    ConnectionState_toString(connectionState));
  } catch (const std::exception &e) {
    printContainedFailure("notify_state_change", "Cannot notify state change",
                          e.what());
  } catch (...) {
    printContainedFailure("notify_state_change", "Cannot notify state change",
                          nullptr);
  }
}

void Connection::setOriginatorAddress(uint_fast8_t address) {
  std::uint_fast8_t const prev = originatorAddress.load();
  if (prev != address) {
    originatorAddress.store(address);

    // a single byte store instead of copying the whole live parameter block
    // onto itself while the receive thread reads it. lib60870 reads
    // alParameters without a lock, so this remains a formal (benign, single
    // byte) race inside lib60870; the other parameters are no longer
    // rewritten.
    // not from a callback of this connection: lib60870 holds its state lock
    // there, and a sender waits for that lock with connection_mutex held
    std::unique_lock<Module::GilAwareMutex> lock(connection_mutex,
                                                 std::defer_lock);
    if (!isOwnThread()) {
      lock.lock();
    }
    CS104_Connection_setOriginatorAddress(connection,
                                          static_cast<uint8_t>(address));
  }
}

std::uint_fast8_t Connection::getOriginatorAddress() const {
  return originatorAddress.load();
}

/// @brief client object reference
std::shared_ptr<Client> Connection::getClient() const {
  std::lock_guard<std::mutex> const lock(client_mutex);
  return client.lock();
}

void Connection::connect() {
  if (!getClient()) {
    throw std::runtime_error("Cannot connect: connection was removed from "
                             "its client");
  }
  // an explicit connect revokes an earlier explicit disconnect
  keepClosed.store(false);
  connectImpl(false);
}

void Connection::connectImpl(const bool automatic) {
  if (automatic && keepClosed.load()) {
    DEBUG_PRINT(Debug::Connection,
                "connect] Skip reconnect, disconnected by the user: " +
                    getConnectionString());
    return;
  }

  // every transition is a compare and exchange: on a concurrent change the
  // decision is taken again for the new state
  for (;;) {
    ConnectionState const current = state.load();
    if (current == OPEN || current == OPEN_MUTED ||
        CLOSED_AWAIT_OPEN == current)
      return;

    if (current == OPEN_AWAIT_CLOSED) {
      if (!transition(OPEN_AWAIT_CLOSED, CLOSED_AWAIT_OPEN)) {
        continue;
      }
      // the pending close completes the connect: setOpen() of a pending
      // opening, the reconnect of setClosed(), or closePendingOpen()
      DEBUG_PRINT(Debug::Connection,
                  "connect] Wait for closing before reconnecting to " +
                      getConnectionString());
      return;
    }

    // connect: leave CLOSED under parameters_mutex, so a protocol parameter
    // write either completes before lib60870 reads the block or is refused.
    // The notification runs after the unlock: it takes the callback mutex,
    // and a python thread waiting there re-acquires the GIL, which must never
    // happen under a plain mutex another thread may wait for with the GIL
    bool changed = false;
    {
      std::lock_guard<std::mutex> const params_lock(parameters_mutex);
      ConnectionState expected = current;
      changed = state.compare_exchange_strong(expected, CLOSED_AWAIT_OPEN);
      if (changed) {
        everConnected.store(true);
      }
    }
    if (changed) {
      notifyStateChange(current, CLOSED_AWAIT_OPEN);
      break;
    }
  }

  // disconnect() sets keepClosed before it reads the state, and the state is
  // published above before keepClosed is read here: one of both sees the
  // other. A disconnect() that came between the test at the top and the
  // transition may have returned already, so this reconnect gives up.
  if (automatic && keepClosed.load()) {
    if (!transition(CLOSED_AWAIT_OPEN, CLOSED)) {
      // disconnect() saw the pending opening and waits for it to be closed
      transition(OPEN_AWAIT_CLOSED, CLOSED);
    }
    DEBUG_PRINT(Debug::Connection,
                "connect] Skip reconnect, disconnected by the user: " +
                    getConnectionString());
    return;
  }

  DEBUG_PRINT(Debug::Connection,
              "connect] Asynchronous connect to " + getConnectionString());

  if (joinsLater()) {
    // called from a callback (SECURITY.md M2): CS104_Connection_close()
    // would join a receive thread, this very one or one whose callback waits
    // for the thread of this callback, so the reopen runs on a neutral thread
    try {
      runDetached([](Connection &self) { self.reopenLink(); });
    } catch (...) {
      setState(CLOSED);
      throw;
    }
    return;
  }
  reopenLink();
}

bool Connection::joinsLater() const noexcept {
  return isOwnThread() || Module::CallbackScope::active();
}

void Connection::abortPendingResponses() {
  {
    std::lock_guard<Module::GilAwareMutex> const lock(
        expectedResponseMap_mutex);
    for (auto &entry : expectedResponseMap) {
      if (entry.second >= COMMAND_AWAIT_CON) {
        entry.second = COMMAND_FAILURE;
      }
    }
  }
  response_wait.notify_all();
}

void Connection::abortForStop() {
  cancelInit();
  abortPendingResponses();
}

bool Connection::isOwnThread() const noexcept {
  return Module::ScopedThreadOwner::isCurrentThreadOwnedBy(instanceKey) ||
         Module::ScopedThreadOwner::isCurrentThreadOwnedBy(&asduHandlerTag);
}

void Connection::runDetached(void (*work)(Connection &)) {
  std::thread([self = shared_from_this(), work]() {
    work(*self);
    // may run ~Connection() here, on a thread lib60870 can be joined from
  }).detach();
}

void Connection::reopenLink() {
  // close joins the receive thread, which may be waiting for the GIL
  Module::ScopedGilRelease const scoped("Connection.connect");
  std::lock_guard<Module::GilAwareMutex> const lock(connection_mutex);

  // free connection thread if exists
  CS104_Connection_close(connection);

  // reconnect
  CS104_Connection_connectAsync(connection);
}

void Connection::disconnect() {
  // sticks: a reconnect queued by an earlier connection loss must not undo it
  keepClosed.store(true);

  // every transition is a compare and exchange: on a concurrent change (the
  // link was lost, the pending opening failed) the decision is taken again
  bool awaitingReconnect = false;
  for (;;) {
    ConnectionState const current = state.load();
    if (CLOSED == current || OPEN_AWAIT_CLOSED == current) {
      return;
    }

    if (current == CLOSED_AWAIT_OPEN) {
      // closing now would block up to t0 in the pending socket connect; the
      // connection is closed by setClosed() if the attempt fails, or by
      // closePendingOpen() on a neutral thread once it opened (independent of
      // the client's run thread, which may be stopped by then)
      if (!transition(CLOSED_AWAIT_OPEN, OPEN_AWAIT_CLOSED)) {
        continue;
      }
      DEBUG_PRINT(Debug::Connection,
                  "connect] Wait for opening before closing to " +
                      getConnectionString());
      return;
    }

    awaitingReconnect = CLOSED_AWAIT_RECONNECT == current;
    if (awaitingReconnect || transition(current, OPEN_AWAIT_CLOSED)) {
      break;
    }
  }

  // a pending initialization of this opening is pointless from now on
  cancelInit();

  if (joinsLater()) {
    // called from a callback (SECURITY.md M2): close on a neutral thread,
    // the CLOSED event completes the transition as usual
    if (awaitingReconnect) {
      runDetached([](Connection &self) { self.closeLink(true); });
    } else {
      runDetached([](Connection &self) { self.closeLink(false); });
    }
    return;
  }
  closeLink(awaitingReconnect);
}

void Connection::closeLink(const bool awaitingReconnect) {
  // free connection thread (joins it, so it must not wait for our GIL)
  {
    Module::ScopedGilRelease const scoped("Connection.disconnect");
    std::lock_guard<Module::GilAwareMutex> const lock(connection_mutex);
    CS104_Connection_close(connection);
  }
  if (awaitingReconnect) {
    // CLOSED (parameters writable) only once the receive thread is gone; not
    // if a connect() took over meanwhile
    transition(CLOSED_AWAIT_RECONNECT, CLOSED);
  }
  // otherwise the CLOSED event of the receive thread completes the transition:
  // disconnect() and that event change the state by compare and exchange, so
  // the event either came first (then disconnect() saw its state) or sees
  // OPEN_AWAIT_CLOSED

  // print
  DEBUG_PRINT(Debug::Connection,
              "disconnect] Disconnect from " + getConnectionString());
}

void Connection::detach() {
  keepClosed.store(true);
  // release the client first, so the close below cannot schedule a reconnect
  {
    std::lock_guard<std::mutex> const lock(client_mutex);
    client.reset();
  }

  if (joinsLater()) {
    // remove_connection() from a callback (SECURITY.md M2): close on a
    // neutral thread
    cancelInit();
    runDetached([](Connection &self) {
      {
        Module::ScopedGilRelease const scoped("Connection.detach");
        std::lock_guard<Module::GilAwareMutex> const lock(
            self.connection_mutex);
        CS104_Connection_close(self.connection);
      }
      self.setState(CLOSED);
    });
    return;
  }

  {
    Module::ScopedGilRelease const scoped("Connection.detach");
    std::lock_guard<Module::GilAwareMutex> const lock(connection_mutex);
    CS104_Connection_close(connection);
  }
  cancelInit();
  setState(CLOSED);

  DEBUG_PRINT(Debug::Connection,
              "detach] Removed from client " + getConnectionString());
}

bool Connection::isOpen() const {
  ConnectionState const current = state.load();
  return current == OPEN || current == OPEN_MUTED;
}

bool Connection::isMuted() const { return state == OPEN_MUTED; }

bool Connection::isStarted() const {
  return transferStarted.load() && isOpen();
}

bool Connection::isInitializationPending() const {
  return initClaim.load() != 0;
}

bool Connection::mute() const {
  Module::ScopedGilRelease const scoped("Connection.mute");

  if (!isOpen())
    return false;

  // print
  DEBUG_PRINT(Debug::Connection,
              "mute] Mute connection to " + getConnectionString());

  // no user data after STOPDT act (IEC 60870-5-104 5.3)
  transferStarted.store(false);
  if (isOwnThread()) {
    // lib60870 holds the state lock in a callback, see sendLater
    return const_cast<Connection *>(this)->sendLater(
        [](Connection &self) { self.mute(); });
  }
  std::lock_guard<Module::GilAwareMutex> const lock(connection_mutex);
  CS104_Connection_sendStopDT(connection);
  return true;
}

bool Connection::unmute() const {
  Module::ScopedGilRelease const scoped("Connection.unmute");

  if (!isOpen())
    return false;

  // print
  DEBUG_PRINT(Debug::Connection,
              "unmute] Unmute connection to " + getConnectionString());

  if (isOwnThread()) {
    // lib60870 holds the state lock in a callback, see sendLater
    return const_cast<Connection *>(this)->sendLater(
        [](Connection &self) { self.unmute(); });
  }
  std::lock_guard<Module::GilAwareMutex> const lock(connection_mutex);
  CS104_Connection_sendStartDT(connection);
  return true;
}

bool Connection::beginInit(std::uint_fast64_t &claim) {
  // the sequence keeps tokens unique, so a claim that was cancelled and taken
  // again can never be mistaken for the original one
  std::uint_fast64_t const token = ++initClaimSequence;
  std::uint_fast64_t expected = 0;
  if (!initClaim.compare_exchange_strong(expected, token)) {
    return false;
  }
  claim = token;
  return true;
}

void Connection::endInit(const std::uint_fast64_t claim) {
  // only the owner of the guard may release it: 0 means it was already
  // cancelled by a close, anything else means a newer opening took over
  std::uint_fast64_t expected = claim;
  initClaim.compare_exchange_strong(expected, 0);
}

void Connection::cancelInit() { initClaim.store(0); }

void Connection::runInit(const std::uint_fast64_t claim,
                         const ConnectionInit procedure, const bool reinit) {
  if (initClaim.load() != claim) {
    // the connection was closed, reopened or detached while the task waited in
    // the queue: this initialization belongs to a past generation
    DEBUG_PRINT(Debug::Connection,
                "init] Drop stale initialization of " + getConnectionString());
    return;
  }

  // releases the claim even if a step throws something that is not an
  // std::exception, so nothing can block every following STARTDT_CON. It runs
  // after the reconciliation below, and releasing twice is a no-op, because
  // endInit() only succeeds for its own token
  struct InitClaimGuard {
    Connection *connection;
    std::uint_fast64_t claim;
    ~InitClaimGuard() { connection->endInit(claim); }
  } const guard{this, claim};

  try {
    switch (procedure) {
    case INIT_ALL:
      interrogation(IEC60870_GLOBAL_COMMON_ADDRESS, CS101_COT_ACTIVATION,
                    QOI_STATION, true);
      // closed, reopened, detached or the client stops: the second step
      // would wait for its response on behalf of a past generation
      if (initClaim.load() == claim) {
        clockSync(IEC60870_GLOBAL_COMMON_ADDRESS, true);
      }
      break;
    case INIT_INTERROGATION:
      interrogation(IEC60870_GLOBAL_COMMON_ADDRESS, CS101_COT_ACTIVATION,
                    QOI_STATION, true);
      break;
    case INIT_CLOCK_SYNC:
      clockSync(IEC60870_GLOBAL_COMMON_ADDRESS, true);
      break;
    default:
      break;
    }
  } catch (const std::exception &e) {
    // a failed initialization must not leave the connection muted forever. The
    // message is bounded: a library error text is not ours to trust with the
    // size of our log
    constexpr std::size_t maxMessageLength = 200;
    std::string message = e.what();
    if (message.size() > maxMessageLength) {
      message.resize(maxMessageLength);
      message += "...";
    }
    std::cerr << "[c104.Connection] init] Initialization of "
              << getConnectionString() << " aborted: " << message << std::endl;
  } catch (...) {
    // a foreign exception must not escape into the client thread
    std::cerr << "[c104.Connection] init] Initialization of "
              << getConnectionString() << " aborted: unknown exception"
              << std::endl;
  }

  // the initialization is done, possibly failed: unmute again so the connection
  // is usable. Only the mute this initialization owns may be lifted - every
  // close, reopen and detach cancels the claim, so an intact claim proves that
  // the mute below is still this generation's, and the CAS itself neither
  // resurrects CLOSED nor touches the awaiting states. A re-initialization
  // runs on a started connection and leaves the state alone
  if (reinit) {
    return;
  }
  if (initClaim.load() == claim) {
    ConnectionState prev = OPEN_MUTED;
    if (state.compare_exchange_strong(prev, OPEN)) {
      notifyStateChange(prev, OPEN);
    }
  } else {
    DEBUG_PRINT(Debug::Connection,
                "init] Drop reconciliation of " + getConnectionString());
  }
}

bool Connection::isAcceptTestFrames() const { return acceptTestFrames.load(); }

void Connection::setAcceptTestFrames(const bool value) {
  acceptTestFrames.store(value);
}

bool Connection::isReinitOnEndOfInitialization() const {
  return reinitOnEndOfInitialization.load();
}

void Connection::setReinitOnEndOfInitialization(const bool value) {
  reinitOnEndOfInitialization.store(value);
}

void Connection::handleEndOfInitialization(
    std::shared_ptr<Object::Station> station, const std::uint_fast8_t coi) {
  // the callback runs first, the re-initialization is queued behind it
  if (auto c = getClient()) {
    c->onEndOfInitialization(std::move(station), coi);
  }
  requestReinitialization();
}

bool Connection::requestReinitialization() {
  if (!reinitOnEndOfInitialization.load() || !isStarted()) {
    return false;
  }
  ConnectionInit const procedure = init.load();
  if (procedure != INIT_ALL && procedure != INIT_INTERROGATION &&
      procedure != INIT_CLOCK_SYNC) {
    return false;
  }
  // the claim of a pending (initial or repeated) initialization absorbs every
  // further request: a burst of M_EI_NA_1 frames queues one task at most
  std::uint_fast64_t claim = 0;
  if (!beginInit(claim)) {
    DEBUG_PRINT(Debug::Connection,
                "reinit] Initialization already pending for " +
                    getConnectionString());
    return false;
  }
  auto c = getClient();
  if (!c) {
    endInit(claim);
    return false;
  }
  std::weak_ptr<Connection> weakSelf = shared_from_this();
  try {
    c->scheduleTask(
        [weakSelf, claim, procedure]() {
          if (auto self = weakSelf.lock()) {
            self->runInit(claim, procedure, true);
          }
        },
        -1);
  } catch (const std::exception &e) {
    endInit(claim);
    printContainedFailure("reinit", "Cannot schedule re-initialization",
                          e.what());
    return false;
  }
  DEBUG_PRINT(Debug::Connection,
              "reinit] Re-initialize " + getConnectionString());
  return true;
}

bool Connection::runPendingInitializationForTesting() {
  std::uint_fast64_t claim = 0;
  if (!beginInit(claim)) {
    return false;
  }
  runInit(claim, init.load());
  return true;
}

void Connection::setMuted(bool value) {
  // STARTDT_CON (value false) starts, STOPDT_CON (value true) stops the data
  // transfer, independent of the initialization state below
  transferStarted.store(!value);
  if (!value) {
    // the connection that received STARTDT_CON is the started one (G2)
    markStarted();
  } else {
    ++stopConfirmations;
  }
  // compare and exchange: a disconnect() that left OPEN meanwhile stays
  ConnectionState current = state.load();
  if (OPEN == current && value) {
    // print
    DEBUG_PRINT(Debug::Connection,
                "set_muted] Muted connection to " + getConnectionString());
    transition(OPEN, OPEN_MUTED);
  } else if (OPEN_MUTED == current && !value) {
    // print
    DEBUG_PRINT(Debug::Connection,
                "set_muted] Unmuted connection to " + getConnectionString());

    switch (init) {
    case INIT_ALL:
    case INIT_INTERROGATION:
    case INIT_CLOCK_SYNC: {
      // a peer may repeat STARTDT_CON for every frame it sends: only the event
      // that flips the guard from free to claimed schedules the single queued
      // initialization of this opening (SECURITY.md M13)
      std::uint_fast64_t claim = 0;
      if (!beginInit(claim)) {
        DEBUG_PRINT(Debug::Connection,
                    "set_muted] Initialization already pending for " +
                        getConnectionString());
        break;
      }

      auto c = getClient();
      if (!c) {
        endInit(claim);
        break;
      }

      std::weak_ptr<Connection> weakSelf =
          shared_from_this(); // Weak reference to `this`
      ConnectionInit const procedure = init.load();
      try {
        c->scheduleTask(
            [weakSelf, claim, procedure]() {
              auto self = weakSelf.lock();
              if (!self)
                return; // Prevent running if `this` was destroyed

              self->runInit(claim, procedure);
            },
            -1);
      } catch (const std::exception &e) {
        // the task never reached the queue: release the guard so a later
        // STARTDT_CON can retry the initialization
        endInit(claim);
        std::cerr << "[c104.Connection] set_muted] Cannot schedule "
                     "initialization of "
                  << getConnectionString() << ": " << e.what() << std::endl;
      }
      break;
    }
    default:
      transition(OPEN_MUTED, OPEN);
    }
  }
}

void Connection::setOpen() {
  // DO NOT LOCK connection_mutex: connect locks
  // a new TCP connection starts in the stopped state (IEC 60870-5-104 5.3)
  transferStarted.store(false);
  ConnectionState current = state.load();

  if (OPEN == current || OPEN_MUTED == current) {
    // print
    DEBUG_PRINT(Debug::Connection,
                "set_open] Already opened to " + getConnectionString());
    return;
  }

  // compare and exchange: a disconnect() that changes the state right now
  // (to OPEN_AWAIT_CLOSED, it returns and relies on this thread) must not be
  // overwritten by the opening
  while (OPEN_AWAIT_CLOSED != current) {
    // a new opening starts a new initialization generation
    cancelInit();
    ++connectionCount;
    connectedAt.store(std::chrono::system_clock::now());
    // set the state before scheduling unmute: the task may run immediately
    // and unmute() does nothing unless the connection is already open
    if (transition(current, OPEN_MUTED)) {
      break;
    }
    --connectionCount;
    current = state.load();
    if (OPEN == current || OPEN_MUTED == current) {
      return;
    }
  }

  if (OPEN_AWAIT_CLOSED == current) {
    // disconnect() was requested while connecting: close on a neutral thread.
    // Not on this receive thread (CS104_Connection_close() would self-join)
    // and not via the client's run thread: it may be stopped already
    // (Client.stop() during CLOSED_AWAIT_OPEN), which used to leave the
    // connection wedged in OPEN_AWAIT_CLOSED with an open socket.
    // disconnect() would return early in OPEN_AWAIT_CLOSED, hence a
    // dedicated close.
    std::weak_ptr<Connection> weakSelf =
        shared_from_this(); // Weak reference to `this`
    try {
      std::thread([weakSelf]() {
        if (auto self = weakSelf.lock()) {
          self->closePendingOpen();
        }
      }).detach();
    } catch (const std::exception &e) {
      printContainedFailure("set_open", "Cannot close pending open", e.what());
    } catch (...) {
      printContainedFailure("set_open", "Cannot close pending open", nullptr);
    }
    return;
  }

  // in a redundancy group the other open members stay stopped (G2)
  if (INIT_MUTED != init && claimStart()) {
    if (auto c = getClient()) {
      std::weak_ptr<Connection> weakSelf =
          shared_from_this(); // Weak reference to `this`
      try {
        c->scheduleTask(
            [weakSelf]() {
              auto self = weakSelf.lock();
              if (!self)
                return; // Prevent running if `this` was destroyed

              self->unmute();
            },
            -1);
      } catch (const std::exception &e) {
        // the connection stays muted: STARTDT_CON of the next opening unmutes
        // it, and a lost unmute never leaves a guard set
        printContainedFailure("set_open", "Cannot schedule unmute", e.what());
      } catch (...) {
        printContainedFailure("set_open", "Cannot schedule unmute", nullptr);
      }
    }
  }

  DEBUG_PRINT(Debug::Connection,
              "set_open] Opened connection to " + getConnectionString());
}

void Connection::closePendingOpen() {
  ConnectionState const current = state.load();
  if (current == CLOSED_AWAIT_OPEN) {
    // connect() revoked the disconnect() after setOpen() had left the opened
    // socket to this thread: nobody else adopts it, so open the link again
    reopenLink();
    return;
  }
  if (current != OPEN_AWAIT_CLOSED) {
    return; // another close took over meanwhile
  }
  cancelInit();
  {
    Module::ScopedGilRelease const scoped("Connection.closePendingOpen");
    std::lock_guard<Module::GilAwareMutex> const lock(connection_mutex);
    // joins the receive thread once its setOpen() handler returned; the
    // CLOSED event it raises completes the transition (setClosed)
    CS104_Connection_close(connection);
  }
  // normally the CLOSED event already moved the state on; a handler that
  // could not run (instance gone, shutdown) must not leave it wedged
  transition(OPEN_AWAIT_CLOSED, CLOSED);
  DEBUG_PRINT(Debug::Connection,
              "close_pending_open] Closed " + getConnectionString());
}

void Connection::setClosed() {
  // DO NOT LOCK connection_mutex: disconnect locks
  transferStarted.store(false);
  ConnectionState current = state.load();

  if (CLOSED == current) {
    // print
    DEBUG_PRINT(Debug::Connection,
                "set_closed] Already closed to " + getConnectionString());
    return;
  }

  // the queued initialization may be dropped with a stopping client thread,
  // so closing has to release the guard itself
  cancelInit();
  // a directory the server did not finish belongs to the closed connection
  clearSpontaneousDirectory();
  // no response arrives on a closed link: whoever waits for one returns now
  // instead of after the command timeout
  abortPendingResponses();

  if (CLOSED_AWAIT_OPEN != current && CLOSED_AWAIT_RECONNECT != current) {
    // set disconnected if connected previously
    disconnectedAt.store(std::chrono::system_clock::now());
  }

  // controlled close or connection lost? Compare and exchange: a
  // disconnect() that moves to OPEN_AWAIT_CLOSED right now returns and
  // relies on this event to reach CLOSED
  bool controlled = false;
  for (;;) {
    controlled = OPEN_AWAIT_CLOSED == current;
    if (CLOSED == current ||
        transition(current, controlled ? CLOSED : CLOSED_AWAIT_RECONNECT)) {
      break;
    }
    current = state.load();
  }
  if (!controlled && CLOSED != current) {
    if (auto c = getClient()) {

      std::weak_ptr<Connection> weakSelf =
          shared_from_this(); // Weak reference to `this`
      std::uint_fast64_t const generation = ++closeGeneration;
      try {
        c->scheduleTask(
            [weakSelf, generation]() {
              auto self = weakSelf.lock();
              if (!self)
                return; // Prevent running if `this` was destroyed
              if (self->closeGeneration.load() != generation)
                return; // superseded by a newer close

              // skipped if disconnect() was called meanwhile
              self->connectImpl(true);
            },
            1000);
      } catch (const std::exception &e) {
        // the connection stays in CLOSED_AWAIT_RECONNECT without a queued
        // reconnect; the next connect/disconnect attempt recovers it and this
        // path holds no guard or token
        printContainedFailure("set_closed", "Cannot schedule reconnect",
                              e.what());
      } catch (...) {
        printContainedFailure("set_closed", "Cannot schedule reconnect",
                              nullptr);
      }
    }
  }

  // the started member of a redundancy group is gone: start the next one
  failOver();

  DEBUG_PRINT(Debug::Connection,
              "set_closed] Connection closed to " + getConnectionString());
}

void Connection::prepareCommandSuccess(
    const std::string &cmdId,
    CommandProcessState const process_state = COMMAND_AWAIT_CON) {
  std::lock_guard<Module::GilAwareMutex> const map_lock(
      expectedResponseMap_mutex);
  auto const it = expectedResponseMap.find(cmdId);
  if (it != expectedResponseMap.end()) {
    throw std::runtime_error("[c104.Connection] command " + cmdId +
                             " already running!");
  }
  expectedResponseMap[cmdId] = process_state;
  expectedResponseMapCount[cmdId] = 0;
  expectedTerminations.erase(cmdId);
}

bool Connection::awaitCommandSuccess(const std::string &cmdId) {
  bool success = false;

  std::unique_lock<Module::GilAwareMutex> map_lock(expectedResponseMap_mutex);
  auto const it = expectedResponseMap.find(cmdId);
  if (it != expectedResponseMap.end()) {

    auto const begin = std::chrono::steady_clock::now();
    auto const end =
        begin + std::chrono::milliseconds(commandTimeout_ms.load());

    DEBUG_PRINT(Debug::Connection, "await_command_success] Await " + cmdId);

    // check before waiting: setCommandSuccess() may already have delivered the
    // result between prepareCommandSuccess() and this call - a peer answers in
    // microseconds on loopback - and that wakeup is gone by now. Waiting first
    // would block for the whole command timeout and report a timeout as a
    // failure. Holding the map lock while checking closes the race: the setter
    // either got the lock first (and the state below already shows the result)
    // or it is still blocked, so wait_until() is entered before it notifies.
    bool timedOut = false;
    while (true) {
      auto const _it = expectedResponseMap.find(cmdId);

      // is result still requested?
      if (_it == expectedResponseMap.end()) {
        success = false;
        DEBUG_PRINT(Debug::Connection, "await_command_success] missing cmdId" +
                                           cmdId + ": " +
                                           std::to_string(success));
        break; // failed -> result is not needed anymore
      }

      // has final result?
      if (_it->second < COMMAND_AWAIT_CON) {
        success = _it->second == COMMAND_SUCCESS;
        DEBUG_PRINT(Debug::Connection, "await_command_success] Result " +
                                           cmdId + ": " +
                                           std::to_string(success));
        break; // result
      }

      if (timedOut) {
        DEBUG_PRINT(Debug::Connection,
                    "await_command_success] Timeout " + cmdId);
        break; // timeout, the state was re-checked once more above
      }

      DEBUG_PRINT(Debug::Connection,
                  "await_command_success] Non-topic " + cmdId);

      // spurious and unrelated wake-ups loop back to the state check; a
      // result stored right at the deadline is still evaluated once
      timedOut =
          response_wait.wait_until(map_lock, end) == std::cv_status::timeout;
    }

    // delete cmd if still valid
    auto const _it = expectedResponseMap.find(cmdId);
    if (_it != expectedResponseMap.end()) {
      expectedResponseMap.erase(_it);
    }
    // delete cmd from count if still valid
    expectedTerminations.erase(cmdId);
    auto const _countIt = expectedResponseMapCount.find(cmdId);
    if (_countIt != expectedResponseMapCount.end()) {
      expectedResponseMapCount.erase(_countIt);
    }

    // print
    DEBUG_PRINT(Debug::Connection, "await_command_success] Stats " + cmdId +
                                       " | TOTAL " + TICTOCNOW(begin));
  }

  map_lock.unlock();
  return success;
}

void Connection::setCommandSuccess(
    std::shared_ptr<Message::IncomingMessage> message) {
  // fix for READ command
  TypeID const type = message->getCauseOfTransmission() == CS101_COT_REQUEST
                          ? C_RD_NA_1
                          : message->getType();
  bool found = false;

  std::string cmdId = std::to_string(message->getCommonAddress()) + "-" +
                      TypeID_toString(type) + "-" +
                      std::to_string(message->getIOA());
  std::string const cmdIdAlt = std::to_string(IEC60870_GLOBAL_COMMON_ADDRESS) +
                               "-" + TypeID_toString(type) + "-" +
                               std::to_string(message->getIOA());

  {
    std::lock_guard<Module::GilAwareMutex> const map_lock(
        expectedResponseMap_mutex);
    auto it = expectedResponseMap.find(cmdId);
    if (it == expectedResponseMap.end()) {
      // try global common address
      it = expectedResponseMap.find(cmdIdAlt);
      if (it != expectedResponseMap.end()) {
        cmdId = cmdIdAlt;
      }
    }
    if (it != expectedResponseMap.end()) {
      found = true;
      if (message->isNegative()) {
        expectedResponseMap[cmdId] = COMMAND_FAILURE;
      } else {
        switch (expectedResponseMap[cmdId]) {
        case COMMAND_AWAIT_CON:
          // an ACT_TERM never precedes the ACT_CON of its command: it
          // terminates an earlier command of this address that completed on
          // its ACT_CON (direct commands, DEC-11), keep waiting
          if (message->getCauseOfTransmission() ==
              CS101_COT_ACTIVATION_TERMINATION) {
            break;
          }
          expectedResponseMap[cmdId] =
              (message->getCauseOfTransmission() == CS101_COT_ACTIVATION_CON)
                  ? COMMAND_SUCCESS
                  : COMMAND_FAILURE;
          break;
        case COMMAND_AWAIT_CON_TERM:
          // this case allows counting up and down for multiple responses,
          // number of CONs must match number of TERMs
          switch (message->getCauseOfTransmission()) {
          case CS101_COT_ACTIVATION_CON:
            // increase counter on new CON
            expectedResponseMapCount[cmdId]++;
            break;
          case CS101_COT_ACTIVATION_TERMINATION: {
            // error, if TERM before CON
            if (expectedResponseMapCount[cmdId] < 1) {
              expectedResponseMap[cmdId] = COMMAND_FAILURE;
              break;
            }
            // decrease counter on new TERM
            expectedResponseMapCount[cmdId]--;

            // all CONs have a TERM and, for the global common address, all
            // known stations terminated => Success
            std::size_t &remaining = expectedTerminations[cmdId];
            if (remaining > 0) {
              remaining--;
            }
            if (expectedResponseMapCount[cmdId] == 0 && remaining == 0) {
              expectedResponseMap[cmdId] = COMMAND_SUCCESS;
            }
          } break;
          default:
            expectedResponseMap[cmdId] = COMMAND_FAILURE;
          }
          break;
        case COMMAND_AWAIT_TERM:
          expectedResponseMap[cmdId] = (message->getCauseOfTransmission() ==
                                        CS101_COT_ACTIVATION_TERMINATION)
                                           ? COMMAND_SUCCESS
                                           : COMMAND_FAILURE;
          break;
        case COMMAND_AWAIT_DEACT_CON:
          // a selection cancel is answered by DEACT_CON only (101 7.4.7)
          expectedResponseMap[cmdId] =
              (message->getCauseOfTransmission() == CS101_COT_DEACTIVATION_CON)
                  ? COMMAND_SUCCESS
                  : COMMAND_FAILURE;
          break;
        case COMMAND_AWAIT_REQUEST:
          // A read is answered by the object with COT=REQUEST (success) or by
          // the mirrored request with P/N=1 and COT 44..47 (failure, handled
          // above). Servers before c104 3.0 also sent a positive ACT_CON,
          // which is not defined for C_RD (IEC 60870-5-101 7.3.4.3): ignore
          // it and keep waiting for the object.
          if (message->getCauseOfTransmission() == CS101_COT_REQUEST) {
            expectedResponseMap[cmdId] = COMMAND_SUCCESS;
          } else if (message->isNegative()) {
            expectedResponseMap[cmdId] = COMMAND_FAILURE;
          }
          // else: positive ACT_CON — stay in COMMAND_AWAIT_REQUEST
          break;
        default:
          expectedResponseMap[cmdId] = COMMAND_SUCCESS;
        }
      }
    }
  }

  // print
  DEBUG_PRINT(Debug::Connection, "set_command_success] Result " + cmdId + ": " +
                                     std::to_string(!message->isNegative()) +
                                     " | found: " + std::to_string(found));
  // notify about update
  if (found) {
    response_wait.notify_all();
  }
}

void Connection::cancelCommandSuccess(const std::string &cmdId) {
  std::lock_guard<Module::GilAwareMutex> const map_lock(
      expectedResponseMap_mutex);
  auto it = expectedResponseMap.find(cmdId);
  if (it != expectedResponseMap.end()) {
    expectedResponseMap.erase(it);
  }
  expectedResponseMapCount.erase(cmdId);
  expectedTerminations.erase(cmdId);
}

bool Connection::hasStations() const {
  std::lock_guard<Module::GilAwareMutex> const lock(stations_mutex);

  return !stations.empty();
}

Object::StationVector Connection::getStations() const {
  std::lock_guard<Module::GilAwareMutex> const lock(stations_mutex);

  return stations;
}

std::shared_ptr<Object::Station>
Connection::getStation(const std::uint_fast16_t commonAddress) const {
  if (isGlobalCommonAddress(commonAddress)) {
    return {nullptr};
  }

  std::lock_guard<Module::GilAwareMutex> const lock(stations_mutex);
  for (auto &s : stations) {
    if (s->getCommonAddress() == commonAddress) {
      return s;
    }
  }

  return {nullptr};
}

bool Connection::hasStation(const std::uint_fast16_t commonAddress) const {
  return nullptr != getStation(commonAddress).get();
}

std::shared_ptr<Object::Station>
Connection::addStation(std::uint_fast16_t commonAddress) {
  // 0 is not used and 65535 is the global address (101 7.2.4): neither
  // addresses a station
  if (commonAddress < 1 || commonAddress >= IEC60870_GLOBAL_COMMON_ADDRESS) {
    throw std::invalid_argument("Common address " +
                                std::to_string(commonAddress) +
                                " is invalid, a station has 1..65534");
  }
  // check and insert under the same lock: the receive thread (auto-created
  // stations) and Python may add the same CA concurrently
  std::lock_guard<Module::GilAwareMutex> const lock(stations_mutex);
  for (const auto &s : stations) {
    if (s->getCommonAddress() == commonAddress) {
      return {nullptr};
    }
  }

  DEBUG_PRINT(Debug::Connection,
              "add_station] CA " + std::to_string(commonAddress));

  auto station =
      Object::Station::create(commonAddress, nullptr, shared_from_this());

  stations.push_back(station);
  return station;
}

bool Connection::removeStation(std::uint_fast16_t commonAddress) {
  // declared before the lock: the last reference to a station may be dropped
  // here, and its points release python callables, whose finalizers may call
  // back into this connection; that must not happen under stations_mutex
  std::vector<std::shared_ptr<Object::Station>> removed;
  std::lock_guard<Module::GilAwareMutex> const lock(stations_mutex);

  DEBUG_PRINT(Debug::Connection,
              "remove_station] CA " + std::to_string(commonAddress));

  std::erase_if(stations, [commonAddress, &removed](
                              const std::shared_ptr<Object::Station> &station) {
    if (station->getCommonAddress() == commonAddress) {
      station->detach();
      removed.push_back(station);
      return true;
    }
    return false;
  });

  return !removed.empty();
}

void Connection::setOnReceiveRawCallback(py::object &callable) {
  py_onReceiveRaw.reset(callable);
}

std::shared_ptr<ProtocolParameters> Connection::getParameters() const {
  // lib60870 reads the block whenever a (re)connect is attempted, so only a
  // fully CLOSED connection may be modified. The view holds a strong
  // reference, so capturing `this` is safe.
  return std::make_shared<ProtocolParameters>(
      CS104_Connection_getAPCIParameters(connection), shared_from_this(),
      [this]() { return state.load() != CLOSED; },
      "while the connection is not closed, call Connection.disconnect() "
      "first",
      &parameters_mutex, [this]() { return everConnected.load(); });
}

void Connection::onReceiveRaw(unsigned char *msg, int msgSize) {
  if (msgSize <= 0 || !msg) {
    return;
  }
  // the notification allocates and schedules: contain it here so a state
  // transition driven by lib60870 cannot throw into C, and so the limiter
  // token is always released (SECURITY.md M13)
  try {
    if (py_onReceiveRaw.is_set()) {
      if (auto c = getClient()) {
        auto token = c->acquireNotificationToken("on_receive_raw");
        if (!token) {
          return; // dropped, the callback cannot keep up with the frame rate
        }
        // create a copy
        const auto size = static_cast<std::size_t>(msgSize);
        auto cp = std::shared_ptr<char[]>(new char[size]);
        memcpy(cp.get(), msg, size);

        std::weak_ptr<Connection> weakSelf =
            shared_from_this(); // Weak reference to `this`
        c->scheduleTask([weakSelf, cp, size, token]() {
          auto self = weakSelf.lock();
          if (!self)
            return; // Prevent running if `this` was destroyed

          DEBUG_PRINT(Debug::Connection, "CALLBACK on_receive_raw");
          Module::ScopedGilAcquire const scoped("Connection.on_receive_raw");
          self->py_onReceiveRaw.call(self, py::bytes(cp.get(), size));
        });
      }
    }
  } catch (const std::exception &e) {
    printContainedFailure("on_receive_raw",
                          "Cannot forward received raw message", e.what());
  } catch (...) {
    printContainedFailure("on_receive_raw",
                          "Cannot forward received raw message", nullptr);
  }
}

void Connection::setOnSendRawCallback(py::object &callable) {
  py_onSendRaw.reset(callable);
}

void Connection::onSendRaw(unsigned char *msg, int msgSize) {
  if (msgSize <= 0 || !msg) {
    return;
  }
  // the notification allocates and schedules: contain it here so a state
  // transition driven by lib60870 cannot throw into C, and so the limiter
  // token is always released (SECURITY.md M13)
  try {
    if (py_onSendRaw.is_set()) {
      if (auto c = getClient()) {
        auto token = c->acquireNotificationToken("on_send_raw");
        if (!token) {
          return; // dropped, the callback cannot keep up with the frame rate
        }
        // create a copy
        const auto size = static_cast<std::size_t>(msgSize);
        auto cp = std::shared_ptr<char[]>(new char[size]);
        memcpy(cp.get(), msg, size);

        std::weak_ptr<Connection> weakSelf =
            shared_from_this(); // Weak reference to `this`
        c->scheduleTask([weakSelf, cp, size, token]() {
          auto self = weakSelf.lock();
          if (!self)
            return; // Prevent running if `this` was destroyed

          DEBUG_PRINT(Debug::Connection, "CALLBACK on_send_raw");
          Module::ScopedGilAcquire const scoped("Connection.on_send_raw");
          self->py_onSendRaw.call(self, py::bytes(cp.get(), size));
        });
      }
    }
  } catch (const std::exception &e) {
    printContainedFailure("on_send_raw", "Cannot forward sent raw message",
                          e.what());
  } catch (...) {
    printContainedFailure("on_send_raw", "Cannot forward sent raw message",
                          nullptr);
  }
}

void Connection::setOnUnexpectedMessageCallback(py::object &callable) {
  py_onUnexpectedMessage.reset(callable);
}

void Connection::onUnexpectedMessage(
    std::shared_ptr<Message::IncomingMessage> message,
    UnexpectedMessageCause cause) {
  // the notification allocates and schedules: contain it here so a state
  // transition driven by lib60870 cannot throw into C, and so the limiter
  // token is always released (SECURITY.md M13)
  try {
    if (py_onUnexpectedMessage.is_set()) {
      if (auto c = getClient()) {
        auto token = c->acquireNotificationToken("on_unexpected_message");
        if (!token) {
          return; // dropped, the callback cannot keep up with the frame rate
        }
        std::weak_ptr<Connection> weakSelf =
            shared_from_this(); // Weak reference to `this`
        // snapshot: the task runs concurrently with the receive loop that
        // keeps iterating the original message
        c->scheduleTask(
            [weakSelf, message = message->snapshot(), cause, token]() {
              auto self = weakSelf.lock();
              if (!self)
                return; // Prevent running if `this` was destroyed

              DEBUG_PRINT(Debug::Connection, "CALLBACK on_unexpected_message");
              Module::ScopedGilAcquire const scoped(
                  "Connection.on_unexpected_message");
              self->py_onUnexpectedMessage.call(self, message, cause);
            });
      }
    }
  } catch (const std::exception &e) {
    printContainedFailure("on_unexpected_message",
                          "Cannot forward unexpected message", e.what());
  } catch (...) {
    printContainedFailure("on_unexpected_message",
                          "Cannot forward unexpected message", nullptr);
  }
}

void Connection::setOnStateChangeCallback(py::object &callable) {
  py_onStateChange.reset(callable);
}

std::optional<std::chrono::system_clock::time_point>
Connection::getConnectedAt() const {
  if (isOpen()) {
    return connectedAt.load();
  }
  return std::nullopt;
}

std::optional<std::chrono::system_clock::time_point>
Connection::getDisconnectedAt() const {
  const auto last = disconnectedAt.load();
  // the initial value: this connection was never open
  if (isOpen() || last == std::chrono::system_clock::time_point{}) {
    return std::nullopt;
  }
  return last;
}

bool Connection::interrogation(std::uint_fast16_t commonAddress,
                               CS101_CauseOfTransmission cause,
                               CS101_QualifierOfInterrogation qualifier,
                               const bool wait_for_response) {
  Module::ScopedGilRelease const scoped("Connection.interrogation");

  // no user data on a stopped connection (IEC 60870-5-104 5.3)
  if (!isStarted())
    return false;

  if (qualifier < IEC60870_QOI_STATION || qualifier > IEC60870_QOI_GROUP_16)
    throw std::invalid_argument("Invalid qualifier " +
                                std::to_string(qualifier));

  refuseWaitInCallback("interrogation", wait_for_response);
  if (isOwnThread()) {
    return sendFromOwnThread(
        "interrogation", wait_for_response, [=](Connection &self) {
          self.interrogation(commonAddress, cause, qualifier, false);
        });
  }

  std::string const cmdId = std::to_string(commonAddress) + "-C_IC_NA_1-0";
  if (wait_for_response) {
    // with the global common address every station answers with its own
    // ACT_CON .. ACT_TERM (V3 plan D2): wait for all known stations
    const std::size_t stations =
        commonAddress == IEC60870_GLOBAL_COMMON_ADDRESS
            ? std::max<std::size_t>(1, getStations().size())
            : 0;
    prepareCommandSuccess(cmdId, COMMAND_AWAIT_CON_TERM);
    if (stations > 0) {
      std::lock_guard<Module::GilAwareMutex> const map_lock(
          expectedResponseMap_mutex);
      expectedTerminations[cmdId] = stations;
    }
  }

  std::unique_lock<Module::GilAwareMutex> lock(connection_mutex);
  bool const result = CS104_Connection_sendInterrogationCommand(
      connection, cause, commonAddress, qualifier);
  lock.unlock();

  if (wait_for_response) {
    if (result) {
      return awaitCommandSuccess(cmdId);
    }
    // result not required anymore, because no message was sent
    cancelCommandSuccess(cmdId);
  }
  return result;
}

bool Connection::counterInterrogation(
    const std::uint_fast16_t commonAddress,
    const CS101_CauseOfTransmission cause,
    const CS101_QualifierOfCounterInterrogation qualifier,
    const CS101_FreezeOfCounterInterrogation freeze,
    const bool wait_for_response) {
  Module::ScopedGilRelease const scoped("Connection.counterInterrogation");

  // no user data on a stopped connection (IEC 60870-5-104 5.3)
  if (!isStarted())
    return false;

  refuseWaitInCallback("counter_interrogation", wait_for_response);
  if (isOwnThread()) {
    return sendFromOwnThread(
        "counter_interrogation", wait_for_response, [=](Connection &self) {
          self.counterInterrogation(commonAddress, cause, qualifier, freeze,
                                    false);
        });
  }

  std::string const cmdId = std::to_string(commonAddress) + "-C_CI_NA_1-0";
  if (wait_for_response) {
    // a freeze or reset is confirmed by ACT_CON only, no ACT_TERM follows
    // (101 7.4.8); a read with the global common address waits for the
    // ACT_TERM of every known station (V3 plan D3)
    const bool read = freeze == CS101_FreezeOfCounterInterrogation::READ;
    const std::size_t stations =
        read && commonAddress == IEC60870_GLOBAL_COMMON_ADDRESS
            ? std::max<std::size_t>(1, getStations().size())
            : 0;
    prepareCommandSuccess(cmdId,
                          read ? COMMAND_AWAIT_CON_TERM : COMMAND_AWAIT_CON);
    if (stations > 0) {
      std::lock_guard<Module::GilAwareMutex> const map_lock(
          expectedResponseMap_mutex);
      expectedTerminations[cmdId] = stations;
    }
  }

  const auto qcc = static_cast<std::uint_fast8_t>(qualifier) |
                   (static_cast<std::uint_fast8_t>(freeze) << 6);

  std::unique_lock<Module::GilAwareMutex> lock(connection_mutex);
  bool const result = CS104_Connection_sendCounterInterrogationCommand(
      connection, cause, commonAddress, qcc);
  lock.unlock();

  if (wait_for_response) {
    if (result) {
      return awaitCommandSuccess(cmdId);
    }
    // result not required anymore, because no message was sent
    cancelCommandSuccess(cmdId);
  }
  return result;
}

bool Connection::clockSync(std::uint_fast16_t commonAddress,
                           const bool wait_for_response,
                           std::optional<Object::DateTime> dateTime) {
  Module::ScopedGilRelease const scoped("Connection.clockSync");

  // no user data on a stopped connection (IEC 60870-5-104 5.3)
  if (!isStarted())
    return false;

  refuseWaitInCallback("clock_sync", wait_for_response);
  if (isOwnThread()) {
    return sendFromOwnThread("clock_sync", wait_for_response,
                             [=](Connection &self) {
                               self.clockSync(commonAddress, false, dateTime);
                             });
  }

  // encode before anything is prepared: an out-of-range time raises; the
  // station is resolved now, UTC for the global address or an unknown station
  const auto station = getStation(commonAddress);
  const auto settings =
      station ? station->getTimeSettings() : Object::StationTime{};
  sCP56Time2a time{};
  settings.encode(dateTime.value_or(Object::DateTime::now()), time);

  std::string const cmdId = std::to_string(commonAddress) + "-C_CS_NA_1-0";
  if (wait_for_response) {
    prepareCommandSuccess(cmdId);
  }

  std::unique_lock<Module::GilAwareMutex> lock(connection_mutex);
  bool const result =
      CS104_Connection_sendClockSyncCommand(connection, commonAddress, &time);
  lock.unlock();

  if (wait_for_response) {
    if (result) {
      return awaitCommandSuccess(cmdId);
    }
    // result not required anymore, because no message was sent
    cancelCommandSuccess(cmdId);
  }
  return result;
}

bool Connection::resetProcess(const std::uint_fast16_t commonAddress,
                              const CS101_QualifierOfResetProcess qualifier,
                              const bool wait_for_response) {
  Module::ScopedGilRelease const scoped("Connection.resetProcess");

  // no user data on a stopped connection (IEC 60870-5-104 5.3)
  if (!isStarted())
    return false;

  refuseWaitInCallback("reset_process", wait_for_response);
  if (isOwnThread()) {
    return sendFromOwnThread(
        "reset_process", wait_for_response, [=](Connection &self) {
          self.resetProcess(commonAddress, qualifier, false);
        });
  }

  std::string const cmdId = std::to_string(commonAddress) + "-C_RP_NA_1-0";
  if (wait_for_response) {
    prepareCommandSuccess(cmdId);
  }

  auto io = ResetProcessCommand_create(nullptr, 0,
                                       static_cast<QualifierOfRPC>(qualifier));
  if (!io) {
    if (wait_for_response) {
      cancelCommandSuccess(cmdId);
    }
    return false;
  }

  std::unique_lock<Module::GilAwareMutex> lock(connection_mutex);
  bool const result = CS104_Connection_sendProcessCommandEx(
      connection, CS101_COT_ACTIVATION, commonAddress,
      reinterpret_cast<InformationObject>(io));
  lock.unlock();
  ResetProcessCommand_destroy(io);

  if (wait_for_response) {
    if (result) {
      return awaitCommandSuccess(cmdId);
    }
    // result not required anymore, because no message was sent
    cancelCommandSuccess(cmdId);
  }
  return result;
}

bool Connection::test(std::uint_fast16_t commonAddress, bool with_time,
                      const bool wait_for_response) {
  if (!with_time) {
    // type 104 is struck out in the interoperability list of IEC 60870-5-104
    // (9.5): a conforming server can never confirm it
    throw std::invalid_argument(
        "C_TS_NA_1 (test command without time tag) is not part of "
        "IEC 60870-5-104, use with_time=True");
  }
  Module::ScopedGilRelease const scoped("Connection.test");

  // no user data on a stopped connection (IEC 60870-5-104 5.3)
  if (!isStarted())
    return false;

  refuseWaitInCallback("test", wait_for_response);
  if (isOwnThread()) {
    return sendFromOwnThread("test", wait_for_response, [=](Connection &self) {
      self.test(commonAddress, with_time, false);
    });
  }

  std::string const cmdId = std::to_string(commonAddress) + "-C_TS_TA_1-0";
  if (wait_for_response) {
    prepareCommandSuccess(cmdId);
  }

  sCP56Time2a time{};
  from_time_point(&time, std::chrono::system_clock::now());

  std::unique_lock<Module::GilAwareMutex> lock(connection_mutex);
  bool const result = CS104_Connection_sendTestCommandWithTimestamp(
      connection, commonAddress, testSequenceCounter++, &time);
  lock.unlock();

  if (wait_for_response) {
    if (result) {
      return awaitCommandSuccess(cmdId);
    }
    // result not required anymore, because no message was sent
    cancelCommandSuccess(cmdId);
  }
  return result;
}

bool Connection::isAwaitActivationTermination() const {
  return awaitActivationTermination.load();
}

void Connection::setAwaitActivationTermination(const bool value) {
  awaitActivationTermination.store(value);
}

bool Connection::isAwaitSetpointTermination() const {
  return awaitSetpointTermination.load();
}

void Connection::setAwaitSetpointTermination(const bool value) {
  awaitSetpointTermination.store(value);
}

bool Connection::isAwaitBitstringTermination() const {
  return awaitBitstringTermination.load();
}

void Connection::setAwaitBitstringTermination(const bool value) {
  awaitBitstringTermination.store(value);
}

bool Connection::transmit(std::shared_ptr<Object::DataPoint> point,
                          const CS101_CauseOfTransmission cause,
                          const std::optional<bool> timestamp,
                          const std::uint_fast8_t originator) {
  // parameter of measured values: loaded with an activation, completed by
  // the ACT_CON, which carries the value in operation (101 7.4.9, E2)
  if (point->getInfo()->getCategory() == Object::InfoCategory::PARAMETER) {
    if (cause != CS101_COT_ACTIVATION) {
      throw std::invalid_argument("A parameter is loaded with cause "
                                  "ACTIVATION only");
    }
    auto message = Message::OutgoingMessage::create(point, false, timestamp);
    message->setCauseOfTransmission(cause);
    message->setOriginatorAddress(originator);
    return command(std::move(message), true, COMMAND_AWAIT_CON);
  }

  // is a supported control command?
  if (point->getInfo()->getCategory() != Object::InfoCategory::COMMAND) {
    throw std::invalid_argument("Invalid point type");
  }

  bool selectAndExecute = point->getCommandMode() == SELECT_AND_EXECUTE_COMMAND;
  // send select command
  if (selectAndExecute) {
    auto message = Message::OutgoingMessage::create(point, true, timestamp);
    message->setCauseOfTransmission(cause);
    message->setOriginatorAddress(originator);
    // Select success ?
    if (!command(std::move(message), true)) {
      return false;
    }
  }
  // send execute command

  auto message = Message::OutgoingMessage::create(point, false, timestamp);
  message->setCauseOfTransmission(cause);
  message->setOriginatorAddress(originator);

  // wait for ACT_TERM after ACT_CON (DEC-11): select-and-execute as in v2,
  // direct commands only if configured; set-points and bitstrings optional
  bool awaitTermination = selectAndExecute || awaitActivationTermination.load();
  switch (Transformer::withoutTimeTag(message->getType())) {
  case C_SE_NA_1:
  case C_SE_NB_1:
  case C_SE_NC_1:
    awaitTermination = awaitTermination && awaitSetpointTermination.load();
    break;
  case C_BO_NA_1:
    awaitTermination = awaitTermination && awaitBitstringTermination.load();
    break;
  default:
    break;
  }
  if (cause != CS101_COT_ACTIVATION) {
    // a deactivation is answered by DEACT_CON only
    awaitTermination = false;
  }
  return command(std::move(message), true,
                 awaitTermination ? COMMAND_AWAIT_CON_TERM : COMMAND_AWAIT_CON);
}

bool Connection::setPeriodicTransmission(
    std::shared_ptr<Object::DataPoint> point, const bool enabled,
    const bool wait_for_response) {
  auto station = point->getStation();
  if (!station) {
    throw std::invalid_argument("Station reference deleted");
  }
  const auto commonAddress = station->getCommonAddress();
  const auto ioa = point->getInformationObjectAddress();

  Module::ScopedGilRelease const scoped("Connection.setPeriodicTransmission");

  // no user data on a stopped connection (IEC 60870-5-104 5.3)
  if (!isStarted())
    return false;

  refuseWaitInCallback("set_periodic_transmission", wait_for_response);
  if (isOwnThread()) {
    return sendFromOwnThread(
        "set_periodic_transmission", wait_for_response, [=](Connection &self) {
          self.setPeriodicTransmission(point, enabled, false);
        });
  }

  std::string const cmdId =
      std::to_string(commonAddress) + "-P_AC_NA_1-" + std::to_string(ioa);
  if (wait_for_response) {
    prepareCommandSuccess(cmdId, enabled ? COMMAND_AWAIT_CON
                                         : COMMAND_AWAIT_DEACT_CON);
  }

  auto io = ParameterActivation_create(nullptr, static_cast<int>(ioa),
                                       IEC60870_QPA_DE_ACT_OBJECT_TRANSMISSION);
  if (!io) {
    if (wait_for_response) {
      cancelCommandSuccess(cmdId);
    }
    return false;
  }

  std::unique_lock<Module::GilAwareMutex> lock(connection_mutex);
  bool const result = CS104_Connection_sendProcessCommandEx(
      connection, enabled ? CS101_COT_ACTIVATION : CS101_COT_DEACTIVATION,
      commonAddress, reinterpret_cast<InformationObject>(io));
  lock.unlock();
  ParameterActivation_destroy(io);

  if (wait_for_response) {
    if (result) {
      return awaitCommandSuccess(cmdId);
    }
    cancelCommandSuccess(cmdId);
  }
  return result;
}

bool Connection::cancelSelection(std::shared_ptr<Object::DataPoint> point) {
  if (point->getInfo()->getCategory() != Object::InfoCategory::COMMAND ||
      point->getCommandMode() != SELECT_AND_EXECUTE_COMMAND) {
    throw std::invalid_argument("Only command points in SELECT_AND_EXECUTE "
                                "mode have a selection to cancel");
  }
  // the S/E bit is meaningless in DEACT frames (101 7.4.7); the message
  // encodes a private copy of the point's information
  auto message = Message::OutgoingMessage::create(point, false);
  message->setCauseOfTransmission(CS101_COT_DEACTIVATION);
  return command(std::move(message), true, COMMAND_AWAIT_DEACT_CON);
}

bool Connection::command(std::shared_ptr<Message::OutgoingMessage> message,
                         const bool wait_for_response,
                         const CommandProcessState state) {
  Module::ScopedGilRelease const scoped("Connection.command");

  // no user data on a stopped connection (IEC 60870-5-104 5.3)
  if (!isStarted())
    return false;

  refuseWaitInCallback("A command", wait_for_response);
  if (isOwnThread()) {
    return sendFromOwnThread(
        "A command", wait_for_response,
        [=](Connection &self) { self.command(message, false, state); });
  }

  std::string const cmdId = std::to_string(message->getCommonAddress()) + "-" +
                            TypeID_toString(message->getType()) + "-" +
                            std::to_string(message->getIOA());
  if (wait_for_response) {
    prepareCommandSuccess(cmdId, state);
  }

  std::unique_lock<Module::GilAwareMutex> lock(connection_mutex);
  bool result = false;
  if (const auto originator = message->getOriginatorAddress();
      originator != 0) {
    // an originator address of its own for this command (V3 plan I8):
    // lib60870 only knows the one of the connection
    if (CS101_ASDU asdu = CS101_ASDU_create(
            CS104_Connection_getAppLayerParameters(connection), false,
            message->getCauseOfTransmission(), originator,
            message->getCommonAddress(), false, false)) {
      CS101_ASDU_addInformationObject(asdu, message->getInformationObject());
      result = CS104_Connection_sendASDU(connection, asdu);
      CS101_ASDU_destroy(asdu);
    }
  } else {
    result = CS104_Connection_sendProcessCommandEx(
        connection, message->getCauseOfTransmission(),
        message->getCommonAddress(), message->getInformationObject());
  }
  lock.unlock();

  DEBUG_PRINT(Debug::Connection, "command SEND " + std::to_string(result));
  if (wait_for_response) {
    if (result) {
      return awaitCommandSuccess(cmdId);
    }
    // result not required anymore, because no message was sent
    cancelCommandSuccess(cmdId);
  }
  return result;
}

bool Connection::read(std::shared_ptr<Object::DataPoint> point,
                      const bool wait_for_response) {
  Module::ScopedGilRelease const scoped("Connection.read");

  // no user data on a stopped connection (IEC 60870-5-104 5.3)
  if (!isStarted())
    return false;

  refuseWaitInCallback("read", wait_for_response);
  if (isOwnThread()) {
    return sendFromOwnThread("read", wait_for_response, [=](Connection &self) {
      self.read(point, false);
    });
  }

  auto _station = point->getStation();
  if (!_station) {
    std::cerr << "[c104.Connection.read] Cannot get station from point"
              << std::endl;
    return false;
  }
  auto ca = _station->getCommonAddress();
  auto ioa = point->getInformationObjectAddress();

  std::string const cmdId =
      std::to_string(ca) + "-C_RD_NA_1-" + std::to_string(ioa);
  if (wait_for_response) {
    prepareCommandSuccess(cmdId, COMMAND_AWAIT_REQUEST);
  }

  std::unique_lock<Module::GilAwareMutex> lock(connection_mutex);
  bool const result = CS104_Connection_sendReadCommand(connection, ca, ioa);
  lock.unlock();

  if (wait_for_response) {
    if (result) {
      return awaitCommandSuccess(cmdId);
    }
    // result not required anymore, because no message was sent
    cancelCommandSuccess(cmdId);
  }
  return result;
}

/* Callback handler to log sent or received messages (optional) */
void Connection::rawMessageHandler(void *parameter, uint_fast8_t *msg,
                                   const int msgSize, const bool sent) {
  std::chrono::steady_clock::time_point begin;
  bool const debug = DEBUG_TEST(Debug::Connection);
  if (debug) {
    begin = std::chrono::steady_clock::now();
  }

  // lib60870 calls this handler from its own thread: no exception may escape
  // into C, neither from the message copy and the task scheduling it drives
  // nor from the diagnostics below (SECURITY.md M13)
  try {
    // ~Connection() / ~Client() must not join this thread, see
    // Module::ScopedThreadOwner. Keyed by parameter and declared before
    // instance, so the marker is still active when the shared_ptr is
    // released at the end of scope.
    Module::ScopedThreadOwner const owner(parameter);
    const auto instance = getInstance(parameter);
    // the client stays known to this thread when a callback removes the
    // connection from it: Client.stop() must still refuse to wait for us
    Module::ScopedThreadOwner const clientOwner(
        instance ? instance->getClientThreadTag() : nullptr);
    if (!instance) {
      DEBUG_PRINT(Debug::Connection, "Ignore raw message in shutdown");
      return;
    }

    if (sent) {
      instance->onSendRaw(msg, msgSize);
    } else {
      instance->onReceiveRaw(msg, msgSize);
    }

    if (debug) {
      DEBUG_PRINT_CONDITION(true, Debug::Connection,
                            "raw_message_handler] Stats | TOTAL " +
                                TICTOCNOW(begin));
    }
  } catch (const std::exception &e) {
    printContainedFailure("raw_message_handler", "Cannot forward raw message",
                          e.what());
  } catch (...) {
    printContainedFailure("raw_message_handler", "Cannot forward raw message",
                          nullptr);
  }
}

void Connection::connectionHandler(void *parameter, CS104_Connection connection,
                                   CS104_ConnectionEvent event) {
  // NEEDS TO BE THREAD SAFE!
  // For CS104 the address parameter has to be ignored
  // NEEDS TO BE ABSOLUTELY NON_BLOCKING
  std::chrono::steady_clock::time_point begin;
  bool const debug = DEBUG_TEST(Debug::Connection);
  if (debug) {
    begin = std::chrono::steady_clock::now();
  }

  // lib60870 calls this handler from its own thread: no exception may escape
  // into C, neither from the state transitions and the task scheduling they
  // drive nor from the diagnostics below (SECURITY.md M13)
  try {
    // ~Connection() / ~Client() must not join this thread, see
    // Module::ScopedThreadOwner. Keyed by parameter and declared before
    // instance, so the marker is still active when the shared_ptr is
    // released at the end of scope.
    Module::ScopedThreadOwner const owner(parameter);
    const auto instance = getInstance(parameter);
    // the client stays known to this thread when a callback removes the
    // connection from it: Client.stop() must still refuse to wait for us
    Module::ScopedThreadOwner const clientOwner(
        instance ? instance->getClientThreadTag() : nullptr);
    if (!instance) {
      DEBUG_PRINT(Debug::Connection, "Ignore connection event " +
                                         ConnectionEvent_toString(event) +
                                         " in shutdown");
      return;
    }

    switch (event) {
    case CS104_CONNECTION_OPENED: {
      instance->setOpen();
      break;
    }
    case CS104_CONNECTION_FAILED:
    case CS104_CONNECTION_CLOSED: {
      instance->setClosed();
      break;
    }
    case CS104_CONNECTION_STARTDT_CON_RECEIVED: {
      instance->setMuted(false);
      break;
    }
    case CS104_CONNECTION_STOPDT_CON_RECEIVED: {
      instance->setMuted(true);
      break;
    }
    }

    if (debug) {
      DEBUG_PRINT_CONDITION(true, Debug::Connection,
                            "connection_handler] Connection " +
                                ConnectionEvent_toString(event) + " to " +
                                instance->getConnectionString() + " | TOTAL " +
                                TICTOCNOW(begin));
    }
  } catch (const std::exception &e) {
    printContainedFailure("connection_handler", "Cannot apply connection event",
                          e.what());
  } catch (...) {
    printContainedFailure("connection_handler", "Cannot apply connection event",
                          nullptr);
  }
}

void Connection::setOnReceiveAsduCallback(py::object &callable) {
  py_onReceiveAsdu.reset(callable);
}

bool Connection::sendLater(std::function<void(Connection &)> work) {
  const auto owner = getClient();
  if (!owner) {
    return false;
  }
  std::weak_ptr<Connection> weakSelf = shared_from_this();
  owner->scheduleTask([weakSelf, work = std::move(work)]() {
    if (const auto self = weakSelf.lock()) {
      work(*self);
    }
  });
  return true;
}

void Connection::refuseWaitInCallback(const char *name,
                                      const bool wait_for_response) {
  if (wait_for_response && Module::CallbackScope::active()) {
    throw std::runtime_error(
        std::string(name) +
        " cannot wait for the response in a callback: the callback blocks "
        "the thread that called it until the response or the timeout. Call "
        "it from another thread, or with wait_for_response=False where the "
        "call has this parameter");
  }
}

bool Connection::sendFromOwnThread(const char *name,
                                   const bool wait_for_response,
                                   std::function<void(Connection &)> work) {
  if (wait_for_response) {
    throw std::runtime_error(
        std::string(name) +
        " cannot wait for the response in a callback: the callback blocks "
        "the thread that receives it. Call it from another thread, or with "
        "wait_for_response=False where the call has this parameter");
  }
  return sendLater(std::move(work));
}

bool Connection::sendAsdu(const std::string &data) {
  Module::ScopedGilRelease const scoped("Connection.send_asdu");
  sCS101_StaticASDU buffer;
  if (isOwnThread()) {
    // called from a callback of a connection: see sendLater. Without
    // connection_mutex: lib60870 holds its state lock here, and a sender on
    // another thread waits for that lock with connection_mutex held
    asduFromBytes(buffer, CS104_Connection_getAppLayerParameters(connection),
                  data);
    return isOpen() &&
           sendLater([data](Connection &self) { self.sendAsdu(data); });
  }
  std::lock_guard<Module::GilAwareMutex> const lock(connection_mutex);
  // only the length is checked: the content is the caller's business
  const auto asdu = asduFromBytes(
      buffer, CS104_Connection_getAppLayerParameters(connection), data);
  if (!isOpen()) {
    return false;
  }
  return CS104_Connection_sendASDU(connection, asdu);
}

bool Connection::sendRaw(const std::string &frame) {
  if (frame.empty() || frame.size() > MAX_RAW_FRAME_SIZE) {
    throw std::invalid_argument("A raw frame has 1 to " +
                                std::to_string(MAX_RAW_FRAME_SIZE) +
                                " octets, got " + std::to_string(frame.size()));
  }
  Module::ScopedGilRelease const scoped("Connection.send_raw");
  if (isOwnThread()) {
    // called from a callback of a connection: see sendLater
    return isOpen() &&
           sendLater([frame](Connection &self) { self.sendRaw(frame); });
  }
  std::lock_guard<Module::GilAwareMutex> const lock(connection_mutex);
  if (!isOpen()) {
    return false;
  }
  // lib60870 takes a mutable buffer and does not change it
  std::string buffer(frame);
  const auto size = static_cast<int>(buffer.size());
  return CS104_Connection_sendMessage(
             connection, reinterpret_cast<uint8_t *>(buffer.data()), size) ==
         size;
}

bool Connection::asduHandler(void *parameter, int address, CS101_ASDU asdu) {
  std::chrono::steady_clock::time_point begin;
  bool const debug = DEBUG_TEST(Debug::Connection);
  if (debug) {
    begin = std::chrono::steady_clock::now();
  }
  bool handled = false;

  // lib60870 calls this handler from its own thread: no exception may escape
  // into C, neither from the message handling and the task scheduling it
  // drives nor from the diagnostics below. The marker and the instance lookup
  // are contained too, they allocate and copy (SECURITY.md M13)
  try {
    // ~Connection() / ~Client() must not join this thread, see
    // Module::ScopedThreadOwner. Keyed by parameter and declared before
    // instance, so the marker is still active when the shared_ptr is
    // released at the end of scope.
    Module::ScopedThreadOwner const owner(parameter);
    // lib60870 holds the state lock of this connection until the handler
    // returns: every connection defers its sends and closes on this thread,
    // see isOwnThread()
    Module::ScopedThreadOwner const handlerOwner(&asduHandlerTag);
    const auto instance = getInstance(parameter);
    // the client stays known to this thread when a callback removes the
    // connection from it: Client.stop() must still refuse to wait for us
    Module::ScopedThreadOwner const clientOwner(
        instance ? instance->getClientThreadTag() : nullptr);
    if (!instance) {
      DEBUG_PRINT_CONDITION(debug, Debug::Connection,
                            "asdu_handler] Drop message: Connection removed");
      return false;
    }

    const auto client = instance->getClient();
    if (!client || !client->isRunning()) {
      throw std::runtime_error("Client not running");
    }

    if (!instance->isOpen()) {
      throw std::runtime_error("Connection not OPEN to " +
                               instance->getConnectionString());
    }

    const auto parameters =
        CS104_Connection_getAppLayerParameters(instance->connection);

    // on_receive_asdu sees every ASDU first and may claim it (V3 plan I5)
    if (instance->py_onReceiveAsdu.is_set()) {
      const auto data = asduBytes(asdu, parameters);
      DEBUG_PRINT_CONDITION(debug, Debug::Connection,
                            "CALLBACK on_receive_asdu");
      Module::ScopedGilAcquire const scoped("Connection.on_receive_asdu");
      // a raising handler or an invalid return value claims nothing
      if (instance->py_onReceiveAsdu.call(instance, py::bytes(data))
              .value_or(false)) {
        return true;
      }
    }

    // file transfer (types 120..127) has its own state machine (V3 plan F2);
    // the raw octet: a peer may send any value, an enum load would be UB
    const auto rawType = rawTypeId(asdu, parameters);
    if (rawType >= static_cast<unsigned>(F_FR_NA_1) &&
        rawType <= static_cast<unsigned>(F_SC_NB_1)) {
      instance->handleFileAsdu(asdu);
      return true;
    }

    // decode time tags in the addressed station's timezone (V3 plan DEC-5)
    const auto known = instance->getStation(CS101_ASDU_getCA(asdu));
    auto message = Remote::Message::IncomingMessage::create(
        asdu, parameters,
        known ? known->getTimeSettings() : Object::StationTime{});

    if (!message->isValidCauseOfTransmission()) {
      instance->onUnexpectedMessage(message, INVALID_COT);
      // accept invalid COT for compatibility reason
      // todo evaluate future behavior
      // throw std::domain_error("Invalid cause of transmission");
    }

    IEC60870_5_TypeID const type = message->getType();
    CS101_CauseOfTransmission const cot = message->getCauseOfTransmission();
    std::uint_fast16_t commonAddress = message->getCommonAddress();

    std::shared_ptr<Object::Station> station{};

    if (commonAddress != IEC60870_GLOBAL_COMMON_ADDRESS) {
      station = instance->getStation(commonAddress);
      if (!station) {
        // accept station via callback?
        client->onNewStation(instance, commonAddress);
        station = instance->getStation(commonAddress);
        if (station) {
          // on_new_station may have set the station's timezone
          message = Remote::Message::IncomingMessage::create(
              asdu, parameters, station->getTimeSettings());
        }
      }
    }

    // monitoring message
    if (type < C_SC_NA_1) {
      if (!station) {
        instance->onUnexpectedMessage(message, UNKNOWN_CA);
        throw std::domain_error("Unknown station");
      }

      while (message->next()) {
        if (!message->getInformationObject()) {
          // lib60870 could not decode this element (truncated / malformed);
          // IOA reads as 0 then. Do not let a peer auto-create a point from
          // garbage.
          throw std::domain_error("Malformed information object");
        }
        auto point = station->getPoint(message->getIOA());
        if (!point) {
          // accept point via callback?
          client->onNewPoint(station, message->getIOA(), type);
          point = station->getPoint(message->getIOA());
        }
        if (!point) {
          // can only be reached if point was not added in on_new_point callback
          instance->onUnexpectedMessage(message, UNKNOWN_IOA);
          throw std::domain_error("Unknown point");
        }
        // same information class, with or without time tag: the same
        // object may arrive in both forms (101 7.2.1.1 table 15); a magic
        // point takes every class (V3 plan I3)
        if (!point->isMagic() && !point->matchesType(type, true)) {
          instance->onUnexpectedMessage(message, MISMATCHED_TYPE_ID);
          throw std::domain_error("Mismatched TypeID");
        }
        // test frames reach on_receive, the value only if accepted (E5)
        point->onReceive(message, !message->isTest() ||
                                      instance->acceptTestFrames.load());
        handled = true;
      }

      // read command success — called after onReceive so the value is stored
      // before the waiting thread (read()) is notified
      if (cot == CS101_COT_REQUEST) {
        instance->setCommandSuccess(message);
      }
    }

    // End of initialization
    if (M_EI_NA_1 == type) {
      if (!station) {
        instance->onUnexpectedMessage(message, UNKNOWN_CA);
        throw std::domain_error("Unknown station");
      }

      const auto io = reinterpret_cast<EndOfInitialization>(
          message->getInformationObject());
      if (!io) {
        // IncomingMessage rejects zero-object ASDUs, guard anyway
        throw std::domain_error("Missing information object");
      }
      // raw octet: a C++ enum cannot hold every COI value; the callback runs
      // first, then the configured initialization is repeated (DEC-12)
      instance->handleEndOfInitialization(station,
                                          EndOfInitialization_getCOI(io));
      handled = true;
    }

    // parameter of measured values: the ACT_CON and the interrogation
    // carry the value in operation (101 7.4.9, V3 plan E2)
    if (type >= P_ME_NA_1 && type <= P_ME_NC_1) {
      if (!station) {
        instance->onUnexpectedMessage(message, UNKNOWN_CA);
        throw std::domain_error("Unknown station");
      }
      const bool interrogated = cot >= CS101_COT_INTERROGATED_BY_STATION &&
                                cot <= CS101_COT_INTERROGATED_BY_GROUP_16;
      // an interrogation reply may carry several parameters
      while (message->next()) {
        if (!message->getInformationObject()) {
          throw std::domain_error("Malformed information object");
        }
        auto point = station->getPoint(message->getIOA());
        if (!point && interrogated) {
          client->onNewPoint(station, message->getIOA(), type);
          point = station->getPoint(message->getIOA());
        }
        if (!point) {
          instance->onUnexpectedMessage(message, UNKNOWN_IOA);
          throw std::domain_error("Unknown point");
        }
        if (!point->isMagic() && !point->matchesType(type, false)) {
          instance->onUnexpectedMessage(message, MISMATCHED_TYPE_ID);
          throw std::domain_error("Mismatched TypeID");
        }
        if (interrogated || cot == CS101_COT_ACTIVATION_CON) {
          point->onReceive(message, !message->isTest() ||
                                        instance->acceptTestFrames.load());
        }
      }
      // after onReceive: the waiting transmit() sees the value in operation
      instance->setCommandSuccess(message);
      handled = true;
    }

    // parameter activation: ACT_CON, DEACT_CON or a negative mirror (E3)
    if (P_AC_NA_1 == type) {
      instance->setCommandSuccess(message);
      handled = true;
    }

    // command response
    if (type < P_ME_NA_1) {
      instance->setCommandSuccess(message);
      handled = true;
    }

    if (!handled) {
      instance->onUnexpectedMessage(message, INVALID_TYPE_ID);
    }

    if (debug) {
      DEBUG_PRINT_CONDITION(
          true, Debug::Connection,
          "asduHandler] Report Stats | Handled " + bool_toString(handled) +
              " | Type " + std::string(TypeID_toString(type)) + " | CA " +
              std::to_string(commonAddress) + " | TOTAL " + TICTOCNOW(begin));
    }

  } catch (const std::bad_alloc &) {
    // an allocation or scheduling failure is not a peer protocol fault, so it
    // is reported even without debug enabled
    printContainedFailure("asdu_handler", "Drop message: allocation failed",
                          nullptr);
  } catch (const std::exception &e) {
    // the debug print builds a string and may allocate: contain it, a
    // diagnostic must never throw out of the catch path of a C callback
    try {
      DEBUG_PRINT_CONDITION(debug, Debug::Connection,
                            "asdu_handler] Drop message: " +
                                std::string(e.what()));
    } catch (...) {
    }
  } catch (...) {
    printContainedFailure("asdu_handler", "Drop message", nullptr);
  }

  // a dropped message is reported to lib60870 as not handled
  return handled;
}
