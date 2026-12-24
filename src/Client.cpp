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
 * @file Client.cpp
 * @brief operate a scada unit
 *
 * @package iec104-python
 * @namespace
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include <algorithm>
#include <new>

#include "Client.h"

#include "module/ScopedGilAcquire.h"
#include "module/ScopedGilRelease.h"
#include "module/ThreadOwner.h"
#include "remote/Helper.h"

using namespace Remote;
using namespace std::chrono_literals;

Client::Client(const std::uint_fast16_t tick_rate_ms,
               const std::uint_fast16_t timeout_ms,
               std::shared_ptr<Remote::TransportSecurity> transport_security)
    : tickRate_ms(tick_rate_ms), commandTimeout_ms(timeout_ms),
      security(std::move(transport_security)) {
  if (tickRate_ms < 50)
    throw std::range_error("tickRate_ms must be 50 or greater");
  if (security) {
    // freeze the configuration now, as documented, instead of at the first
    // add_connection(); also rejects a half-loaded own certificate early
    security->get(Remote::TransportSecurity::Role::CLIENT);
  }
  DEBUG_PRINT(Debug::Client, "Created");
}

Client::~Client() {
  // The last reference may have been dropped by a python callback, so this
  // can run on a connection's receive thread (on_new_station, on_new_point,
  // on_station_initialized) or on the run thread itself. Neither may be
  // joined from itself, see Module::ScopedThreadOwner.
  bool const onRunThread =
      runThread && runThread->get_id() == std::this_thread::get_id();
  // On a connection's receive thread (or a TLS event thread) the run thread
  // must not be joined either: it may be inside that connection's close()
  // (connect/disconnect task), which joins this very thread -> deadlock, or
  // inside interrogation()/clockSync() waiting for a response this thread
  // would deliver.
  // receiveThreadTag: a receive thread of a connection that was removed from
  // this client meanwhile is not found in the list below
  // The same holds inside every other python callback: the run thread may
  // run a callback that waits for the thread of that callback
  bool onConnectionThread =
      Module::ScopedThreadOwner::isCurrentThreadOwnedBy(&receiveThreadTag) ||
      Module::CallbackScope::active();
  if (!onRunThread && !onConnectionThread) {
    for (auto &c : getConnections()) {
      if (Module::ScopedThreadOwner::isCurrentThreadOwnedBy(
              c->getCallbackKey())) {
        onConnectionThread = true;
        break;
      }
    }
  }

  enabled.store(false);
  if (onRunThread || onConnectionThread) {
    // thread_run() only uses the shared loop state: it finishes the current
    // task, sees the inactive loop and leaves without touching this client
    loop->active.store(false);
    { std::lock_guard<std::mutex> const lock(loop->mutex); }
    loop->wait.notify_all();
    if (runThread) {
      runThread->detach();
      delete runThread;
      runThread = nullptr;
    }
  } else {
    // the run thread may be waiting for the GIL inside a python callback, so
    // it must be joined without holding it (pybind11 destroys with the GIL)
    Module::ScopedGilRelease const scoped("Client.destroy");
    stopRunThread();
  }

  // close all connections; the one whose receive thread we are running on
  // cannot be closed here (CS104_Connection_close() would self-join), it is
  // closed on a neutral thread once the handler returned
  Remote::ConnectionVector deferred;
  {
    Module::ScopedGilRelease const scoped("Client.destroy");
    // not under connections_mutex, see reconnectAll()
    Remote::ConnectionVector closing;
    {
      std::lock_guard<Module::GilAwareMutex> const con_lock(connections_mutex);
      closing.swap(connections);
    }
    for (auto &c : closing) {
      if (Module::ScopedThreadOwner::isCurrentThreadOwnedBy(
              c->getCallbackKey())) {
        deferred.push_back(c);
      } else {
        c->disconnect();
      }
    }
  }
  if (!deferred.empty()) {
    std::thread([deferred = std::move(deferred)]() mutable {
      for (auto &c : deferred) {
        c->disconnect();
      }
      // may run ~Connection() here, on a thread lib60870 can be joined from
      deferred.clear();
    }).detach();
  }

  DEBUG_PRINT(Debug::Client, "Removed");
}

void Client::start() {
  Module::ScopedGilRelease const scoped("Client.start");
  // a concurrent stop() must not interleave: it could join/delete the same
  // std::thread twice or leave the client enabled without run thread
  const auto lifecycle = lockLifecycle("Client.start()");

  bool expected = false;
  if (!enabled.compare_exchange_strong(expected, true)) {
    DEBUG_PRINT(Debug::Client, "start] Already running");
    return;
  }

  if (!runThread) {
    loop->active.store(true);
    runThread = new std::thread(&Client::thread_run,
                                static_cast<const void *>(this), loop);
  }

  std::weak_ptr<Client> weakSelf =
      shared_from_this(); // Weak reference to `this`
  schedulePeriodicTask(
      [weakSelf]() {
        auto self = weakSelf.lock();
        if (!self)
          return; // Prevent running if `this` was destroyed

        self->scheduleDataPointTimer();
      },
      tickRate_ms);

  // not under connections_mutex: connect() may join a receive thread, and a
  // callback on that thread may ask the client for its connections
  for (auto &c : getConnections()) {
    c->connect();
  }

  DEBUG_PRINT(Debug::Client, "start] Started");
}

void Client::stopRunThread() {
  loop->active.store(false);
  // pass through the mutex so that the run thread is either before its
  // predicate check or blocked in wait(), then wake it. Notify
  // unconditionally, a fresh thread may not have reached its loop yet.
  { std::lock_guard<std::mutex> const lock(loop->mutex); }
  loop->wait.notify_all();

  if (runThread) {
    runThread->join();
    delete runThread;
    runThread = nullptr;
  }
}

bool Client::isCallbackThread() const {
  if (Module::ScopedThreadOwner::isCurrentThreadOwnedBy(this) ||
      Module::ScopedThreadOwner::isCurrentThreadOwnedBy(&receiveThreadTag)) {
    return true;
  }
  for (auto &c : getConnections()) {
    if (Module::ScopedThreadOwner::isCurrentThreadOwnedBy(
            c->getCallbackKey())) {
      return true;
    }
  }
  return false;
}

std::unique_lock<std::mutex> Client::lockLifecycle(const char *name) {
  if (!isCallbackThread()) {
    return std::unique_lock<std::mutex>(lifecycle_mutex);
  }
  // a callback of this client: stop() on another thread holds the lifecycle
  // lock while it waits for the thread this callback runs on
  std::unique_lock<std::mutex> lock(lifecycle_mutex, std::try_to_lock);
  if (!lock.owns_lock()) {
    throw std::runtime_error(
        std::string(name) +
        " cannot be called from a callback of this client while the client "
        "is being started or stopped");
  }
  return lock;
}

void Client::stop() {
  // stop() joins the run thread and closes every connection, which joins the
  // receive threads: from a callback on one of them it would wait for itself
  // (SECURITY.md M2)
  if (isCallbackThread()) {
    throw std::runtime_error(
        "Client.stop() cannot be called from a callback of this client, it "
        "would wait for the thread the callback is running on; call it from "
        "another thread");
  }
  // a callback of another object: stop() waits for threads whose callbacks
  // may wait for the thread of this callback in the same way
  if (Module::CallbackScope::active()) {
    throw std::runtime_error(
        "Client.stop() cannot be called from a callback, it waits for the "
        "threads of the client while the callback blocks its own thread; "
        "call it from another thread");
  }

  Module::ScopedGilRelease const scoped("Client.stop");
  std::lock_guard<std::mutex> const lifecycle(lifecycle_mutex);

  // stop active connection management first
  bool expected = true;
  if (!enabled.compare_exchange_strong(expected, false)) {
    DEBUG_PRINT(Debug::Client, "stop] Already stopped");
    return;
  }

  // an initialization on the run thread waits for responses: wake it, and
  // every other waiting call, instead of joining for a command timeout
  for (auto &c : getConnections()) {
    c->abortForStop();
  }

  stopRunThread();

  // stop all connections
  disconnectAll();

  DEBUG_PRINT(Debug::Client, "stop] Stopped");
}

void Client::stopAllForShutdown() {
  std::vector<std::shared_ptr<Client>> clients;
  for (auto &connection : Remote::Connection::getAllInstances()) {
    if (auto client = connection->getClient()) {
      if (std::find(clients.begin(), clients.end(), client) == clients.end()) {
        clients.push_back(std::move(client));
      }
    }
  }
  for (auto &client : clients) {
    try {
      client->stop();
    } catch (...) {
      // best effort at exit
    }
  }
  // a connection removed from its client inside one of its own callbacks may
  // still run that callback: wait for its receive thread before the
  // interpreter is finalized underneath it
  for (auto &connection : Remote::Connection::getAllInstances()) {
    if (!connection->getClient()) {
      try {
        connection->disconnect();
      } catch (...) {
        // best effort at exit
      }
    }
  }
  Module::ScopedGilRelease const scoped("Client.stopAllForShutdown");
  clients.clear();
}

bool Client::isRunning() { return enabled; }

void Client::setOriginatorAddress(uint_fast8_t address) {
  std::uint_fast8_t const prev = originatorAddress.exchange(address);
  if (prev != address) {
    // iterate a snapshot taken under connections_mutex: a concurrent
    // add_connection()/remove_connection() must not invalidate the loop, and
    // Connection::setOriginatorAddress() takes its own lock (no nesting)
    for (auto &c : getConnections()) {
      if (c->getOriginatorAddress() == prev) {
        c->setOriginatorAddress(address);
      }
    }
    DEBUG_PRINT(Debug::Client,
                "set_originator_address] prev: " + std::to_string(prev) +
                    " | new: " + std::to_string(address));
  }
}

std::uint_fast8_t Client::getOriginatorAddress() const {
  return originatorAddress.load();
}

bool Client::hasConnections() const {
  std::lock_guard<Module::GilAwareMutex> const lock(connections_mutex);

  return !connections.empty();
}

bool Client::hasOpenConnections() const {
  std::lock_guard<Module::GilAwareMutex> const lock(connections_mutex);
  for (auto &c : connections) {
    if (c->isOpen()) {
      return true;
    }
  }
  return false;
}

std::uint_fast8_t Client::getOpenConnectionCount() const {
  std::uint_fast8_t count = 0;
  std::lock_guard<Module::GilAwareMutex> const lock(connections_mutex);
  for (auto &c : connections) {
    if (c->isOpen()) {
      count++;
    }
  }
  return count;
}

bool Client::hasActiveConnections() const {
  std::lock_guard<Module::GilAwareMutex> const lock(connections_mutex);
  for (auto &c : connections) {
    if (ConnectionState::OPEN == c->getState()) {
      return true;
    }
  }
  return false;
}

std::uint_fast8_t Client::getActiveConnectionCount() const {
  std::uint_fast8_t count = 0;
  std::lock_guard<Module::GilAwareMutex> const lock(connections_mutex);
  for (auto &c : connections) {
    if (ConnectionState::OPEN == c->getState()) {
      count++;
    }
  }
  return count;
}

Remote::ConnectionVector Client::getConnections() const {
  std::lock_guard<Module::GilAwareMutex> const lock(connections_mutex);

  return connections;
}

bool Client::hasConnection(const std::string &ip,
                           const std::uint_fast16_t port) {
  return nullptr != getConnection(ip, port).get();
}

std::shared_ptr<Remote::Connection>
Client::getConnection(const std::string &ip, const std::uint_fast16_t port) {
  std::string const conStr = Remote::connectionStringFormatter(ip, port);
  return getConnectionFromString(conStr);
}

std::shared_ptr<Remote::Connection>
Client::getConnectionFromString(const std::string &connectionString) {
  std::lock_guard<Module::GilAwareMutex> const lock(connections_mutex);
  for (auto &c : connections) {
    if (c->getConnectionString() == connectionString) {
      return c;
    }
  }

  return {nullptr};
}

std::shared_ptr<Remote::Connection>
Client::getConnectionFromCommonAddress(const std::uint_fast16_t commonAddress) {
  std::lock_guard<Module::GilAwareMutex> const lock(connections_mutex);
  for (auto &c : connections) {
    if (c->hasStation(commonAddress)) {
      return c;
    }
  }

  return {nullptr};
}

std::shared_ptr<Remote::Connection>
Client::addConnection(const std::string &ip, const uint_fast16_t port,
                      const ConnectionInit init,
                      const std::optional<std::string> &local_ip,
                      const std::uint_fast16_t local_port) {
  std::string const conStr = Remote::connectionStringFormatter(ip, port);

  // check and insert under the same lock, concurrent calls must not add the
  // same connection twice
  std::lock_guard<Module::GilAwareMutex> const lock(connections_mutex);
  for (const auto &c : connections) {
    if (c->getConnectionString() == conStr) {
      std::cerr << "[c104.Client] add_connection] Connection already exists"
                << std::endl;
      return {nullptr};
    }
  }

  DEBUG_PRINT(Debug::Client,
              "add_connection] IP " + ip + " | PORT " + std::to_string(port));

  auto connection = Remote::Connection::create(
      shared_from_this(), ip, port, commandTimeout_ms, init, security,
      originatorAddress.load());
  if (local_ip.has_value() || local_port > 0) {
    // bind before the first connect (G3); a port alone binds any address
    connection->setLocalAddress(local_ip.value_or("0.0.0.0"), local_port);
  }
  connections.push_back(connection);

  return connection;
}

bool Client::removeConnection(const std::string &ip,
                              const std::uint_fast16_t port) {
  std::string const conStr = Remote::connectionStringFormatter(ip, port);

  std::shared_ptr<Remote::Connection> removed;
  {
    std::lock_guard<Module::GilAwareMutex> const lock(connections_mutex);
    const auto it = std::ranges::find_if(connections, [&conStr](const auto &c) {
      return c->getConnectionString() == conStr;
    });
    if (it == connections.end()) {
      return false;
    }
    removed = *it;
    connections.erase(it);
  }

  DEBUG_PRINT(Debug::Client, "remove_connection] IP " + ip + " | PORT " +
                                 std::to_string(port));

  // outside the lock: closing joins the receive thread, which may need it
  removed->detach();
  return true;
}

void Client::addRedundancyGroup(
    const std::vector<std::shared_ptr<Remote::Connection>> &members) {
  if (members.size() < 2) {
    throw std::invalid_argument(
        "A redundancy group needs at least two connections");
  }
  Module::ScopedGilRelease const scoped("Client.add_redundancy_group");
  const auto lifecycle = lockLifecycle("Client.add_redundancy_group()");
  if (enabled.load()) {
    throw std::runtime_error(
        "Redundancy groups can only be added while the client is stopped");
  }
  std::lock_guard<Module::GilAwareMutex> const lock(connections_mutex);
  for (std::size_t i = 0; i < members.size(); ++i) {
    const auto &member = members[i];
    if (!member ||
        std::ranges::find(connections, member) == connections.end()) {
      throw std::invalid_argument(
          "A redundancy group takes connections of this client only");
    }
    for (std::size_t j = 0; j < i; ++j) {
      if (members[j] == member) {
        throw std::invalid_argument(
            "Connection " + member->getConnectionString() + " is listed twice");
      }
    }
    if (member->getRedundancyGroup()) {
      throw std::invalid_argument("Connection " +
                                  member->getConnectionString() +
                                  " is already in a redundancy group");
    }
    if (member->getInit() == INIT_MUTED) {
      throw std::invalid_argument(
          "Connection " + member->getConnectionString() +
          " uses Init.MUTED, the group decides which member is started");
    }
    if (member->getState() != CLOSED) {
      throw std::invalid_argument("Connection " +
                                  member->getConnectionString() +
                                  " must be closed to join a redundancy group");
    }
  }

  auto group = std::make_shared<Remote::RedundancyGroup>();
  group->client = shared_from_this();
  for (const auto &member : members) {
    group->members.push_back(member);
  }
  for (const auto &member : members) {
    member->setRedundancyGroup(group);
  }
  redundancyGroups.push_back(std::move(group));
}

std::vector<std::vector<std::shared_ptr<Remote::Connection>>>
Client::getRedundancyGroups() const {
  std::vector<std::shared_ptr<Remote::RedundancyGroup>> groups;
  {
    std::lock_guard<Module::GilAwareMutex> const lock(connections_mutex);
    groups = redundancyGroups;
  }
  std::vector<std::vector<std::shared_ptr<Remote::Connection>>> result;
  for (const auto &group : groups) {
    std::vector<std::shared_ptr<Remote::Connection>> members;
    for (const auto &weak : group->members) {
      if (auto member = weak.lock()) {
        members.push_back(std::move(member));
      }
    }
    result.push_back(std::move(members));
  }
  return result;
}

void Client::reconnectAll() const {
  Module::ScopedGilRelease const scoped("Client.reconnectAll");

  // not under connections_mutex: disconnect() joins the receive thread, and
  // a callback on that thread may ask the client for its connections
  for (auto &c : getConnections()) {
    c->disconnect();
    c->connect();
  }
}

void Client::disconnectAll() const {
  Module::ScopedGilRelease const scoped("Client.disconnectAll");

  // not under connections_mutex, see reconnectAll()
  for (auto &c : getConnections()) {
    c->disconnect();
  }
}

void Client::setOnNewStationCallback(py::object &callable) {
  py_onNewStation.reset(callable);
}

void Client::onNewStation(std::shared_ptr<Remote::Connection> connection,
                          std::uint_fast16_t common_address) {
  if (py_onNewStation.is_set()) {
    DEBUG_PRINT(Debug::Client, "CALLBACK on_new_station");
    Module::ScopedGilAcquire const scoped("Client.on_new_station");
    py_onNewStation.call(shared_from_this(), std::move(connection),
                         common_address);
  } else {
    DEBUG_PRINT(Debug::Client,
                "CALLBACK on_new_station (default: add station)");
    // default behaviour; a peer that uses common address 0 or the global
    // address for its data gets no station, the frame counts as unknown
    if (common_address >= 1 &&
        common_address < IEC60870_GLOBAL_COMMON_ADDRESS) {
      connection->addStation(common_address);
    }
  }
}

void Client::setOnNewPointCallback(py::object &callable) {
  py_onNewPoint.reset(callable);
}

void Client::onNewPoint(std::shared_ptr<Object::Station> station,
                        std::uint_fast32_t io_address, IEC60870_5_TypeID type) {

  if (py_onNewPoint.is_set()) {
    DEBUG_PRINT(Debug::Client, "CALLBACK on_new_point");
    Module::ScopedGilAcquire const scoped("Client.on_new_point");
    py_onNewPoint.call(shared_from_this(), std::move(station), io_address,
                       type);
  } else {
    DEBUG_PRINT(Debug::Client, "CALLBACK on_new_point (default: add point)");
    // default behaviour
    try {
      station->addPoint(io_address, type, 0, std::nullopt);
    } catch (const std::exception &e) {
      DEBUG_PRINT(Debug::Client, "on_new_point] Failed to add point: " +
                                     std::string(e.what()));
    }
  }
}

void Client::setOnEndOfInitializationCallback(py::object &callable) {
  py_onEndOfInitialization.reset(callable);
}

void Client::onEndOfInitialization(std::shared_ptr<Object::Station> station,
                                   const std::uint8_t cause) {
  if (py_onEndOfInitialization.is_set()) {
    DEBUG_PRINT(Debug::Client, "CALLBACK on_station_initialized");
    Module::ScopedGilAcquire const scoped("Client.on_station_initialized");
    // COI (101 7.2.6.21): 0..127 plus bit 8 (initialization after a change
    // of local parameters); values without a c104.Coi name are passed as int
    py::object coi = py::int_(cause);
    if (cause <=
        static_cast<std::uint8_t>(CS101_CauseOfInitialization::REMOTE_RESET)) {
      coi = py::cast(static_cast<CS101_CauseOfInitialization>(cause));
    }
    py_onEndOfInitialization.call(shared_from_this(), std::move(station),
                                  std::move(coi));
  }
}

std::uint_fast16_t Client::getTickRate_ms() const { return tickRate_ms; }

void Client::scheduleDataPointTimer() {
  uint16_t counter = 0;
  auto now = std::chrono::steady_clock::now();

  for (const auto &c : getConnections()) {
    if (c->isOpen() && !c->isMuted()) {
      for (const auto &station : c->getStations()) {
        for (const auto &point : station->getPoints()) {
          auto next = point->nextTimerAt();
          if (next.has_value() && next.value() < now) {

            std::weak_ptr<Object::DataPoint> weakPoint =
                point; // Weak reference to `point`
            scheduleTask(
                [weakPoint]() {
                  auto self = weakPoint.lock();
                  if (!self)
                    return; // Prevent running if `point` was destroyed

                  self->onTimer();
                },
                counter++);
          }
        }
      }
    }
  }
}

void Client::schedulePeriodicTask(const std::function<void()> &task,
                                  std::int_fast32_t interval) {
  if (interval < 50) {
    throw std::out_of_range(
        "The interval for periodic tasks must be 50ms at minimum.");
  }

  std::weak_ptr<Client> weakSelf =
      shared_from_this(); // Weak reference to `this`

  auto periodicCallback = [weakSelf, task, interval]() {
    auto self = weakSelf.lock();
    if (!self)
      return; // Prevent running if `this` was destroyed

    // Schedule next execution
    self->schedulePeriodicTask(task, interval); // Reschedule itself

    task();
  };
  // Schedule first execution
  scheduleTask(periodicCallback, interval);

  loop->wait.notify_one();
}

std::size_t Client::getPendingTaskCount() const {
  std::lock_guard<std::mutex> const lock(loop->mutex);
  return loop->tasks.size();
}

std::size_t Client::runPendingTasksForTesting() {
  std::size_t executed = 0;
  while (true) {
    std::function<void()> task;
    {
      std::unique_lock<std::mutex> lock(loop->mutex);
      if (loop->tasks.empty() ||
          std::chrono::steady_clock::now() < loop->tasks.top().schedule_time) {
        break; // nothing due, scheduled tasks stay queued
      }
      task = loop->tasks.top().function;
      loop->tasks.pop();
    }

    // same containment as thread_run(): a throwing task must not abort the
    // drain, and the queue entry is already gone
    try {
      task();
    } catch (const std::exception &e) {
      std::cerr << "[c104.Client] testing] Task aborted: " << e.what()
                << std::endl;
    }
    ++executed;
  }
  return executed;
}

std::size_t Client::discardPendingTasksForTesting() {
  std::lock_guard<std::mutex> const lock(loop->mutex);
  std::size_t const discarded = loop->tasks.size();
  if (discarded > 0) {
    // same discard as thread_run() on stop: the destroyed std::functions
    // release the notification tokens they captured
    std::priority_queue<Task> empty;
    std::swap(loop->tasks, empty);
  }
  return discarded;
}

void Client::setTaskSchedulingFailureForTesting(bool enabled) {
  failTaskSchedulingForTesting.store(enabled);
}

void Client::scheduleTask(const std::function<void()> &task,
                          std::int_fast32_t delay) {
  if (failTaskSchedulingForTesting.load()) {
    // stands in for the allocation failure of the queue insertion below
    throw std::bad_alloc();
  }
  {
    std::lock_guard<std::mutex> lock(loop->mutex);
    if (delay < 0) {
      loop->tasks.push({task, std::chrono::steady_clock::time_point::min()});
    } else {
      loop->tasks.push({task, std::chrono::steady_clock::now() +
                                  std::chrono::milliseconds(delay)});
    }
  }

  loop->wait.notify_one();
}

void Client::thread_run(const void *ownerKey, std::shared_ptr<RunLoop> loop) {
  // marks this thread as the client's (the key is never dereferenced)
  Module::ScopedThreadOwner const owner(ownerKey);
  bool const debug = DEBUG_TEST(Debug::Client);
  // Only `loop` is used below, never the Client: ~Client() may detach this
  // thread and free the client while a task runs or while this thread waits.
  while (loop->active.load()) {
    std::function<void()> task;

    {
      std::unique_lock<std::mutex> lock(loop->mutex);
      // predicates re-check the state under the lock: a notify_all() from
      // stopRunThread() that fires before wait() is entered is not lost
      if (loop->tasks.empty()) {
        loop->wait.wait(lock, [&loop] {
          return !loop->active.load() || !loop->tasks.empty();
        });
        continue;
      }
      const auto top = loop->tasks.top();

      auto now = std::chrono::steady_clock::now();
      if (now >= top.schedule_time) {
        // time_point::min() is the "run immediately" sentinel (delay < 0);
        // subtracting it from now would overflow, so only measure the delay
        // for real scheduled times.
        auto const is_immediate =
            top.schedule_time == std::chrono::steady_clock::time_point::min();
        auto delay = is_immediate ? std::chrono::steady_clock::duration::zero()
                                  : now - top.schedule_time;
        if (delay > TASK_DELAY_THRESHOLD) {
          DEBUG_PRINT_CONDITION(
              debug, Debug::Client,
              "Warning: Task started delayed by " +
                  std::to_string(
                      std::chrono::duration_cast<std::chrono::milliseconds>(
                          delay)
                          .count()) +
                  " ms");
        }
        task = top.function;
        loop->tasks.pop();
      } else {
        loop->wait.wait_until(lock, top.schedule_time, [&loop, &top] {
          return !loop->active.load() ||
                 loop->tasks.top().schedule_time < top.schedule_time;
        });
        continue;
      }
    }

    try {
      task();
    } catch (const std::exception &e) {
      std::cerr << "[c104.Client] loop] Task aborted: " << e.what()
                << std::endl;
    }

    // release what the task captured before waiting again; if it dropped
    // the last reference to the client, ~Client() cleared loop->active
    task = nullptr;
  }
  {
    std::unique_lock<std::mutex> lock(loop->mutex);
    if (!loop->tasks.empty()) {
      DEBUG_PRINT_CONDITION(debug, Debug::Client,
                            "loop] Tasks dropped due to stop: " +
                                std::to_string(loop->tasks.size()));
      std::priority_queue<Task> empty;
      std::swap(loop->tasks, empty);
    }
  }
}
