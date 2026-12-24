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
 * @file Server.cpp
 * @brief operate a remote terminal unit
 *
 * @package iec104-python
 * @namespace
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "Server.h"
#include "module/ScopedGilAcquire.h"
#include "module/ScopedGilRelease.h"
#include "module/ThreadOwner.h"
#include "remote/Helper.h"
#include "remote/TransportSecurity.h"
#include "remote/message/Batch.h"
#include "remote/message/OutgoingMessage.h"
#include "transformer/Type.h"
#include <cstring>
#include <pybind11/chrono.h>
#include <type_traits>

using namespace Remote;
using namespace std::chrono_literals;

template <typename T>
bool areKeysSequential(const std::map<uint_fast16_t, T> &inputMap) {
  if (inputMap.empty()) {
    return true; // An empty map is trivially sequential
  }

  // Iterator-based traversal to test key sequences
  // std::map is always ordered, therefore sorting is not necessary
  auto it = inputMap.begin();
  uint_fast16_t previousKey = it->first;
  ++it;

  for (; it != inputMap.end(); ++it) {
    if (it->first != previousKey + 1) {
      return false; // Keys are not sequential
    }
    previousKey = it->first;
  }

  return true; // All keys are sequential
}

namespace {

/**
 * @brief Check if an EXECUTE command repeats the command of its SELECT.
 *
 * IEC 60870-5-5 select-before-operate executes exactly the command that was
 * selected. Both ASDUs carry one information object of a selectable command
 * type: IOA, value and qualifier must be identical, except for the S/E bit
 * (bit 7 of the last qualifier byte). The CP56Time2a of the time tagged types
 * is not compared, it legitimately differs between both frames.
 *
 * @param selected the ASDU stored by Server::select()
 * @param execute the incoming EXECUTE ASDU
 * @return true if the EXECUTE matches the SELECT (SECURITY.md L15)
 */
bool hasForbiddenCommandState(
    const std::shared_ptr<Object::Information> &info) {
  if (const auto cmd = std::dynamic_pointer_cast<Object::DoubleCmd>(info)) {
    return cmd->hasForbiddenState();
  }
  if (const auto cmd = std::dynamic_pointer_cast<Object::StepCmd>(info)) {
    return cmd->hasForbiddenState();
  }
  return false;
}

bool executeMatchesSelect(CS101_ASDU selected, CS101_ASDU execute) {
  const auto type = CS101_ASDU_getTypeID(selected);
  if (type != CS101_ASDU_getTypeID(execute) ||
      CS101_ASDU_getNumberOfElements(selected) != 1 ||
      CS101_ASDU_getNumberOfElements(execute) != 1) {
    return false;
  }
  const int size = CS101_ASDU_getPayloadSize(selected);
  if (size != CS101_ASDU_getPayloadSize(execute)) {
    return false;
  }
  const bool timeTagged = type >= C_SC_TA_1 && type <= C_BO_TA_1;
  // IOA, command value and the qualifier byte that carries S/E
  const int compared = size - (timeTagged ? 7 : 0);
  if (compared < 1) {
    return false;
  }
  const uint8_t *a = CS101_ASDU_getPayload(selected);
  const uint8_t *b = CS101_ASDU_getPayload(execute);
  if (!a || !b) {
    return false;
  }
  constexpr uint8_t SE_BIT = 0x80;
  return std::memcmp(a, b, compared - 1) == 0 &&
         ((a[compared - 1] ^ b[compared - 1]) & ~SE_BIT) == 0;
}

/// type identification of the I frame the current lib60870 connection
/// thread received last, -1 for S/U frames (set by the raw message handler,
/// which lib60870 calls right before it parses the frame on the same thread)
thread_local int receivedTypeId = -1;

} // namespace

// Define static members
std::unordered_map<void *, std::weak_ptr<Server>> Server::instanceMap;
std::mutex Server::instanceMapMutex;

Server::Server(const std::string &bind_ip, const std::uint_fast16_t tcp_port,
               const std::uint_fast16_t tick_rate_ms,
               const std::uint_fast16_t select_timeout_ms,
               const std::uint_fast8_t max_open_connections,
               std::shared_ptr<Remote::TransportSecurity> transport_security,
               const CS104_ServerMode server_mode)
    : ip(bind_ip), port(tcp_port), tickRate_ms(tick_rate_ms),
      selectTimeout_ms(select_timeout_ms),
      security(std::move(transport_security)),
      instanceKey(Module::nextCallbackKey()),
      maxOpenConnections(max_open_connections), mode(server_mode) {
  if (tickRate_ms < 50)
    throw std::range_error("tickRate_ms must be 50 or greater");
  if (mode != CS104_MODE_SINGLE_REDUNDANCY_GROUP &&
      mode != CS104_MODE_CONNECTION_IS_REDUNDANCY_GROUP &&
      mode != CS104_MODE_MULTIPLE_REDUNDANCY_GROUPS)
    throw std::invalid_argument("Invalid server mode");
  Assert_IPv4(bind_ip);
  Assert_Port(tcp_port);

  // create a new slave/server instance with default connection parameters and
  // default message queue size
  if (security) {
    slave = CS104_Slave_createSecure(
        100, 100, security->get(Remote::TransportSecurity::Role::SERVER));
  } else {
    slave = CS104_Slave_create(100, 100);
  }

  // bind to ip addresses or all if bind_ip="0.0.0.0"
  CS104_Slave_setLocalAddress(slave, bind_ip.c_str());
  CS104_Slave_setLocalPort(slave, tcp_port);

  // redundancy mode of IEC 60870-5-104 clause 10 (G1): every connection its
  // own group (default, as in v2), one group, or groups by client address
  CS104_Slave_setServerMode(slave, mode);

  CS104_Slave_setMaxOpenConnections(slave, max_open_connections);

  appLayerParameters = CS104_Slave_getAppLayerParameters(slave);

  // IEC 60870-5-104 9.6 defaults: t0 = 30 s (lib60870 uses 10 s), t1 = 15 s,
  // t2 = 10 s, t3 = 20 s, k = 12, w = 8 (the others match lib60870)
  CS104_Slave_getConnectionParameters(slave)->t0 = 30;

  // Function pointers for custom handler functions
  void *key = instanceKey;
  CS104_Slave_setConnectionRequestHandler(
      slave, &Server::connectionRequestHandler, key);
  CS104_Slave_setConnectionEventHandler(slave, &Server::connectionEventHandler,
                                        key);
  CS104_Slave_setRawMessageHandler(slave, &Server::rawMessageHandler, key);
  CS104_Slave_setInterrogationHandler(slave, &Server::interrogationHandler,
                                      key);
  CS104_Slave_setCounterInterrogationHandler(
      slave, &Server::counterInterrogationHandler, key);
  CS104_Slave_setReadHandler(slave, &Server::readHandler, key);
  CS104_Slave_setASDUHandler(slave, &Server::asduHandler, key);
  CS104_Slave_setAllowedCAHandler(slave, &Server::isCAAllowedHandler, key);

  // every received ASDU passes the plugin first (on_receive_asdu, I5); the
  // other entries stay null, lib60870 checks each before it calls
  asduPlugin->handleAsdu = &Server::pluginAsduHandler;
  asduPlugin->parameter = key;
  CS104_Slave_addPlugin(slave, asduPlugin.get());

  DEBUG_PRINT(Debug::Server, "Created");
}

Server::~Server() {
  // unregister first: lib60870 callbacks arriving from now on find no instance
  {
    std::lock_guard<std::mutex> lock(instanceMapMutex);
    instanceMap.erase(instanceKey);
  }

  // The last reference may have been dropped by a python callback, so this
  // can run on a lib60870 thread (listening or connection thread) or on the
  // run thread itself. Neither may be joined from itself: CS104_Slave_stop()
  // would self-join and then free the stack the current thread still executes
  // on, std::thread::join() would throw. Hand such work to a neutral thread.
  bool const onRunThread =
      runThread && runThread->get_id() == std::this_thread::get_id();
  bool const onCallbackThread =
      !onRunThread &&
      Module::ScopedThreadOwner::isCurrentThreadOwnedBy(instanceKey);

  enabled.store(false);
  if (onRunThread) {
    // thread_run() returns right after the current task, see ownerDestroyed()
    Module::ScopedThreadOwner::markDestroyed(this);
    runThread->detach();
    delete runThread;
    runThread = nullptr;
  } else {
    // the run thread may be waiting for the GIL inside a python callback, so
    // it must be joined without holding it (pybind11 destroys with the GIL)
    Module::ScopedGilRelease const scoped("Server.destroyRunThread");
    stopRunThread();
  }

  {
    std::lock_guard<Module::GilAwareMutex> const st_lock(station_mutex);
    stations.clear();
  }

  {
    std::lock_guard<Module::GilAwareMutex> const lock(connection_mutex);
    clearConnections();
    // no further OPENED/CLOSED event is handled after this point (the
    // instance is already unregistered), so the counters must not keep the
    // last session's values
    activeConnections.store(0);
    openConnections.store(0);
  }
  {
    std::lock_guard<std::mutex> const lock(reply_mutex);
    replyQueues.clear();
  }
  {
    std::lock_guard<std::mutex> const lock(file_mutex);
    fileTransfers.clear();
  }
  clearSelections();

  if (onCallbackThread) {
    // stop joins the current thread as soon as the handler returned; the tls
    // configuration and the plugin must outlive the slave, which holds raw
    // pointers to them
    std::thread([slave = this->slave, security = this->security,
                 plugin = this->asduPlugin]() {
      CS104_Slave_stop(slave);
      CS104_Slave_destroy(slave);
    }).detach();
  } else {
    // joins lib60870 threads, which may be waiting for the GIL in a callback
    Module::ScopedGilRelease const scoped("Server.destroy");
    CS104_Slave_stop(slave);
    CS104_Slave_destroy(slave);
  }
  slave = nullptr;

  DEBUG_PRINT(Debug::Server, "Removed");
}

std::shared_ptr<Server> Server::getInstance(void *key) {
  std::lock_guard<std::mutex> lock(instanceMapMutex);
  auto it = instanceMap.find(key);
  if (it != instanceMap.end()) {
    return it->second.lock();
  }
  return {nullptr};
}

void Server::stopAllForShutdown() {
  std::vector<std::shared_ptr<Server>> live;
  {
    std::lock_guard<std::mutex> lock(instanceMapMutex);
    for (auto &entry : instanceMap) {
      if (auto server = entry.second.lock()) {
        live.push_back(std::move(server));
      }
    }
  }
  for (auto &server : live) {
    try {
      server->stop();
    } catch (...) {
      // best effort at exit
    }
  }
  // releasing the references may destroy servers, with the GIL released
  Module::ScopedGilRelease const scoped("Server.stopAllForShutdown");
  live.clear();
}

std::string Server::getIP() const { return ip; }

std::uint_fast16_t Server::getPort() const { return port; }

void Server::setMaxOpenConnections(std::uint_fast8_t max_open_connections) {
  // lib60870 reads its limit unsynchronised from the server thread and must
  // only be configured before start(): just store the value here. start()
  // hands it to lib60870, connectionRequestHandler() enforces later changes.
  maxOpenConnections.store(max_open_connections);
}

std::uint_fast8_t Server::getMaxOpenConnections() const {
  return maxOpenConnections;
}

void Server::addRedundancyGroup(
    const std::string &name, const std::vector<std::string> &allowedClients) {
  if (mode != CS104_MODE_MULTIPLE_REDUNDANCY_GROUPS) {
    throw std::invalid_argument(
        "Redundancy groups require mode MULTIPLE_REDUNDANCY_GROUPS");
  }
  if (name.empty() || name.size() > 64) {
    throw std::invalid_argument("Group name must have 1..64 characters");
  }
  for (const auto &client : allowedClients) {
    // lib60870 matches the numeric peer address, names never match
    if (client == "localhost" || client == "lo") {
      throw std::invalid_argument("IP " + client + " is invalid!");
    }
    Assert_IPv4(client);
  }

  Module::ScopedGilRelease const scoped("Server.add_redundancy_group");
  const auto lifecycle = lockLifecycle("Server.add_redundancy_group()");
  if (enabled.load()) {
    throw std::runtime_error(
        "Redundancy groups can only be added while the server is stopped");
  }
  std::set<std::string> seen;
  for (const auto &[groupName, clients] : redundancyGroups) {
    if (groupName == name) {
      throw std::invalid_argument("Duplicate redundancy group: " + name);
    }
    if (clients.empty() && allowedClients.empty()) {
      throw std::invalid_argument(
          "Only one redundancy group may accept every client");
    }
    seen.insert(clients.begin(), clients.end());
  }
  for (const auto &client : allowedClients) {
    // lib60870 puts a client into the first group that lists it
    if (!seen.insert(client).second) {
      throw std::invalid_argument("Client " + client +
                                  " is listed in more than one group");
    }
  }

  // the slave owns and destroys the group (CS104_Slave_destroy)
  CS104_RedundancyGroup group = CS104_RedundancyGroup_create(name.c_str());
  for (const auto &client : allowedClients) {
    CS104_RedundancyGroup_addAllowedClient(group, client.c_str());
  }
  {
    std::lock_guard<std::mutex> const queue_lock(queue_mutex);
    CS104_Slave_addRedundancyGroup(slave, group);
    groupHandles.push_back(group);
  }
  redundancyGroups.emplace_back(name, allowedClients);
}

std::uint_fast32_t Server::getQueuedMessageCount() const {
  Module::ScopedGilRelease const scoped("Server.queued_message_count");
  std::lock_guard<std::mutex> const queue_lock(queue_mutex);
  if (!queuesReady) {
    return 0;
  }
  std::uint_fast32_t count = 0;
  if (mode == CS104_MODE_SINGLE_REDUNDANCY_GROUP) {
    count = CS104_Slave_getNumberOfQueueEntries(slave, nullptr);
  } else if (mode == CS104_MODE_MULTIPLE_REDUNDANCY_GROUPS) {
    for (const auto group : groupHandles) {
      count += CS104_Slave_getNumberOfQueueEntries(slave, group);
    }
  }
  return count;
}

std::vector<std::string> Server::getRedundancyGroups() const {
  Module::ScopedGilRelease const scoped("Server.redundancy_groups");
  const auto lifecycle = lockLifecycle("Server.redundancy_groups");
  std::vector<std::string> names;
  for (const auto &group : redundancyGroups) {
    names.push_back(group.first);
  }
  return names;
}

std::vector<std::string>
Server::getRedundancyGroupClients(const std::string &name) const {
  Module::ScopedGilRelease const scoped("Server.redundancy_group_clients");
  const auto lifecycle = lockLifecycle("Server.redundancy_group_clients");
  for (const auto &group : redundancyGroups) {
    if (group.first == name) {
      return group.second;
    }
  }
  throw std::invalid_argument("No redundancy group with the name " + name);
}

void Server::start() {
  Module::ScopedGilRelease const scoped("Server.start");
  // a concurrent stop() must not interleave: it could leave a running slave
  // without run thread or join/delete the same std::thread twice
  const auto lifecycle = lockLifecycle("Server.start()");

  bool expected = false;
  if (!enabled.compare_exchange_strong(expected, true)) {
    DEBUG_PRINT(Debug::Server, "start] Already running");
    return;
  }

  // time tags are unsynchronized after every start until a clock
  // synchronization is accepted (IEC 60870-5-104 7.6)
  for (const auto &station : getStations()) {
    station->resetClockSynchronization();
  }

  // the first started connection learns about this start (DEC-12)
  startAnnouncementPending.store(true);

  CS104_Slave_setMaxOpenConnections(slave, maxOpenConnections.load());
  {
    // CS104_Slave_start() (re)creates the event buffers that
    // getQueuedMessageCount() reads
    std::lock_guard<std::mutex> const queue_lock(queue_mutex);
    // no sender may enqueue while lib60870 replaces the buffers
    queuesReady.store(false);
    if (mode == CS104_MODE_MULTIPLE_REDUNDANCY_GROUPS && groupHandles.empty()) {
      // without a group lib60870 would create this group for every client
      // itself, out of reach for getQueuedMessageCount(); the slave owns it
      CS104_RedundancyGroup group = CS104_RedundancyGroup_create(nullptr);
      CS104_Slave_addRedundancyGroup(slave, group);
      groupHandles.push_back(group);
    }
    CS104_Slave_start(slave);
    queuesReady.store(true);
  }

  if (!CS104_Slave_isRunning(slave)) {
    enabled.store(false);
    throw std::runtime_error("Can't start server: Port in use?");
  }

  DEBUG_PRINT(Debug::Server, "start] Started");

  if (!runThread) {
    runThread = new std::thread(&Server::thread_run, this);
  }

  // Schedule periodics based on tickRate
  std::weak_ptr<Server> weakSelf =
      shared_from_this(); // Weak reference to `this`
  schedulePeriodicTask(
      [weakSelf]() {
        auto self = weakSelf.lock();
        if (!self)
          return; // Prevent running if `this` was destroyed

        self->checkFileTransferTimeouts();
        self->sendPeriodicInventory();
      },
      tickRate_ms);

  schedulePeriodicTask(
      [weakSelf]() {
        auto self = weakSelf.lock();
        if (!self)
          return; // Prevent running if `this` was destroyed

        self->cleanupSelections();
        self->scheduleDataPointTimer();
      },
      tickRate_ms);
}

void Server::scheduleDataPointTimer() {
  if (!hasActiveConnections())
    return;

  uint16_t counter = 0;
  auto now = std::chrono::steady_clock::now();
  for (const auto &station : getStations()) {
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

void Server::schedulePeriodicTask(const std::function<void()> &task,
                                  std::int_fast32_t interval) {
  if (interval < 50) {
    throw std::out_of_range(
        "The interval for periodic tasks must be 50ms at minimum.");
  }

  std::weak_ptr<Server> weakSelf =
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

  runThread_wait.notify_one();
}

void Server::scheduleTask(const std::function<void()> &task,
                          std::int_fast32_t delay) {
  {
    std::lock_guard<std::mutex> lock(runThread_mutex);
    if (delay < 0) {
      tasks.push({task, std::chrono::steady_clock::time_point::min()});
    } else {
      tasks.push({task, std::chrono::steady_clock::now() +
                            std::chrono::milliseconds(delay)});
    }
  }

  runThread_wait.notify_one();
}

void Server::thread_run() {
  // lets ~Server() detect that it runs on this thread, see ownerDestroyed()
  Module::ScopedThreadOwner const owner(this);
  bool const debug = DEBUG_TEST(Debug::Server);
  running.store(true);
  while (enabled.load()) {
    std::function<void()> task;

    {
      std::unique_lock<std::mutex> lock(runThread_mutex);
      // predicates re-check the state under the lock: a notify_all() from
      // stopRunThread() that fires before wait() is entered is not lost
      if (tasks.empty()) {
        runThread_wait.wait(
            lock, [this] { return !enabled.load() || !tasks.empty(); });
        continue;
      }
      const auto top = tasks.top();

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
              debug, Debug::Server,
              "Warning: Task started delayed by " +
                  std::to_string(
                      std::chrono::duration_cast<std::chrono::milliseconds>(
                          delay)
                          .count()) +
                  " ms");
        }
        task = top.function;
        tasks.pop();
      } else {
        runThread_wait.wait_until(lock, top.schedule_time, [this, &top] {
          return !enabled.load() ||
                 tasks.top().schedule_time < top.schedule_time;
        });
        continue;
      }
    }

    try {
      task();
    } catch (const std::exception &e) {
      std::cerr << "[c104.Server] loop] Task aborted: " << e.what()
                << std::endl;
    }

    if (owner.ownerDestroyed()) {
      // the task dropped the last reference to this server: ~Server()
      // detached this thread, the object is gone, leave without touching it
      return;
    }
  }
  {
    std::unique_lock<std::mutex> lock(runThread_mutex);
    if (!tasks.empty()) {
      DEBUG_PRINT_CONDITION(debug, Debug::Server,
                            "loop] Tasks dropped due to stop: " +
                                std::to_string(tasks.size()));
      std::priority_queue<Task> empty;
      std::swap(tasks, empty);
    }
  }
  running.store(false);
}

void Server::stopRunThread() {
  // enabled is already false: pass through the mutex so that the run thread is
  // either before its predicate check or blocked in wait(), then wake it.
  // Notify unconditionally, running may not be set yet by a fresh thread.
  { std::lock_guard<std::mutex> const lock(runThread_mutex); }
  runThread_wait.notify_all();

  if (runThread) {
    runThread->join();
    delete runThread;
    runThread = nullptr;
  }
}

bool Server::isCallbackThread() const noexcept {
  return Module::ScopedThreadOwner::isCurrentThreadOwnedBy(this) ||
         Module::ScopedThreadOwner::isCurrentThreadOwnedBy(instanceKey);
}

std::unique_lock<std::mutex> Server::lockLifecycle(const char *name) const {
  if (!isCallbackThread()) {
    return std::unique_lock<std::mutex>(lifecycle_mutex);
  }
  // a callback of this server: stop() on another thread holds the lifecycle
  // lock while it waits for the thread this callback runs on
  std::unique_lock<std::mutex> lock(lifecycle_mutex, std::try_to_lock);
  if (!lock.owns_lock()) {
    throw std::runtime_error(
        std::string(name) +
        " cannot be used in a callback of this server while the server is "
        "being started or stopped");
  }
  return lock;
}

void Server::stop() {
  // stop() joins the run thread and every lib60870 server thread: from a
  // callback on one of them it would wait for itself (SECURITY.md M2)
  if (isCallbackThread()) {
    throw std::runtime_error(
        "Server.stop() cannot be called from a callback of this server, it "
        "would wait for the thread the callback is running on; call it from "
        "another thread");
  }
  // a callback of another object: stop() waits for threads whose callbacks
  // may wait for the thread of this callback in the same way
  if (Module::CallbackScope::active()) {
    throw std::runtime_error(
        "Server.stop() cannot be called from a callback, it waits for the "
        "threads of the server while the callback blocks its own thread; "
        "call it from another thread");
  }

  Module::ScopedGilRelease const scoped("Server.stop");
  std::lock_guard<std::mutex> const lifecycle(lifecycle_mutex);
  bool expected = true;
  if (!enabled.compare_exchange_strong(expected, false)) {
    DEBUG_PRINT(Debug::Server, "stop] Already stopped");
    return;
  }

  stopRunThread();

  CS104_Slave_stop(slave);

  {
    std::lock_guard<Module::GilAwareMutex> const lock(connection_mutex);
    clearConnections();
    // CS104_Slave_stop() above terminated every connection thread, so the
    // counters are reset together with the state they describe
    activeConnections.store(0);
    openConnections.store(0);
  }
  {
    std::lock_guard<std::mutex> const lock(reply_mutex);
    replyQueues.clear();
  }
  {
    std::lock_guard<std::mutex> const lock(file_mutex);
    fileTransfers.clear();
  }
  clearSelections();

  // a handler of a connection thread may have scheduled a task after the run
  // thread dropped its queue; such a task must not run after the next start
  {
    std::priority_queue<Task> dropped;
    {
      std::lock_guard<std::mutex> const lock(runThread_mutex);
      std::swap(tasks, dropped);
    }
    // dropped is destroyed here, outside of runThread_mutex
  }

  DEBUG_PRINT(Debug::Server, "stop] Stopped");
}

bool Server::isRunning() const {
  return enabled && CS104_Slave_isRunning(slave);
}

bool Server::hasStations() const {
  std::lock_guard<Module::GilAwareMutex> const lock(station_mutex);

  return !stations.empty();
}

bool Server::isExistingConnection(IMasterConnection connection) {
  std::lock_guard<Module::GilAwareMutex> const lock(connection_mutex);

  auto it = connectionMap.find(connection);
  return it != connectionMap.end();
}

std::optional<std::uint64_t>
Server::getConnectionId(IMasterConnection connection) const {
  std::lock_guard<Module::GilAwareMutex> const lock(connection_mutex);

  auto it = connectionMap.find(connection);
  if (it == connectionMap.end()) {
    return std::nullopt;
  }
  return it->second.id;
}

// SECURITY: both open-connection getters read the event-maintained counter and
// must never call CS104_Slave_getOpenConnections(). That function takes
// lib60870's openConnectionsLock, which the listening thread holds while a new
// peer completes its TLS handshake. A silent TCP peer would block a
// GIL-holding caller for the whole handshake, and a call from on_event (which
// already runs under that lock) would self-deadlock.
bool Server::hasOpenConnections() const { return openConnections.load() > 0; }

std::uint_fast8_t Server::getOpenConnectionCount() const {
  return openConnections.load();
}

bool Server::hasActiveConnections() const {
  return activeConnections.load() > 0;
}

std::uint_fast8_t Server::getActiveConnectionCount() const {
  return activeConnections.load();
}

Object::StationVector Server::getStations() const {
  std::lock_guard<Module::GilAwareMutex> const lock(station_mutex);

  return stations;
}

std::shared_ptr<Object::Station>
Server::getStation(const std::uint_fast16_t commonAddress) const {
  std::lock_guard<Module::GilAwareMutex> const lock(station_mutex);

  for (auto &s : stations) {
    if (s->getCommonAddress() == commonAddress) {
      return s;
    }
  }

  return {nullptr};
}

bool Server::hasStation(const std::uint_fast16_t commonAddress) const {

  if (IEC60870_GLOBAL_COMMON_ADDRESS == commonAddress) {
    return true;
  }

  return nullptr != getStation(commonAddress).get();
}

std::shared_ptr<Object::Station>
Server::addStation(std::uint_fast16_t commonAddress) {
  // 0 is not used and 65535 is the global address (101 7.2.4): neither
  // addresses a station
  if (commonAddress < 1 || commonAddress >= IEC60870_GLOBAL_COMMON_ADDRESS) {
    throw std::invalid_argument("Common address " +
                                std::to_string(commonAddress) +
                                " is invalid, a station has 1..65534");
  }
  std::lock_guard<Module::GilAwareMutex> const lock(station_mutex);

  for (auto &s : stations) {
    if (s->getCommonAddress() == commonAddress) {
      return {nullptr};
    }
  }

  auto station = Object::Station::create(commonAddress, shared_from_this());
  DEBUG_PRINT(Debug::Server,
              "add_station] CA " + std::to_string(commonAddress));
  stations.push_back(station);
  return station;
}

bool Server::removeStation(std::uint_fast16_t commonAddress) {
  // declared before the lock: the last reference to a station may be dropped
  // here, and its points release python callables, whose finalizers may call
  // back into this server; that must not happen under station_mutex
  std::vector<std::shared_ptr<Object::Station>> removed;
  std::lock_guard<Module::GilAwareMutex> const lock(station_mutex);

  DEBUG_PRINT(Debug::Server,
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

void Server::cleanupSelections() {
  auto now = std::chrono::steady_clock::now();
  std::lock_guard<Module::GilAwareMutex> const lock(selection_mutex);
  std::erase_if(selectionVector, [this, now](const Selection &s) {
    if ((now - s.created) < selectTimeout_ms) {
      return false;
    }
    // no activation termination on a select timeout: nothing was executed
    // (101 7.4.7, V3 plan DEC-11)
    CS101_ASDU_destroy(s.asdu);
    return true;
  });
}

void Server::dropConnectionSelections(const std::uint64_t connectionId) {
  std::lock_guard<Module::GilAwareMutex> const lock(selection_mutex);
  std::erase_if(selectionVector, [connectionId](const Selection &s) {
    if (s.connectionId != connectionId) {
      return false;
    }
    // no activation termination: the connection is gone,
    // nobody is left to receive the
    // activation termination
    CS101_ASDU_destroy(s.asdu);
    return true;
  });
}

void Server::clearSelections() {
  std::lock_guard<Module::GilAwareMutex> const lock(selection_mutex);
  for (const auto &s : selectionVector) {
    CS101_ASDU_destroy(s.asdu);
  }
  selectionVector.clear();
}

std::optional<uint8_t> Server::getSelector(const uint16_t ca,
                                           const uint32_t ioa) {
  auto now = std::chrono::steady_clock::now();
  std::lock_guard<Module::GilAwareMutex> const lock(selection_mutex);
  auto it =
      std::ranges::find_if(selectionVector, [ca, ioa](const Selection &s) {
        return s.ca == ca && s.ioa == ioa;
      });

  // selection NOT found
  if (it != selectionVector.end() && (now - it->created) < selectTimeout_ms) {
    return it->oa;
  }
  return std::nullopt;
}

bool Server::select(
    IMasterConnection connection,
    const std::shared_ptr<Remote::Message::IncomingMessage> &message) {
  const auto type = message->getType();
  if (type < C_SC_NA_1 || C_BO_NA_1 == type || C_SE_TC_1 < type) {
    throw std::invalid_argument(
        "Only control points, except for binary commands can be selected");
  }

  const uint8_t oa = message->getOriginatorAddress();
  const uint16_t ca = message->getCommonAddress();
  const uint32_t ioa = message->getIOA();

  // resolve the stable id before locking selection_mutex (lock order:
  // connection_mutex is never taken while selection_mutex is held)
  const auto connectionId = getConnectionId(connection);
  if (!connectionId.has_value()) {
    DEBUG_PRINT(Debug::Server, "select] Unknown connection, rejected");
    return false;
  }
  auto now = std::chrono::steady_clock::now();

  std::lock_guard<Module::GilAwareMutex> const lock(selection_mutex);
  auto it =
      std::ranges::find_if(selectionVector, [ca, ioa](const Selection &s) {
        return s.ca == ca && s.ioa == ioa;
      });

  // selection NOT found
  if (it == selectionVector.end()) {
    CS101_ASDU cp = Remote::cloneAsdu(message->getAsdu(), appLayerParameters);
    selectionVector.emplace_back<Selection>(
        {cp, oa, ca, ioa, connection, connectionId.value(), now});
    return true;
  }

  // selection found
  const bool owner = (it->connectionId == connectionId.value());
  const bool expired = (now - it->created) >= selectTimeout_ms;
  if (!owner && !expired) {
    return false;
  }

  // the same master re-selects, or an expired selection of another master is
  // taken over: both end silently, nothing was executed (DEC-11)
  CS101_ASDU_destroy(it->asdu);
  it->asdu = Remote::cloneAsdu(message->getAsdu(), appLayerParameters);
  it->oa = oa;
  it->connection = connection;
  it->connectionId = connectionId.value();
  it->created = now;

  return true;
}

bool Server::cancelSelection(
    IMasterConnection connection,
    const std::shared_ptr<Remote::Message::IncomingMessage> &message) {
  const uint16_t ca = message->getCommonAddress();
  const uint32_t ioa = message->getIOA();

  // see select(): resolve the id before locking selection_mutex (lock order:
  // connection_mutex is never taken while selection_mutex is held)
  const auto connectionId = getConnectionId(connection);
  auto now = std::chrono::steady_clock::now();

  std::lock_guard<Module::GilAwareMutex> const lock(selection_mutex);
  auto it =
      std::ranges::find_if(selectionVector, [ca, ioa](const Selection &s) {
        return s.ca == ca && s.ioa == ioa;
      });

  // only the requester's own, still valid selection may be cancelled; a
  // missing, foreign, unknown or expired selection is left untouched
  if (it == selectionVector.end() || !connectionId.has_value() ||
      it->connectionId != connectionId.value() ||
      (now - it->created) >= selectTimeout_ms) {
    return false;
  }

  // the cloned asdu belongs to the selection and is freed with it; no
  // activation termination: it would announce an execution that never
  // happens, the caller's DEACT_CON already reports the cancellation
  CS101_ASDU_destroy(it->asdu);
  selectionVector.erase(it);
  return true;
}

CommandResponseState
Server::execute(IMasterConnection connection,
                std::shared_ptr<Remote::Message::IncomingMessage> message,
                std::shared_ptr<Object::DataPoint> point) {
  // the selection this EXECUTE consumes, owns the selection ASDU
  std::optional<Selection> consumed;
  const uint16_t ca = message->getCommonAddress();
  const uint32_t ioa = message->getIOA();

  if (SELECT_AND_EXECUTE_COMMAND == point->getCommandMode()) {
    // see select(): resolve the id before locking selection_mutex
    const auto connectionId = getConnectionId(connection);
    auto now = std::chrono::steady_clock::now();

    std::lock_guard<Module::GilAwareMutex> const lock(selection_mutex);
    auto it =
        std::ranges::find_if(selectionVector, [ca, ioa](const Selection &s) {
          return s.ca == ca && s.ioa == ioa;
        });

    // selection must exist, be owned by this very connection and be valid
    const bool selected =
        (it != selectionVector.end() && connectionId.has_value() &&
         (it->connectionId == connectionId.value()) &&
         (now - it->created) < selectTimeout_ms);
    if (!selected) {
      // peer-triggerable: no unconditional stderr output (log flooding)
      DEBUG_PRINT(Debug::Server, "execute] Cannot execute command on point "
                                 "in SELECT_AND_EXECUTE command mode without "
                                 "selection");
      return RESPONSE_STATE_FAILURE;
    }
    if (!executeMatchesSelect(it->asdu, message->getAsdu())) {
      // a different value/qualifier than the selected one is refused; the
      // selection stays until the matching EXECUTE, a cancel or its timeout
      DEBUG_PRINT(Debug::Server, "execute] EXECUTE does not match the "
                                 "selected command, rejected");
      return RESPONSE_STATE_FAILURE;
    }
    // consume the selection right here, under selection_mutex: a pipelined
    // second EXECUTE finds no selection anymore, and the termination below can
    // never delete a fresh selection made at the same CA/IOA in the meantime
    consumed = *it;
    selectionVector.erase(it);
  }

  // the selection ends with the EXECUTE; the activation termination is built
  // from the EXECUTE frame after the ACT_CON (DEC-11, scheduleCommandFollowUp)
  if (consumed.has_value()) {
    CS101_ASDU_destroy(consumed->asdu);
  }
  return point->onReceive(std::move(message));
}

std::shared_ptr<ProtocolParameters> Server::getParameters() const {
  // the view holds a strong reference, so capturing `this` is safe
  return std::make_shared<ProtocolParameters>(
      CS104_Slave_getConnectionParameters(slave), shared_from_this(),
      [this]() { return isRunning(); },
      "while the server is running, call Server.stop() first",
      // writes hold the lifecycle mutex: isRunning() turns false at the
      // beginning of stop() while lib60870 threads still read the block
      &lifecycle_mutex, std::function<bool()>{},
      [this]() { return isCallbackThread(); });
}

void Server::setOnReceiveRawCallback(py::object &callable) {
  py_onReceiveRaw.reset(callable);
}

void Server::onReceiveRaw(unsigned char *msg, int msgSize) {
  if (msgSize <= 0 || !msg) {
    return;
  }
  if (py_onReceiveRaw.is_set()) {
    auto token = acquireNotificationToken("on_receive_raw");
    if (!token) {
      return; // dropped, the callback cannot keep up with the frame rate
    }
    // create a copy
    const auto size = static_cast<std::size_t>(msgSize);
    auto cp = std::shared_ptr<char[]>(new char[size]);
    memcpy(cp.get(), msg, size);

    std::weak_ptr<Server> weakSelf =
        shared_from_this(); // Weak reference to Server
    scheduleTask([weakSelf, cp, size, token]() {
      auto self = weakSelf.lock();
      if (!self)
        return; // Prevent running if `this` was destroyed

      DEBUG_PRINT(Debug::Server, "CALLBACK on_receive_raw");
      Module::ScopedGilAcquire const scoped("Server.on_receive_raw");
      self->py_onReceiveRaw.call(self, py::bytes(cp.get(), size));
    });
  }
}

void Server::setOnReceiveAsduCallback(py::object &callable) {
  py_onReceiveAsdu.reset(callable);
}

PeerConnectionState Server::newPeerState(IMasterConnection connection,
                                         const char *address,
                                         const bool active) {
  const auto id = ++lastConnectionId;
  return PeerConnectionState{
      .id = id,
      .active = active,
      // called from a handler of this connection only, as lib60870 asks
      .generation = CS104_Slave_getConnectionGeneration(connection),
      .peer = std::make_shared<Remote::Peer>(connection, id, address)};
}

void Server::clearConnections() {
  for (auto &entry : connectionMap) {
    if (entry.second.peer) {
      entry.second.peer->markClosed();
    }
  }
  connectionMap.clear();
}

std::vector<std::shared_ptr<Remote::Peer>> Server::getPeers() const {
  std::lock_guard<Module::GilAwareMutex> const lock(connection_mutex);
  std::vector<std::shared_ptr<Remote::Peer>> peers;
  peers.reserve(connectionMap.size());
  for (const auto &entry : connectionMap) {
    if (entry.second.peer) {
      peers.push_back(entry.second.peer);
    }
  }
  return peers;
}

bool Server::sendAsdu(const std::string &data,
                      const std::shared_ptr<Remote::Peer> &peer) {
  sCS101_StaticASDU buffer;
  // only the length is checked: the content is the caller's business
  const auto asdu = Remote::asduFromBytes(buffer, appLayerParameters, data);

  if (!enabled.load()) {
    return false;
  }
  Module::ScopedGilRelease const scoped("Server.send_asdu");

  if (peer) {
    // high priority queue of this connection; verified under
    // connection_mutex, a closed or reused connection is skipped
    return peer->isOpen() &&
           sendToConnection(peer->getConnection(), peer->getId(), asdu, false);
  }
  // low priority queue of every master, buffered like an event
  if (!canTransmitEvent()) {
    return false;
  }
  CS104_Slave_enqueueASDU(slave, asdu);
  return true;
}

bool Server::replyTo(const Remote::Message::IncomingMessage &message,
                     const CS101_CauseOfTransmission cause,
                     const bool negative) {
  const auto peer = message.getPeer();
  if (!peer || !enabled.load()) {
    return false;
  }
  Module::ScopedGilRelease const scoped("Server.reply_to");
  CS101_ASDU cp = CS101_ASDU_clone(message.getAsdu(), nullptr);
  CS101_ASDU_setCOT(cp, cause);
  CS101_ASDU_setNegative(cp, negative);
  // verified under connection_mutex: a closed or reused connection is skipped
  const bool queued =
      sendToConnection(peer->getConnection(), peer->getId(), cp, false);
  CS101_ASDU_destroy(cp);
  return queued;
}

bool Server::sendRaw(const std::string &frame,
                     const std::shared_ptr<Remote::Peer> &peer) {
  if (!peer) {
    throw std::invalid_argument("A raw frame needs the peer to send it to");
  }
  if (frame.empty() || frame.size() > MAX_RAW_FRAME_SIZE) {
    throw std::invalid_argument("A raw frame has 1 to " +
                                std::to_string(MAX_RAW_FRAME_SIZE) +
                                " octets, got " + std::to_string(frame.size()));
  }
  if (!enabled.load()) {
    return false;
  }
  Module::ScopedGilRelease const scoped("Server.send_raw");
  std::uint64_t generation = 0;
  {
    // the peer must still be the user of its connection object
    std::lock_guard<Module::GilAwareMutex> const lock(connection_mutex);
    const auto it = connectionMap.find(peer->getConnection());
    if (it == connectionMap.end() || it->second.id != peer->getId()) {
      return false;
    }
    generation = it->second.generation;
  }
  // Not under connection_mutex: lib60870 writes under the state lock of the
  // connection and reports ACTIVATED / DEACTIVATED while it holds that lock,
  // and the event handler takes connection_mutex. A closed connection is
  // refused by lib60870 itself (it checks under the state lock), and so is a
  // connection object that was handed to the next peer after the test above:
  // lib60870 compares the generation under the same lock.
  // lib60870 takes a mutable buffer and does not change it
  std::string buffer(frame);
  const auto size = static_cast<int>(buffer.size());
  return CS104_Slave_sendMessageEx(slave, peer->getConnection(), generation,
                                   reinterpret_cast<uint8_t *>(buffer.data()),
                                   size) == size;
}

CS101_SlavePlugin_Result Server::pluginAsduHandler(void *parameter,
                                                   IMasterConnection connection,
                                                   CS101_ASDU asdu) try {
  // ~Server() must not join this thread, see Module::ScopedThreadOwner.
  Module::ScopedThreadOwner const owner(parameter);
  const auto instance = getInstance(parameter);
  if (!instance || !instance->py_onReceiveAsdu.is_set()) {
    return CS101_PLUGIN_RESULT_NOT_HANDLED;
  }

  std::shared_ptr<Remote::Peer> peer;
  {
    std::lock_guard<Module::GilAwareMutex> const lock(
        instance->connection_mutex);
    if (const auto it = instance->connectionMap.find(connection);
        it != instance->connectionMap.end()) {
      peer = it->second.peer;
    }
  }
  if (!peer) {
    // no OPENED event seen for this connection: handle as without callback
    return CS101_PLUGIN_RESULT_NOT_HANDLED;
  }

  const auto data = Remote::asduBytes(asdu, instance->appLayerParameters);
  bool claimed = false;
  {
    DEBUG_PRINT(Debug::Server, "CALLBACK on_receive_asdu");
    Module::ScopedGilAcquire const scoped("Server.on_receive_asdu");
    // a raising handler or an invalid return value claims nothing: the
    // server handles the ASDU as without callback
    claimed = instance->py_onReceiveAsdu.call(instance, peer, py::bytes(data))
                  .value_or(false);
  }
  return claimed ? CS101_PLUGIN_RESULT_HANDLED
                 : CS101_PLUGIN_RESULT_NOT_HANDLED;
} catch (...) {
  // lib60870 calls this from C code: nothing may leave it
  reportContainedFailure("Server", "plugin_asdu_handler");
  return CS101_PLUGIN_RESULT_NOT_HANDLED;
}

void Server::setOnSendRawCallback(py::object &callable) {
  py_onSendRaw.reset(callable);
}

void Server::onSendRaw(unsigned char *msg, int msgSize) {
  if (msgSize <= 0 || !msg) {
    return;
  }
  if (py_onSendRaw.is_set()) {
    auto token = acquireNotificationToken("on_send_raw");
    if (!token) {
      return; // dropped, the callback cannot keep up with the frame rate
    }
    // create a copy
    const auto size = static_cast<std::size_t>(msgSize);
    auto cp = std::shared_ptr<char[]>(new char[size]);
    memcpy(cp.get(), msg, size);

    std::weak_ptr<Server> weakSelf =
        shared_from_this(); // Weak reference to Server
    scheduleTask([weakSelf, cp, size, token]() {
      auto self = weakSelf.lock();
      if (!self)
        return; // Prevent running if `this` was destroyed

      DEBUG_PRINT(Debug::Server, "CALLBACK on_send_raw");
      Module::ScopedGilAcquire const scoped("Server.on_send_raw");
      self->py_onSendRaw.call(self, py::bytes(cp.get(), size));
    });
  }
}

void Server::setOnClockSyncCallback(py::object &callable) {
  py_onClockSync.reset(callable);
}

CommandResponseState Server::onClockSync(const std::string _ip,
                                         const Object::DateTime &time) {
  if (py_onClockSync.is_set()) {
    DEBUG_PRINT(Debug::Server, "CALLBACK on_clock_sync");
    Module::ScopedGilAcquire const scoped("Server.on_clock_sync");
    // fail closed: a raising handler or an invalid return value rejects the
    // clock sync, the handler itself stays registered
    return py_onClockSync.call(shared_from_this(), _ip, time)
        .value_or(RESPONSE_STATE_FAILURE);
  }

  // nothing synchronizes the clock without a callback: reject
  DEBUG_PRINT(Debug::Server, "on_clock_sync] No callback, reject");
  return RESPONSE_STATE_FAILURE;
}

void Server::setOnParameterActivationCallback(py::object &callable) {
  py_onParameterActivation.reset(callable);
}

CommandResponseState
Server::onParameterActivation(std::shared_ptr<Object::DataPoint> point,
                              const bool enabled) {
  if (py_onParameterActivation.is_set()) {
    DEBUG_PRINT(Debug::Server, "CALLBACK on_parameter_activation");
    Module::ScopedGilAcquire const scoped("Server.on_parameter_activation");
    // fail closed: a raising handler or an invalid return value rejects it
    return py_onParameterActivation
        .call(shared_from_this(), std::move(point), enabled)
        .value_or(RESPONSE_STATE_FAILURE);
  }
  // nothing switches a transmission without a callback: reject (E3)
  DEBUG_PRINT(Debug::Server, "on_parameter_activation] No callback, reject");
  return RESPONSE_STATE_FAILURE;
}

void Server::setOnResetProcessCallback(py::object &callable) {
  py_onResetProcess.reset(callable);
}

CommandResponseState
Server::onResetProcess(std::shared_ptr<Object::Station> station,
                       const CS101_QualifierOfResetProcess qualifier) {
  if (py_onResetProcess.is_set()) {
    DEBUG_PRINT(Debug::Server, "CALLBACK on_reset_process");
    Module::ScopedGilAcquire const scoped("Server.on_reset_process");
    // fail closed: a raising handler or an invalid return value rejects the
    // command, the handler itself stays registered
    return py_onResetProcess
        .call(shared_from_this(), std::move(station), qualifier)
        .value_or(RESPONSE_STATE_FAILURE);
  }
  // nothing resets the process without a callback: reject (DEC-13)
  DEBUG_PRINT(Debug::Server, "on_reset_process] No callback, reject");
  return RESPONSE_STATE_FAILURE;
}

void Server::handleResetProcess(IMasterConnection connection, CS101_ASDU asdu,
                                const std::uint8_t qrp) {
  const auto commonAddress = CS101_ASDU_getCA(asdu);
  const bool global = isGlobalCommonAddress(commonAddress);

  // QRP 0 and the reserved/private values 3..255 are refused, the callback
  // decides about 1 and 2
  CommandResponseState state = RESPONSE_STATE_FAILURE;
  if (qrp == IEC60870_QRP_GENERAL_RESET ||
      qrp == IEC60870_QRP_RESET_PENDING_INFO_WITH_TIME_TAG) {
    state = onResetProcess(global ? nullptr : getStation(commonAddress),
                           static_cast<CS101_QualifierOfResetProcess>(qrp));
  }
  // ResponseState.NONE: no confirmation and no reset effect
  if (state == RESPONSE_STATE_NONE) {
    return;
  }
  const bool positive = state == RESPONSE_STATE_SUCCESS;

  const auto connectionId = getConnectionId(connection);
  CS101_ASDU cp = Remote::cloneAsdu(asdu, appLayerParameters);
  if (!cp) {
    return;
  }
  CS101_ASDU_setCOT(cp, CS101_COT_ACTIVATION_CON);
  CS101_ASDU_setNegative(cp, !positive);
  // one ACT_CON per station for the global common address
  const bool sent = sendToConnection(connection, connectionId, cp);
  CS101_ASDU_destroy(cp);

  if (!sent || !positive || qrp != IEC60870_QRP_GENERAL_RESET ||
      !connectionId.has_value()) {
    return;
  }

  // general reset: the station(s) announce it on the next started connection
  {
    std::lock_guard<std::mutex> const lock(resetPending_mutex);
    if (global) {
      for (const auto &station : getStations()) {
        resetPendingStations.insert(station->getCommonAddress());
      }
    } else {
      resetPendingStations.insert(commonAddress);
    }
  }

  // close the requesting connection on the server thread, after the ACT_CON
  // left the queue (104 7.1)
  std::weak_ptr<Server> weakSelf = shared_from_this();
  const std::uint64_t id = connectionId.value();
  scheduleTask(
      [weakSelf, connection, id]() {
        if (auto self = weakSelf.lock()) {
          self->closeConnection(connection, id);
        }
      },
      200);
}

void Server::closeConnection(IMasterConnection connection,
                             const std::uint64_t connectionId) {
  std::uint64_t generation = 0;
  {
    std::lock_guard<Module::GilAwareMutex> const lock(connection_mutex);
    auto it = connectionMap.find(connection);
    if (it == connectionMap.end() || it->second.id != connectionId) {
      DEBUG_PRINT(Debug::Server, "close_connection] Connection already closed "
                                 "or reused, skip");
      return;
    }
    generation = it->second.generation;
  }
  DEBUG_PRINT(Debug::Server, "close_connection] Close after reset process");
  // not under connection_mutex: the close takes the state lock of the
  // connection, and lib60870 reports ACTIVATED/DEACTIVATED with that lock
  // held to a handler that takes connection_mutex (as in sendRaw). The
  // generation keeps the close away from a peer that took the connection
  // object after the test above
  CS104_Slave_closeConnection(slave, connection, generation);
}

void Server::setOnUnexpectedMessageCallback(py::object &callable) {
  py_onUnexpectedMessage.reset(callable);
}

void Server::onUnexpectedMessage(
    IMasterConnection connection,
    std::shared_ptr<Remote::Message::IncomingMessage> message,
    UnexpectedMessageCause cause) {
  CS101_ASDU asdu = message->getAsdu();

  // manipulate and send copy instead of original ASDU
  CS101_ASDU cp = Remote::cloneAsdu(asdu, appLayerParameters);
  if (!cp) {
    return;
  }
  CS101_ASDU_setNegative(cp, true);
  switch (cause) {
  case INVALID_TYPE_ID:
    DEBUG_PRINT(Debug::Server, "on_unexpected_message] Invalid type id");
    CS101_ASDU_setCOT(cp, CS101_COT_UNKNOWN_TYPE_ID);
    sendToConnection(connection, std::nullopt, cp, false);
    break;
  case MISMATCHED_TYPE_ID:
    DEBUG_PRINT(Debug::Server, "on_unexpected_message] Mismatching type id");
    CS101_ASDU_setCOT(cp, CS101_COT_UNKNOWN_TYPE_ID);
    sendToConnection(connection, std::nullopt, cp, false);
    break;
  case UNKNOWN_TYPE_ID:
    DEBUG_PRINT(Debug::Server, "on_unexpected_message] Unknown type id");
    CS101_ASDU_setCOT(cp, CS101_COT_UNKNOWN_TYPE_ID);
    sendToConnection(connection, std::nullopt, cp, false);
    break;
  case INVALID_COT:
  case UNKNOWN_COT:
    DEBUG_PRINT(Debug::Server, "on_unexpected_message] Invalid COT");
    CS101_ASDU_setCOT(cp, CS101_COT_UNKNOWN_COT);
    sendToConnection(connection, std::nullopt, cp, false);
    break;
  case UNKNOWN_CA:
    DEBUG_PRINT(Debug::Server, "on_unexpected_message] Unknown CA");
    CS101_ASDU_setCOT(cp, CS101_COT_UNKNOWN_CA);
    sendToConnection(connection, std::nullopt, cp, false);
    break;
  case UNKNOWN_IOA:
    DEBUG_PRINT(Debug::Server, "on_unexpected_message] Unknown IOA");
    CS101_ASDU_setCOT(cp, CS101_COT_UNKNOWN_IOA);
    sendToConnection(connection, std::nullopt, cp, false);
    break;
  case UNIMPLEMENTED_GROUP:
    DEBUG_PRINT(Debug::Server, "on_unexpected_message] Unimplemented group");
    break;
  default: {
  }
  }
  CS101_ASDU_destroy(cp);

  if (py_onUnexpectedMessage.is_set()) {
    auto token = acquireNotificationToken("on_unexpected_message");
    if (!token) {
      return; // dropped, the callback cannot keep up with the frame rate
    }
    std::weak_ptr<Server> weakSelf =
        shared_from_this(); // Weak reference to Server
    // snapshot: the task runs on another thread than the message handler
    scheduleTask([weakSelf, message = message->snapshot(), cause, token]() {
      auto self = weakSelf.lock();
      if (!self)
        return; // Prevent running if `this` was destroyed

      DEBUG_PRINT(Debug::Server, "CALLBACK on_unexpected_message");
      Module::ScopedGilAcquire const scoped("Server.on_unexpected_message");
      self->py_onUnexpectedMessage.call(self, message, cause);
    });
  }
}

void Server::setOnConnectCallback(py::object &callable) {
  py_onConnect.reset(callable);
}

bool Server::isSendActivationTermination() const {
  return directActivationTermination.load();
}

void Server::setSendActivationTermination(const bool value) {
  directActivationTermination.store(value);
}

bool Server::isSetpointActivationTermination() const {
  return setpointActivationTermination.load();
}

void Server::setSetpointActivationTermination(const bool value) {
  setpointActivationTermination.store(value);
}

bool Server::isBitstringActivationTermination() const {
  return bitstringActivationTermination.load();
}

void Server::setBitstringActivationTermination(const bool value) {
  bitstringActivationTermination.store(value);
}

std::optional<std::chrono::milliseconds> Server::getMaxCommandDelay() const {
  const auto value = maxCommandDelay_ms.load();
  if (value < 0) {
    return std::nullopt;
  }
  return std::chrono::milliseconds(value);
}

void Server::setMaxCommandDelay(
    const std::optional<std::chrono::milliseconds> value) {
  if (!value.has_value()) {
    maxCommandDelay_ms.store(-1);
    return;
  }
  if (value->count() <= 0) {
    throw std::invalid_argument("max_command_delay must be positive");
  }
  maxCommandDelay_ms.store(value->count());
}

bool Server::isRequireCommandTimeTag() const {
  return requireCommandTimeTag.load();
}

void Server::setRequireCommandTimeTag(const bool value) {
  requireCommandTimeTag.store(value);
}

void Server::setOnLateCommandCallback(py::object &callable) {
  py_onLateCommand.reset(callable);
}

bool Server::dropLateCommand(
    const std::shared_ptr<Remote::Message::IncomingMessage> &message) {
  const auto limit = maxCommandDelay_ms.load();
  if (limit < 0) {
    return false;
  }
  const auto info = message->getInfo();
  const auto tag = info ? info->getRecordedAtDateTime() : std::nullopt;
  if (!tag.has_value()) {
    return false; // no time tag: not a command of type 58..64
  }
  const auto delay = std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::system_clock::now() - tag->getTime());
  // an invalid time tag (IV) cannot prove the age of the command: fail closed
  if (!tag->isInvalid() && delay.count() <= limit && -delay.count() <= limit) {
    return false;
  }

  DEBUG_PRINT(Debug::Server,
              "asdu_handler] Drop late command " +
                  std::string(TypeID_toString(message->getType())) +
                  " | delay " + std::to_string(delay.count()) + " ms");
  if (py_onLateCommand.is_set()) {
    auto token = acquireNotificationToken("on_late_command");
    if (!token) {
      return true;
    }
    std::weak_ptr<Server> weakSelf = shared_from_this();
    scheduleTask([weakSelf, message = message->snapshot(), delay, token]() {
      auto self = weakSelf.lock();
      if (!self)
        return;
      DEBUG_PRINT(Debug::Server, "CALLBACK on_late_command");
      Module::ScopedGilAcquire const scoped("Server.on_late_command");
      self->py_onLateCommand.call(self, message, delay);
    });
  }
  return true;
}

bool Server::isAutoEndOfInitialization() const {
  return autoEndOfInitialization.load();
}

void Server::setAutoEndOfInitialization(const bool value) {
  autoEndOfInitialization.store(value);
}

bool Server::terminatesCommand(const IEC60870_5_TypeID type,
                               const bool selectAndExecute) const {
  // 101 7.4.7: C_SC, C_DC, C_RC use ACT_TERM; for C_SE it is optional, C_BO
  // is not named there (104 lists it with the termination primitives)
  if (!selectAndExecute && !directActivationTermination.load()) {
    return false; // v2: direct commands without termination
  }
  switch (Transformer::withoutTimeTag(type)) {
  case C_SC_NA_1:
  case C_DC_NA_1:
  case C_RC_NA_1:
    return true;
  case C_SE_NA_1:
  case C_SE_NB_1:
  case C_SE_NC_1:
    return setpointActivationTermination.load();
  case C_BO_NA_1:
    return bitstringActivationTermination.load();
  default:
    return false;
  }
}

void Server::scheduleCommandFollowUp(IMasterConnection connection,
                                     CS101_ASDU asdu,
                                     const std::uint_fast8_t originator,
                                     std::shared_ptr<Object::DataPoint> related,
                                     const bool terminate,
                                     const bool keepRelated) {
  // to the commanding client only; the id detects a connection object
  // recycled in the meantime
  const auto connectionId = getConnectionId(connection);
  if (!connectionId.has_value()) {
    return;
  }
  // the termination is built from the EXECUTE frame (S/E = 0)
  std::shared_ptr<std::remove_pointer_t<CS101_ASDU>> termination;
  if (terminate) {
    termination.reset(Remote::cloneAsdu(asdu, appLayerParameters),
                      [](CS101_ASDU a) {
                        if (a)
                          CS101_ASDU_destroy(a);
                      });
  }
  std::weak_ptr<Server> weakSelf = shared_from_this();
  std::weak_ptr<Object::DataPoint> weakRelated = related;
  const bool hasRelated = static_cast<bool>(related);
  const std::shared_ptr<Object::DataPoint> owned =
      keepRelated ? related : nullptr;
  const std::uint64_t id = connectionId.value();

  // scheduled after the ACT_CON was queued: ACT_CON, return information,
  // ACT_TERM (DEC-11)
  scheduleTask(
      [weakSelf, weakRelated, hasRelated, owned, termination, originator,
       connection, id]() {
        auto self = weakSelf.lock();
        if (!self)
          return; // Prevent running if `this` was destroyed

        (void)owned; // keeps the return information of a magic point alive
        if (hasRelated) {
          if (auto point = weakRelated.lock()) {
            try {
              self->transmit(
                  point,
                  // return information (COT 11) exists for single, double
                  // and step position only, other related points are sent
                  // spontaneously (104 clause 9, V3 plan C6)
                  Object::DataPoint::isReturnInformation(*point->getInfo())
                      ? CS101_COT_RETURN_INFO_REMOTE
                      : CS101_COT_SPONTANEOUS,
                  originator, connection, id);
            } catch (const std::exception &e) {
              std::cerr << "[c104.Server] asdu_handler] Auto transmit "
                           "related point failed for "
                        << TypeID_toString(point->getType()) << " at IOA "
                        << point->getInformationObjectAddress() << ": "
                        << e.what() << std::endl;
            }
          }
        }
        if (termination) {
          self->sendActivationTermination(connection, termination.get(), id);
        }
      },
      0);
}

std::shared_ptr<Object::DataPoint>
Server::mirrorReturnPoint(const std::shared_ptr<Object::Station> &station,
                          const std::shared_ptr<Object::DataPoint> &point) {
  try {
    auto info = Transformer::returnInformation(*point->getInfo());
    if (!info) {
      return nullptr;
    }
    // not added to the station: only the encoder needs a point
    return Object::DataPoint::create(
        point->getInformationObjectAddress(), std::move(info), std::nullopt,
        station, 0, std::nullopt, false, DIRECT_COMMAND, tickRate_ms);
  } catch (const std::exception &e) {
    DEBUG_PRINT(Debug::Server,
                "mirror] No return information: " + std::string(e.what()));
    return nullptr;
  }
}

bool Server::isCounterFreezeEnabled() const {
  return counterFreezeEnabled.load();
}

void Server::setCounterFreezeEnabled(const bool enabled) {
  counterFreezeEnabled.store(enabled);
}

std::uint_fast16_t Server::getTickRate_ms() const { return tickRate_ms; }

bool Server::connectionRequestHandler(void *parameter,
                                      const char *ipAddress) try {
  // ~Server() must not join this thread, see Module::ScopedThreadOwner.
  // Keyed by parameter and declared before instance, so the marker is
  // still active when the shared_ptr is released at the end of scope.
  Module::ScopedThreadOwner const owner(parameter);
  const auto instance = getInstance(parameter);
  if (!instance) {
    DEBUG_PRINT(Debug::Server, "Reject connection request in shutdown");
    return false;
  }

  // max_connections may have been lowered while running, see
  // setMaxOpenConnections()
  const auto maxOpen = instance->maxOpenConnections.load();
  if (maxOpen > 0 &&
      CS104_Slave_getOpenConnections(instance->slave) >= maxOpen) {
    DEBUG_PRINT(Debug::Server, "Reject connection request: max_connections");
    return false;
  }

  if (instance->py_onConnect.is_set()) {
    DEBUG_PRINT(Debug::Server, "CALLBACK on_connect");
    Module::ScopedGilAcquire const scoped("Server.on_connect");
    std::string const ip(ipAddress);
    // fail closed: a raising handler or an invalid return value rejects the
    // connection, the handler itself stays registered
    return instance->py_onConnect.call(instance, ip).value_or(false);
  }

  return true;
} catch (...) {
  // lib60870 calls this from C code: nothing may leave it
  reportContainedFailure("Server", "connection_request_handler");
  return false; // refuse the connection
}

void Server::connectionEventHandler(void *parameter,
                                    IMasterConnection connection,
                                    CS104_PeerConnectionEvent event) try {
  bool const debug = DEBUG_TEST(Debug::Server);
  std::chrono::steady_clock::time_point begin;
  if (debug) {
    begin = std::chrono::steady_clock::now();
  }

  // ~Server() must not join this thread, see Module::ScopedThreadOwner.
  // Keyed by parameter and declared before instance, so the marker is
  // still active when the shared_ptr is released at the end of scope.
  Module::ScopedThreadOwner const owner(parameter);
  const auto instance = getInstance(parameter);
  if (!instance) {
    DEBUG_PRINT(Debug::Server, "Ignore connection event " +
                                   PeerConnectionEvent_toString(event) +
                                   " in shutdown");
    return;
  }

  char ipAddrStr[60];
  IMasterConnection_getPeerAddress(connection, ipAddrStr, 60);

  // id of a connection that ended with this event, its selections are
  // dropped below, outside of connection_mutex (lock order, see select())
  std::optional<std::uint64_t> closedId;
  // id of a group connection that was stopped by STOPDT
  std::optional<std::uint64_t> stoppedId;
  {
    std::lock_guard<Module::GilAwareMutex> const lock(
        instance->connection_mutex);

    if (event == CS104_CON_EVENT_CONNECTION_OPENED) {
      // set as invalid receiver
      auto it = instance->connectionMap.find(connection);
      if (it == instance->connectionMap.end()) {
        instance->connectionMap.emplace(
            connection, instance->newPeerState(connection, ipAddrStr, false));
        ++instance->openConnections;
      } else {
        // lib60870 reused the connection object for a new peer without a
        // CLOSED event for the old one: new identity, old selections end.
        // The old peer is replaced by the new one, so the open count stays
        // the same.
        if (it->second.active) {
          --instance->activeConnections;
        }
        closedId = it->second.id;
        if (it->second.peer) {
          it->second.peer->markClosed();
        }
        it->second = instance->newPeerState(connection, ipAddrStr, false);
      }

    } else if (event == CS104_CON_EVENT_CONNECTION_CLOSED) {
      // set as invalid receiver
      auto it = instance->connectionMap.find(connection);
      if (it != instance->connectionMap.end()) {
        if (it->second.active) {
          --instance->activeConnections;
        }
        closedId = it->second.id;
        if (it->second.peer) {
          it->second.peer->markClosed();
        }
        instance->connectionMap.erase(it);
        // guarded: a CLOSED event without a matching OPENED entry must not
        // wrap the unsigned counter. All mutation happens under
        // connection_mutex, so the check-then-decrement is race free.
        if (instance->openConnections.load() > 0) {
          --instance->openConnections;
        }
      }

    } else if (event == CS104_CON_EVENT_ACTIVATED) {
      // set as valid receiver
      if (auto it = instance->connectionMap.find(connection);
          it == instance->connectionMap.end()) {
        instance->connectionMap.emplace(
            connection, instance->newPeerState(connection, ipAddrStr, true));
        ++instance->activeConnections;
      } else {
        if (!it->second.active) {
          ++instance->activeConnections;
        }
        it->second.active = true;
      }

    } else if (event == CS104_CON_EVENT_DEACTIVATED) {
      // set as invalid receiver
      auto it = instance->connectionMap.find(connection);
      if (it == instance->connectionMap.end()) {
        instance->connectionMap.emplace(
            connection, instance->newPeerState(connection, ipAddrStr, false));
      } else {
        if (it->second.active) {
          --instance->activeConnections;
          it->second.active = false;
        }
        // in a redundancy group STOPDT is a switch-over (104 10.2): the
        // selections and pending replies of this connection must not
        // survive on the stopped connection (G1)
        if (instance->buffersEvents()) {
          stoppedId = it->second.id;
        }
      }
    }
  }

  if (closedId.has_value()) {
    // synchronously: a new peer may receive the same connection object right
    // after this event and must not inherit a selection
    instance->dropConnectionSelections(closedId.value());
    instance->dropReplies(connection);
    instance->dropFileTransfer(connection);
  }
  if (stoppedId.has_value()) {
    instance->dropConnectionSelections(stoppedId.value());
    instance->dropReplies(connection);
    instance->dropFileTransfer(connection);
  }

  if (event == CS104_CON_EVENT_ACTIVATED) {
    // stations reset by a reset process command announce it now (DEC-13),
    // and on the first started connection after start() every other station
    // announces the local power on (101 7.4.1, DEC-12)
    std::set<std::uint_fast16_t> pending;
    {
      std::lock_guard<std::mutex> const lock(instance->resetPending_mutex);
      pending.swap(instance->resetPendingStations);
    }
    bool const announceStart =
        instance->startAnnouncementPending.exchange(false) &&
        instance->autoEndOfInitialization.load();
    if (!pending.empty() || announceStart) {
      // never enqueue here: lib60870 calls this handler with the
      // connection's stateLock held, and CS104_Slave_enqueueASDU takes the
      // openConnectionsLock, which the listening thread holds while it waits
      // for that stateLock (getFreeConnection): a lock order inversion
      std::weak_ptr<Server> weakSelf = instance->shared_from_this();
      try {
        instance->scheduleTask(
            [weakSelf, pending = std::move(pending), announceStart]() {
              auto self = weakSelf.lock();
              if (!self || !self->enabled.load()) {
                return;
              }
              for (const auto commonAddress : pending) {
                if (self->hasStation(commonAddress)) {
                  self->sendEndOfInitialization(
                      commonAddress, CS101_CauseOfInitialization::REMOTE_RESET);
                }
              }
              if (announceStart) {
                for (const auto &station : self->getStations()) {
                  const auto commonAddress = station->getCommonAddress();
                  if (pending.count(commonAddress) == 0) {
                    self->sendEndOfInitialization(
                        commonAddress,
                        CS101_CauseOfInitialization::LOCAL_POWER_ON);
                  }
                }
              }
            },
            -1);
      } catch (const std::exception &e) {
        std::cerr << "[c104.Server] connection_event_handler] Cannot schedule "
                     "end of initialization: "
                  << e.what() << std::endl;
      }
    }
  }

  if (debug) {
    const std::chrono::steady_clock::time_point end =
        std::chrono::steady_clock::now();
    DEBUG_PRINT_CONDITION(true, Debug::Server,
                          "connection_event_handler] Connection " +
                              PeerConnectionEvent_toString(event) + " by " +
                              std::string(ipAddrStr) + " | TOTAL " +
                              TICTOC(begin, end));
  }
} catch (...) {
  // lib60870 calls this from C code: nothing may leave it
  reportContainedFailure("Server", "connection_event_handler");
}

bool Server::transmit(std::shared_ptr<Object::DataPoint> point,
                      const CS101_CauseOfTransmission cause,
                      const uint_fast8_t originator,
                      IMasterConnection connection,
                      const std::optional<std::uint64_t> connectionId,
                      const std::optional<bool> timestamp, const bool test) {
  // double transmission (104 9.6): one spontaneous change is sent without
  // and then with time tag, both through the low-priority FIFO in this order
  if (cause == CS101_COT_SPONTANEOUS && !connection &&
      point->isDoubleTransmission()) {
    auto plain = Message::OutgoingMessage::create(point, false, false);
    plain->setCauseOfTransmission(cause);
    plain->setOriginatorAddress(originator);
    plain->setTest(test);
    auto tagged = Message::OutgoingMessage::create(point, false, true);
    tagged->setCauseOfTransmission(cause);
    tagged->setOriginatorAddress(originator);
    tagged->setTest(test);
    const bool first = send(std::move(plain), connection, connectionId);
    const bool second = send(std::move(tagged), connection, connectionId);
    return first && second;
  }

  // report a monitoring point, or lazy confirm a previous control command;
  // causes 1, 2 and 20..36 never carry a time tag (DEC-7)
  auto message = Message::OutgoingMessage::create(
      std::move(point), false, Transformer::resolveTimeTag(cause, timestamp));
  message->setCauseOfTransmission(cause);
  message->setOriginatorAddress(originator);
  message->setTest(test);
  return send(std::move(message), connection, connectionId);
}

bool Server::send(std::shared_ptr<Remote::Message::OutgoingMessage> message,
                  IMasterConnection connection,
                  const std::optional<std::uint64_t> connectionId) {
  // a spontaneous event waits in the group buffer of a redundancy group
  // mode until a master starts a connection (104 10.2, G1)
  const bool event =
      !connection && CS101_COT_SPONTANEOUS == message->getCauseOfTransmission();
  if (event ? !canTransmitEvent()
            : (!enabled.load() || !hasActiveConnections()))
    return false;

  Module::ScopedGilRelease const scoped("Server.send");

  bool const debug = DEBUG_TEST(Debug::Server);
  std::chrono::steady_clock::time_point begin;
  if (debug) {
    begin = std::chrono::steady_clock::now();
  }

  CS101_ASDU asdu = CS101_ASDU_create(
      appLayerParameters, message->isSequence(),
      message->getCauseOfTransmission(), message->getOriginatorAddress(),
      message->getCommonAddress(), message->isTest(), message->isNegative());

  // @todo add support for packed messages / multiple IOs in outgoing message
  CS101_ASDU_addInformationObject(asdu, message->getInformationObject());

  // @todo high vs low priority messages
  bool sent = true;
  if (!connection || CS101_COT_PERIODIC == message->getCauseOfTransmission() ||
      CS101_COT_SPONTANEOUS == message->getCauseOfTransmission())
    // low priority
    CS104_Slave_enqueueASDU(slave, asdu);
  else {
    // high priority, only to the given connection: verified under
    // connection_mutex, so a closed or recycled connection is skipped
    sent = sendToConnection(connection, connectionId, asdu);
  }

  CS101_ASDU_destroy(asdu);
  if (!sent) {
    return false;
  }

  if (debug) {
    const std::chrono::steady_clock::time_point end =
        std::chrono::steady_clock::now();
    DEBUG_PRINT_CONDITION(true, Debug::Server,
                          "send] Send " +
                              std::string(TypeID_toString(message->getType())) +
                              " | COT: " +
                              CS101_CauseOfTransmission_toString(
                                  message->getCauseOfTransmission()) +
                              " | TOTAL " + TICTOC(begin, end));
  }

  return true;
}

std::vector<Server::OwnedAsdu>
Server::encodeBatch(const std::shared_ptr<Remote::Message::Batch> &batch,
                    const bool autoTransmit) const {
  std::vector<OwnedAsdu> frames;
  // SQ = 1 only for consecutive objects of a type that defines it (E1)
  const bool sequence = batch->isSequence();
  const auto newAsdu = [&]() {
    return OwnedAsdu(CS101_ASDU_create(
        appLayerParameters, sequence, batch->getCauseOfTransmission(),
        batch->getOriginatorAddress(), batch->getCommonAddress(),
        batch->isTest(), batch->isNegative()));
  };
  OwnedAsdu asdu = newAsdu();

  for (auto &point : batch->getPoints()) {

    // Update all (!) data points before transmitting them
    if (autoTransmit) {
      point->onBeforeAutoTransmit();
    } else {
      point->onBeforeRead();
    }

    try {
      // catch exception in create, if point was detached in meanwhile;
      // every object in the form of the batch's type id
      auto message = Remote::Message::OutgoingMessage::create(
          point, false, batch->isTimestamped());

      if (!CS101_ASDU_addInformationObject(asdu.get(),
                                           message->getInformationObject())) {
        // ASDU full: keep it and continue in a new one
        frames.push_back(std::move(asdu));
        asdu = newAsdu();
        if (!CS101_ASDU_addInformationObject(asdu.get(),
                                             message->getInformationObject())) {
          DEBUG_PRINT(Debug::Server, "Dropped message for inventory, "
                                     "cannot be added to new ASDU: " +
                                         std::to_string(message->getIOA()));
        }
      }

    } catch (const std::exception &e) {
      DEBUG_PRINT(Debug::Server,
                  "Skip invalid point (ioa: " +
                      std::to_string(point->getInformationObjectAddress()) +
                      ") in Batch: " + std::string(e.what()));
    }
  }

  if (CS101_ASDU_getNumberOfElements(asdu.get()) > 0) {
    frames.push_back(std::move(asdu));
  }
  return frames;
}

bool Server::sendBatch(std::shared_ptr<Remote::Message::Batch> batch,
                       IMasterConnection connection, const bool autoTransmit) {
  const bool event =
      !connection && CS101_COT_SPONTANEOUS == batch->getCauseOfTransmission();
  if (event ? !canTransmitEvent()
            : (!enabled.load() || !hasActiveConnections()))
    return false;

  Module::ScopedGilRelease const scoped("Server.sendBatch");

  bool const debug = DEBUG_TEST(Debug::Server);
  std::chrono::steady_clock::time_point begin;
  if (debug) {
    begin = std::chrono::steady_clock::now();
  }

  if (!batch->hasPoints()) {
    DEBUG_PRINT(Debug::Server, "Empty batch");
    return false;
  }

  auto frames = encodeBatch(batch, autoTransmit);
  if (connection) {
    // replies of one connection keep their order behind earlier replies
    queueReply(connection, std::move(frames));
  } else {
    // periodic, background and spontaneous data: low-priority FIFO of every
    // connection (lib60870 drops its oldest entry when it is full)
    for (const auto &frame : frames) {
      CS104_Slave_enqueueASDU(slave, frame.get());
    }
  }

  if (debug) {
    const std::chrono::steady_clock::time_point end =
        std::chrono::steady_clock::now();
    DEBUG_PRINT_CONDITION(true, Debug::Server,
                          "send] Send Batch " +
                              std::string(TypeID_toString(batch->getType())) +
                              " | COT: " +
                              CS101_CauseOfTransmission_toString(
                                  batch->getCauseOfTransmission()) +
                              " | TOTAL " + TICTOC(begin, end));
  }

  return true;
}

void Server::sendActivationConfirmation(IMasterConnection connection,
                                        CS101_ASDU asdu, bool negative) {
  // manipulate copy instead of original asdu
  CS101_ASDU cp = CS101_ASDU_clone(asdu, nullptr);
  CS101_ASDU_setCOT(cp, CS101_COT_ACTIVATION_CON);
  CS101_ASDU_setNegative(cp, negative);

  if (!sendToConnection(connection, std::nullopt, cp)) {
    DEBUG_PRINT(Debug::Server,
                "send_activation_confirmation] Connection not found, skip");
  }
  CS101_ASDU_destroy(cp);
}

void Server::sendClockSyncConfirmation(IMasterConnection connection,
                                       CS101_ASDU asdu,
                                       const Object::DateTime &before,
                                       const bool negative) {
  // collect the target stations first: station_mutex must not be taken while
  // connection_mutex is held (sendToConnection)
  std::vector<std::shared_ptr<Object::Station>> targets;
  if (isGlobalCommonAddress(CS101_ASDU_getCA(asdu))) {
    targets = getStations();
  } else if (auto station = getStation(CS101_ASDU_getCA(asdu))) {
    targets.push_back(station);
  }

  for (const auto &station : targets) {
    sCP56Time2a time{};
    try {
      station->getTimeSettings().encode(before, time);
    } catch (const std::exception &e) {
      // wall clock outside 2000..2099 in the station's timezone
      DEBUG_PRINT(Debug::Server,
                  "send_clock_sync_confirmation] Cannot encode time: " +
                      std::string(e.what()));
      continue;
    }
    CS101_ASDU cp = CS101_ASDU_create(
        appLayerParameters, false, CS101_COT_ACTIVATION_CON,
        CS101_ASDU_getOA(asdu), static_cast<int>(station->getCommonAddress()),
        false, negative);
    auto io = ClockSynchronizationCommand_create(nullptr, 0, &time);
    CS101_ASDU_addInformationObject(cp,
                                    reinterpret_cast<InformationObject>(io));
    if (!sendToConnection(connection, std::nullopt, cp)) {
      DEBUG_PRINT(Debug::Server,
                  "send_clock_sync_confirmation] Connection not found, skip");
    }
    ClockSynchronizationCommand_destroy(io);
    CS101_ASDU_destroy(cp);
  }
}

void Server::markClockSynchronized(const std::uint_fast16_t commonAddress) {
  if (isGlobalCommonAddress(commonAddress)) {
    for (const auto &station : getStations()) {
      station->markClockSynchronized();
    }
  } else if (auto station = getStation(commonAddress)) {
    station->markClockSynchronized();
  }
}

void Server::sendStationReply(IMasterConnection connection, CS101_ASDU asdu,
                              const std::uint_fast16_t commonAddress,
                              const CS101_CauseOfTransmission cause,
                              const bool negative) {
  auto cp = makeStationReply(asdu, commonAddress, cause, negative);
  if (!cp) {
    return;
  }
  if (!sendToConnection(connection, std::nullopt, cp.get(), false)) {
    DEBUG_PRINT(Debug::Server, "send_station_reply] Not sent");
  }
}

void Server::sendNegativeMirror(IMasterConnection connection, CS101_ASDU asdu,
                                const CS101_CauseOfTransmission cause) {
  // raw clone: the type octet may be unknown (above 127)
  CS101_ASDU cp = Remote::cloneAsdu(asdu, appLayerParameters);
  if (!cp) {
    return;
  }
  CS101_ASDU_setCOT(cp, cause);
  CS101_ASDU_setNegative(cp, true);
  // the mirror keeps the requested common address, even the global one
  if (!sendToConnection(connection, std::nullopt, cp, false)) {
    DEBUG_PRINT(Debug::Server,
                "send_negative_mirror] Connection not found, skip");
  }
  CS101_ASDU_destroy(cp);
}

void Server::sendDeactivationConfirmation(IMasterConnection connection,
                                          CS101_ASDU asdu, bool negative) {
  // manipulate copy instead of original asdu
  CS101_ASDU cp = CS101_ASDU_clone(asdu, nullptr);
  CS101_ASDU_setCOT(cp, CS101_COT_DEACTIVATION_CON);
  CS101_ASDU_setNegative(cp, negative);

  if (!sendToConnection(connection, std::nullopt, cp)) {
    DEBUG_PRINT(Debug::Server,
                "send_deactivation_confirmation] Connection not found, skip");
  }
  CS101_ASDU_destroy(cp);
}

void Server::sendActivationTermination(
    IMasterConnection connection, CS101_ASDU asdu,
    const std::optional<std::uint64_t> connectionId) {
  // manipulate copy instead of original asdu
  CS101_ASDU cp = CS101_ASDU_clone(asdu, nullptr);
  CS101_ASDU_setCOT(cp, CS101_COT_ACTIVATION_TERMINATION);

  if (!sendToConnection(connection, connectionId, cp)) {
    DEBUG_PRINT(Debug::Server,
                "send_activation_termination] Connection not found, skip");
  }
  CS101_ASDU_destroy(cp);
}

bool Server::sendToConnection(IMasterConnection connection,
                              const std::optional<std::uint64_t> connectionId,
                              CS101_ASDU asdu, const bool expandGlobal) {
  // collect the target common addresses first: station_mutex must not be
  // taken while connection_mutex is held
  const bool global =
      expandGlobal && isGlobalCommonAddress(CS101_ASDU_getCA(asdu));
  std::vector<std::uint16_t> commonAddresses;
  if (global) {
    for (const auto &s : getStations()) {
      commonAddresses.push_back(s->getCommonAddress());
    }
  }

  // verify and send under the lock, so that the connection cannot be closed
  // and handed to a new peer in between (IMasterConnection_sendASDU only
  // enqueues and does not block)
  std::lock_guard<Module::GilAwareMutex> const lock(connection_mutex);
  auto it = connectionMap.find(connection);
  if (it == connectionMap.end()) {
    return false;
  }
  if (connectionId.has_value() && it->second.id != connectionId.value()) {
    DEBUG_PRINT(Debug::Server, "send_to_connection] Connection object was "
                               "reused by another peer, skip");
    return false;
  }

  // the high-priority queue refuses an ASDU when it is full (E1)
  bool queued = true;
  if (global) {
    DEBUG_PRINT(Debug::Server, "send_to_connection] to all MTUs (global CA)");
    for (const auto ca : commonAddresses) {
      CS101_ASDU_setCA(asdu, ca);
      queued = IMasterConnection_sendASDU(connection, asdu) && queued;
    }
  } else {
    DEBUG_PRINT(Debug::Server, "send_to_connection] to requesting MTU CA=" +
                                   std::to_string(CS101_ASDU_getCA(asdu)));
    queued = IMasterConnection_sendASDU(connection, asdu);
  }
  if (!queued) {
    DEBUG_PRINT(Debug::Server,
                "send_to_connection] High-priority queue full, ASDU dropped");
  }
  return queued;
}

Server::EnqueueResult
Server::enqueueToConnection(IMasterConnection connection,
                            const std::uint64_t connectionId, CS101_ASDU asdu) {
  std::lock_guard<Module::GilAwareMutex> const lock(connection_mutex);
  auto it = connectionMap.find(connection);
  if (it == connectionMap.end() || it->second.id != connectionId) {
    return EnqueueResult::GONE;
  }
  return IMasterConnection_sendASDU(connection, asdu) ? EnqueueResult::SENT
                                                      : EnqueueResult::FULL;
}

void Server::countSentFrame(IMasterConnection connection) {
  void *const key = connection;
  for (auto &slot : sentCounters) {
    void *current = slot.key.load();
    if (current == nullptr) {
      // claim a free slot; another connection thread may win it
      if (slot.key.compare_exchange_strong(current, key)) {
        current = key;
      }
    }
    if (current == key) {
      slot.count.fetch_add(1);
      return;
    }
  }
  // more connection objects than slots: the replies then rely on the queue
  // refusing ASDUs (FULL) instead of the sent count
}

std::uint64_t Server::sentFrames(IMasterConnection connection) const {
  void *const key = connection;
  for (const auto &slot : sentCounters) {
    void *const current = slot.key.load();
    if (current == key) {
      return slot.count.load();
    }
    if (current == nullptr) {
      break;
    }
  }
  return 0;
}

Server::OwnedAsdu Server::makeStationReply(
    CS101_ASDU asdu, const std::uint_fast16_t commonAddress,
    const CS101_CauseOfTransmission cause, const bool negative) const {
  OwnedAsdu cp(Remote::cloneAsdu(asdu, appLayerParameters));
  if (cp) {
    CS101_ASDU_setCA(cp.get(), static_cast<int>(commonAddress));
    CS101_ASDU_setCOT(cp.get(), cause);
    CS101_ASDU_setNegative(cp.get(), negative);
  }
  return cp;
}

void Server::queueReply(IMasterConnection connection,
                        std::vector<OwnedAsdu> frames,
                        const std::optional<std::uint64_t> expectedId) {
  const auto connectionId = getConnectionId(connection);
  if (!connectionId.has_value()) {
    DEBUG_PRINT(Debug::Server, "queue_reply] Connection not found, skip");
    return;
  }
  if (expectedId.has_value() && expectedId != connectionId) {
    // the requesting peer is gone, its connection object serves another one
    DEBUG_PRINT(Debug::Server, "queue_reply] Connection was reused, skip");
    return;
  }
  {
    std::lock_guard<std::mutex> const lock(reply_mutex);
    auto &queue = replyQueues[connection];
    if (queue.connectionId != connectionId.value()) {
      // a new peer on a recycled connection object starts from scratch
      queue.frames.clear();
      queue.connectionId = connectionId.value();
      queue.outstanding = 0;
      queue.lastSent = sentFrames(connection);
    }
    for (auto &frame : frames) {
      if (frame) {
        queue.frames.push_back(std::move(frame));
      }
    }
  }
  pumpReplies(connection, false);
}

void Server::pumpReplies(IMasterConnection connection, const bool fromTask) {
  std::lock_guard<std::mutex> const lock(reply_mutex);
  auto it = replyQueues.find(connection);
  if (it == replyQueues.end()) {
    return;
  }
  auto &queue = it->second;
  if (fromTask) {
    queue.scheduled = false;
  }

  // every I frame sent since the last pump left the queue; frames of other
  // origin count as well, which only lets the next portion start earlier
  const auto sent = sentFrames(connection);
  const auto drained = sent - queue.lastSent;
  queue.lastSent = sent;
  queue.outstanding =
      drained >= queue.outstanding ? 0 : queue.outstanding - drained;

  while (!queue.frames.empty() && queue.outstanding < REPLY_HIGH_WATER) {
    const auto result = enqueueToConnection(connection, queue.connectionId,
                                            queue.frames.front().get());
    if (result == EnqueueResult::GONE) {
      DEBUG_PRINT(Debug::Server, "pump_replies] Connection closed, drop " +
                                     std::to_string(queue.frames.size()) +
                                     " replies");
      replyQueues.erase(it);
      return;
    }
    if (result == EnqueueResult::FULL) {
      break; // retried below, nothing is lost
    }
    queue.frames.pop_front();
    ++queue.outstanding;
  }

  if (queue.frames.empty() || queue.scheduled || !enabled.load()) {
    return;
  }
  queue.scheduled = true;
  std::weak_ptr<Server> weakSelf = shared_from_this();
  scheduleTask(
      [weakSelf, connection]() {
        if (auto self = weakSelf.lock()) {
          self->pumpReplies(connection, true);
        }
      },
      REPLY_RETRY_MS);
}

void Server::handleParameter(
    IMasterConnection connection,
    const std::shared_ptr<Remote::Message::IncomingMessage> &message,
    const std::shared_ptr<Object::DataPoint> &point) {
  // each parameter has its own address and kind: a request of another kind
  // is refused without asking the application
  const auto requested =
      std::dynamic_pointer_cast<Object::Parameter>(message->getInfo());
  const auto current =
      std::dynamic_pointer_cast<Object::Parameter>(point->getInfo());
  CommandResponseState state = RESPONSE_STATE_FAILURE;
  // a magic point takes every parameter (mirror, V3 plan I2)
  if (requested && (point->isMagic() ||
                    (current && requested->getKind() == current->getKind()))) {
    // without on_receive the parameter is accepted, as commands are
    state = point->onReceive(message);
    if (state != RESPONSE_STATE_FAILURE) {
      // the loaded value is the server's own value in operation now
      // in one step: a value another thread assigns at this moment stays
      point->makeParameterWritable();
    }
  }
  if (state == RESPONSE_STATE_NONE) {
    return; // the application confirms itself
  }
  // the confirmation carries the value in operation, the new one or the old
  // one (101 7.4.9)
  try {
    auto confirmation = Remote::Message::OutgoingMessage::create(point, false);
    confirmation->setCauseOfTransmission(CS101_COT_ACTIVATION_CON);
    confirmation->setOriginatorAddress(message->getOriginatorAddress());
    confirmation->setNegative(state != RESPONSE_STATE_SUCCESS);
    send(std::move(confirmation), connection, getConnectionId(connection));
  } catch (const std::exception &e) {
    DEBUG_PRINT(Debug::Server,
                "parameter] Confirmation failed: " + std::string(e.what()));
  }
}

void Server::dropReplies(IMasterConnection connection) {
  std::lock_guard<std::mutex> const lock(reply_mutex);
  replyQueues.erase(connection);
}

void Server::sendEndOfInitialization(
    const std::uint_fast16_t commonAddress,
    const CS101_CauseOfInitialization cause) const {

  // lib60870 creates the event buffers in CS104_Slave_start() and does not
  // test them for NULL: nothing to signal to before the first start
  if (!queuesReady.load()) {
    return;
  }

  Module::ScopedGilRelease const scoped("Server.send");

  bool const debug = DEBUG_TEST(Debug::Server);
  std::chrono::steady_clock::time_point begin;
  if (debug) {
    begin = std::chrono::steady_clock::now();
  }

  auto io = EndOfInitialization_create(nullptr, static_cast<uint8_t>(cause));

  CS101_ASDU asdu =
      CS101_ASDU_create(appLayerParameters, false, CS101_COT_INITIALIZED, 0,
                        commonAddress, false, false);
  CS101_ASDU_addInformationObject(asdu,
                                  reinterpret_cast<InformationObject>(io));
  CS104_Slave_enqueueASDU(slave, asdu);
  CS101_ASDU_destroy(asdu);
  EndOfInitialization_destroy(io);

  if (debug) {
    DEBUG_PRINT_CONDITION(
        true, Debug::Server,
        "send] Send M_EI_NA_1 | COI: " + CauseOfInitialization_toString(cause) +
            " | TOTAL " + TICTOCNOW(begin));
  }
}

void Server::sendPeriodicInventory() {
  if (!enabled.load() || !hasActiveConnections())
    return;

  bool const debug = DEBUG_TEST(Debug::Server);

  // always initialize begin, as it is used for cyclic report interval
  const std::chrono::steady_clock::time_point begin =
      std::chrono::steady_clock::now();

  bool empty = true;

  // batch messages per station by cause and type
  std::map<std::pair<CS101_CauseOfTransmission, IEC60870_5_TypeID>,
           std::shared_ptr<Remote::Message::Batch>>
      batchMap;

  for (const auto &station : getStations()) {
    // background scan (101 7.4.13, E4): states and measured values without
    // their own periodic transmission, COT 2, untagged, low priority
    const bool backgroundScan = station->takeBackgroundScan(begin);
    for (const auto &point : station->getPoints()) {
      if (backgroundScan && point->getReportInterval_ms() == 0 &&
          point->isInterrogationEnabled() &&
          point->getInfo()->getCategory() ==
              Object::InfoCategory::MONITORING_STATUS) {
        try {
          const auto type = Transformer::asType(*point->getInfo(), false);
          const auto key = std::make_pair(CS101_COT_BACKGROUND_SCAN, type);
          auto g = batchMap.find(key);
          if (g == batchMap.end()) {
            auto b = Remote::Message::Batch::create(CS101_COT_BACKGROUND_SCAN);
            b->addPoint(point);
            batchMap[key] = std::move(b);
            empty = false;
          } else {
            g->second->addPoint(point);
          }
        } catch (const std::exception &e) {
          DEBUG_PRINT(Debug::Server, "Invalid point for background scan: " +
                                         std::string(e.what()));
        }
        continue;
      }

      // enabled cyclic report and ready for cyclic transmission ? (only
      // monitoring points SP,DP,ST,ME,BO + IT accept report_ms)
      const auto next = point->nextReportAt();
      if (!next.has_value() || begin < next.value())
        continue;

      try {
        // cause per type (104 clause 9, V3 plan C6): measured values are
        // periodic (COT 1), states background scan (COT 2), counters
        // spontaneous (COT 3); COT 1 and 2 never carry a time tag
        const auto pointInfo = point->getInfo();
        CS101_CauseOfTransmission cause = CS101_COT_BACKGROUND_SCAN;
        if (pointInfo->getCategory() ==
            Object::InfoCategory::MONITORING_COUNTER) {
          cause = CS101_COT_SPONTANEOUS;
        } else if (dynamic_cast<const Object::NormalizedInfo *>(
                       pointInfo.get()) ||
                   dynamic_cast<const Object::ScaledInfo *>(pointInfo.get()) ||
                   dynamic_cast<const Object::ShortInfo *>(pointInfo.get())) {
          cause = CS101_COT_PERIODIC;
        }
        const auto type = Transformer::asType(
            *pointInfo,
            Transformer::timeTagAllowed(cause) && point->isTimestamped());
        const auto key = std::make_pair(cause, type);

        // add message to group
        auto g = batchMap.find(key);
        if (g == batchMap.end()) {
          auto b = Remote::Message::Batch::create(cause);
          b->addPoint(point);
          batchMap[key] = std::move(b);
          empty = false;
        } else {
          g->second->addPoint(point);
        }
      } catch (const std::exception &e) {
        DEBUG_PRINT(Debug::Server, "Invalid point message for inventory: " +
                                       std::string(e.what()));
      }
    }

    // send batched messages of current station
    for (auto &batch : batchMap) {
      sendBatch(std::move(batch.second), nullptr, true);
    }
    batchMap.clear();
  }

  if (!empty && debug) {
    DEBUG_PRINT_CONDITION(true, Debug::Server,
                          "auto_transmit] TOTAL " + TICTOCNOW(begin));
  }
}

std::shared_ptr<Remote::Message::IncomingMessage>
Server::getValidMessage(IMasterConnection connection, CS101_ASDU asdu) {
  try {
    // decode time tags in the addressed station's timezone (V3 plan DEC-5),
    // UTC for the global common address
    const auto station = getStation(CS101_ASDU_getCA(asdu));
    auto message = Remote::Message::IncomingMessage::create(
        asdu, appLayerParameters,
        station ? station->getTimeSettings() : Object::StationTime{});
    {
      // the message knows its sender: the application may answer later
      std::shared_ptr<Remote::Peer> peer;
      {
        std::lock_guard<Module::GilAwareMutex> const lock(connection_mutex);
        if (const auto it = connectionMap.find(connection);
            it != connectionMap.end()) {
          peer = it->second.peer;
        }
      }
      std::weak_ptr<Server> weakSelf = shared_from_this();
      message->setSender(
          std::move(peer),
          [weakSelf](const Remote::Message::IncomingMessage &received,
                     const CS101_CauseOfTransmission cause,
                     const bool negative) {
            const auto self = weakSelf.lock();
            return self && self->replyTo(received, cause, negative);
          });
    }

    // test COT: exactly one reply, the negative mirror (101 7.2.3, DEC-18)
    if (!message->isValidCauseOfTransmission()) {
      onUnexpectedMessage(connection, message, INVALID_COT);
      return {nullptr};
    }

    // test CA
    if (!hasStation(message->getCommonAddress())) {
      onUnexpectedMessage(connection, std::move(message), UNKNOWN_CA);
      return {nullptr};
    }

    return std::move(message);
  } catch (const Remote::Message::RejectedMessageError &e) {
    // unknown or excluded type, global CA not permitted: negative mirror
    DEBUG_PRINT(Debug::Server,
                "get_valid_message] Rejected: " + std::string(e.what()));
    sendNegativeMirror(connection, asdu, e.cause);
  } catch (const std::exception &e) {
    DEBUG_PRINT(Debug::Server, "get_valid_message] Invalid message format: " +
                                   std::string(e.what()));
  }
  return {nullptr};
}

bool Server::isCAAllowedHandler(void *parameter, const int ca) try {
  // lib60870 answers the test command itself and confirms it for any common
  // address: only C_TS_TA_1 is checked here, so an unknown station gets COT
  // 46 (104 8.8, V3 plan D10). Every other type reaches the handlers of this
  // class, which answer an unknown common address themselves and notify
  // on_unexpected_message
  if (receivedTypeId != C_TS_TA_1) {
    return true;
  }
  Module::ScopedThreadOwner const owner(parameter);
  const auto instance = getInstance(parameter);
  if (!instance) {
    return true; // shutdown: lib60870 answers as before
  }
  return instance->hasStation(static_cast<std::uint_fast16_t>(ca));
} catch (...) {
  // lib60870 calls this from C code: nothing may leave it
  reportContainedFailure("Server", "allowed_ca_handler");
  return false;
}

void Server::rawMessageHandler(void *parameter, IMasterConnection connection,
                               uint_fast8_t *msg, int msgSize, bool sent) try {
  if (!sent) {
    // APCI: start, length, 4 control octets (bit 0 of the first = 0 for I
    // frames), then the ASDU starting with its type identification
    receivedTypeId =
        (msgSize > 6 && (msg[2] & 1) == 0) ? static_cast<int>(msg[6]) : -1;
  }

  // ~Server() must not join this thread, see Module::ScopedThreadOwner.
  // Keyed by parameter and declared before instance, so the marker is
  // still active when the shared_ptr is released at the end of scope.
  Module::ScopedThreadOwner const owner(parameter);
  const auto instance = getInstance(parameter);
  if (!instance) {
    DEBUG_PRINT(Debug::Server, "Ignore raw message in shutdown");
    return;
  }

  if (sent) {
    // I frames only: S and U frames never carry a queued ASDU
    if (msgSize > 6 && (msg[2] & 1) == 0) {
      instance->countSentFrame(connection);
    }
    instance->onSendRaw(msg, msgSize);
  } else {
    instance->onReceiveRaw(msg, msgSize);
  }
} catch (...) {
  // lib60870 calls this from C code: nothing may leave it
  reportContainedFailure("Server", "raw_message_handler");
}

bool Server::interrogationHandler(void *parameter, IMasterConnection connection,
                                  CS101_ASDU asdu,
                                  QualifierOfInterrogation qoi) try {
  bool const debug = DEBUG_TEST(Debug::Server);
  std::chrono::steady_clock::time_point begin;
  if (debug) {
    begin = std::chrono::steady_clock::now();
  }

  // ~Server() must not join this thread, see Module::ScopedThreadOwner.
  // Keyed by parameter and declared before instance, so the marker is
  // still active when the shared_ptr is released at the end of scope.
  Module::ScopedThreadOwner const owner(parameter);
  const auto instance = getInstance(parameter);
  if (!instance) {
    DEBUG_PRINT(Debug::Server, "Reject interrogation command in shutdown");
    return false;
  }

  if (auto message = instance->getValidMessage(connection, asdu)) {

    if (message->getCauseOfTransmission() != CS101_COT_ACTIVATION) {
      // lib60870 also passes DEACTIVATION: c104 does not cancel a running
      // interrogation. Never treat it as a new activation. The negative
      // DEACT_CON is the complete answer.
      instance->sendDeactivationConfirmation(connection, asdu, true);
    } else if (qoi >= IEC60870_QOI_STATION && qoi <= IEC60870_QOI_GROUP_16) {
      // QOI 20: station interrogation, 21..36: group 1..16 (101 7.2.6.22,
      // 7.4.5); the responses use COT = QOI and no time tag. With the global
      // common address every station answers on its own: ACT_CON, data,
      // ACT_TERM, each with its own common address (V3 plan D2)
      const auto commonAddress = CS101_ASDU_getCA(asdu);
      const auto cause = static_cast<CS101_CauseOfTransmission>(qoi);
      const int group = qoi - IEC60870_QOI_STATION;

      for (const auto &station : instance->getStations()) {
        if (!isGlobalCommonAddress(commonAddress) &&
            station->getCommonAddress() != commonAddress) {
          continue;
        }
        const auto stationAddress = station->getCommonAddress();
        // ACT_CON, data and ACT_TERM of a station go through the reply queue
        // of the connection in this order (E1)
        std::vector<OwnedAsdu> frames;
        frames.push_back(instance->makeStationReply(
            asdu, stationAddress, CS101_COT_ACTIVATION_CON, false));

        // states and measured values: types 1, 3, 5, 7, 9, 11, 13, 20 and
        // 21, always without time tag (101 7.4.5 table 17)
        const auto members =
            group == 0 ? station->getPoints() : station->getGroup(group);
        std::map<IEC60870_5_TypeID, std::shared_ptr<Remote::Message::Batch>>
            batchMap;
        for (const auto &point : members) {
          const auto pointInfo = point->getInfo();
          // points with interrogation_enabled = False are skipped (DEC-8);
          // parameters of measured values are reported too (101 7.4.9)
          const auto category = pointInfo->getCategory();
          if ((category != Object::InfoCategory::MONITORING_STATUS &&
               category != Object::InfoCategory::PARAMETER) ||
              !point->isInterrogationEnabled())
            continue;
          try {
            const auto type = Transformer::asType(*pointInfo, false);
            auto g = batchMap.find(type);
            if (g == batchMap.end()) {
              auto b = Remote::Message::Batch::create(cause);
              b->setOriginatorAddress(message->getOriginatorAddress());
              b->addPoint(point);
              batchMap[type] = std::move(b);
            } else {
              g->second->addPoint(point);
            }
          } catch (const std::exception &e) {
            DEBUG_PRINT(Debug::Server,
                        "Invalid point message for interrogation: " +
                            std::string(e.what()));
          }
        }
        for (auto &batch : batchMap) {
          for (auto &frame : instance->encodeBatch(batch.second, false)) {
            frames.push_back(std::move(frame));
          }
        }

        // an empty group still gets ACT_CON and ACT_TERM
        frames.push_back(instance->makeStationReply(
            asdu, stationAddress, CS101_COT_ACTIVATION_TERMINATION, false));
        instance->queueReply(connection, std::move(frames));
      }
    } else {
      // qualifiers other than 20..36 are not defined: refused (DEC-18)
      instance->sendActivationConfirmation(connection, asdu, true);

      instance->onUnexpectedMessage(connection, message, UNIMPLEMENTED_GROUP);
    }
  }

  if (debug) {
    char ipAddrStr[60];
    IMasterConnection_getPeerAddress(connection, ipAddrStr, 60);

    DEBUG_PRINT_CONDITION(true, Debug::Server,
                          "interrogation_handler]"
                          " | IP " +
                              std::string(ipAddrStr) + " | OA " +
                              std::to_string(CS101_ASDU_getOA(asdu)) +
                              " | CA " +
                              std::to_string(CS101_ASDU_getCA(asdu)) +
                              " | TOTAL " + TICTOCNOW(begin));
  }
  return true;
} catch (...) {
  // lib60870 calls this from C code: nothing may leave it
  reportContainedFailure("Server", "interrogation_handler");
  return true; // no further reply by lib60870
}

bool Server::counterInterrogationHandler(void *parameter,
                                         IMasterConnection connection,
                                         CS101_ASDU asdu,
                                         QualifierOfCIC qcc) try {
  bool const debug = DEBUG_TEST(Debug::Server);
  std::chrono::steady_clock::time_point begin;
  if (debug) {
    begin = std::chrono::steady_clock::now();
  }

  // ~Server() must not join this thread, see Module::ScopedThreadOwner.
  // Keyed by parameter and declared before instance, so the marker is
  // still active when the shared_ptr is released at the end of scope.
  Module::ScopedThreadOwner const owner(parameter);
  const auto instance = getInstance(parameter);
  if (!instance) {
    DEBUG_PRINT(Debug::Server,
                "Reject counter interrogation command in shutdown");
    return false;
  }

  if (auto message = instance->getValidMessage(connection, asdu)) {

    const auto rqt =
        static_cast<CS101_QualifierOfCounterInterrogation>(qcc & 0b00111111);
    const auto frz = static_cast<CS101_FreezeOfCounterInterrogation>(
        (qcc >> 6) & 0b00000011);

    if (message->getCauseOfTransmission() != CS101_COT_ACTIVATION) {
      // see interrogationHandler: a DEACTIVATION is never a new activation
      instance->sendDeactivationConfirmation(connection, asdu, true);
    } else if (rqt >= CS101_QualifierOfCounterInterrogation::GROUP_1 &&
               rqt <= CS101_QualifierOfCounterInterrogation::GENERAL &&
               (frz == CS101_FreezeOfCounterInterrogation::READ ||
                instance->isCounterFreezeEnabled())) {
      // validated: CA, COT, RQT, FRZ, option (DEC-9); RQT 1..4 select counter
      // group 1..4 (COT 38..41), RQT 5 all counters (COT 37). With the
      // global common address every station answers on its own (as D2).
      const auto commonAddress = CS101_ASDU_getCA(asdu);
      const bool general =
          rqt == CS101_QualifierOfCounterInterrogation::GENERAL;
      const auto cause = static_cast<CS101_CauseOfTransmission>(
          general
              ? CS101_COT_REQUESTED_BY_GENERAL_COUNTER
              : CS101_COT_REQUESTED_BY_GENERAL_COUNTER + static_cast<int>(rqt));

      for (const auto &station : instance->getStations()) {
        if (!isGlobalCommonAddress(commonAddress) &&
            station->getCommonAddress() != commonAddress) {
          continue;
        }
        const auto stationAddress = station->getCommonAddress();
        Object::DataPointVector members;
        for (const auto &point :
             general ? station->getPoints()
                     : station->getGroup(static_cast<int>(rqt), true)) {
          // a magic point takes no part in counter interrogation (DEC-I7)
          if (!point->isMagic() &&
              point->getInfo()->getCategory() ==
                  Object::InfoCategory::MONITORING_COUNTER) {
            members.push_back(point);
          }
        }

        std::vector<OwnedAsdu> frames;
        frames.push_back(instance->makeStationReply(
            asdu, stationAddress, CS101_COT_ACTIVATION_CON, false));

        if (frz != CS101_FreezeOfCounterInterrogation::READ) {
          // the ACT_CON is queued before the spontaneous readings below
          instance->queueReply(connection, std::move(frames));
          // freeze / freeze with reset / reset: ACT_CON only, no data and no
          // ACT_TERM (101 7.4.8 mode C); points with transmit_on_freeze send
          // the frozen reading spontaneously after the ACT_CON (mode D)
          for (const auto &point : members) {
            try {
              if (frz == CS101_FreezeOfCounterInterrogation::COUNTER_RESET) {
                point->resetCounter();
                continue;
              }
              point->freezeCounter(
                  frz == CS101_FreezeOfCounterInterrogation::FREEZE_WITH_RESET);
              if (point->isTransmitOnFreeze()) {
                instance->transmit(point, CS101_COT_SPONTANEOUS);
              }
            } catch (const std::exception &e) {
              DEBUG_PRINT(Debug::Server,
                          "counter_interrogation] Freeze failed: " +
                              std::string(e.what()));
            }
          }
          continue;
        }

        // read: frozen values (running if never frozen), M_IT_NA_1 or
        // M_IT_TB_1 as selected by Point.timestamped
        std::map<IEC60870_5_TypeID, std::shared_ptr<Remote::Message::Batch>>
            batchMap;
        for (const auto &point : members) {
          try {
            const auto type = point->getType();
            auto g = batchMap.find(type);
            if (g == batchMap.end()) {
              auto b = Remote::Message::Batch::create(cause);
              b->setOriginatorAddress(message->getOriginatorAddress());
              b->addPoint(point);
              batchMap[type] = std::move(b);
            } else {
              g->second->addPoint(point);
            }
          } catch (const std::exception &e) {
            DEBUG_PRINT(Debug::Server,
                        "Invalid point message for counter interrogation: " +
                            std::string(e.what()));
          }
        }
        for (auto &batch : batchMap) {
          for (auto &frame : instance->encodeBatch(batch.second, false)) {
            frames.push_back(std::move(frame));
          }
        }
        // no matching counter: ACT_CON and ACT_TERM without data (as v2)
        frames.push_back(instance->makeStationReply(
            asdu, stationAddress, CS101_COT_ACTIVATION_TERMINATION, false));
        instance->queueReply(connection, std::move(frames));
      }
    } else {
      // RQT 0 or above 5, or FRZ 1..3 while counter_freeze_enabled is off:
      // refused (DEC-9, DEC-18)
      instance->sendActivationConfirmation(connection, asdu, true);

      instance->onUnexpectedMessage(connection, message, UNIMPLEMENTED_GROUP);
    }
  }

  if (debug) {
    char ipAddrStr[60];
    IMasterConnection_getPeerAddress(connection, ipAddrStr, 60);

    DEBUG_PRINT_CONDITION(true, Debug::Server,
                          "counter_interrogation_handler]"
                          " | IP " +
                              std::string(ipAddrStr) + " | OA " +
                              std::to_string(CS101_ASDU_getOA(asdu)) +
                              " | CA " +
                              std::to_string(CS101_ASDU_getCA(asdu)) +
                              " | TOTAL " + TICTOCNOW(begin));
  }
  return true;
} catch (...) {
  // lib60870 calls this from C code: nothing may leave it
  reportContainedFailure("Server", "counter_interrogation_handler");
  return true; // no further reply by lib60870
}

bool Server::readHandler(void *parameter, IMasterConnection connection,
                         CS101_ASDU asdu, int ioAddress) try {
  bool const debug = DEBUG_TEST(Debug::Server);
  std::chrono::steady_clock::time_point begin;
  if (debug) {
    begin = std::chrono::steady_clock::now();
  }

  // ~Server() must not join this thread, see Module::ScopedThreadOwner.
  // Keyed by parameter and declared before instance, so the marker is
  // still active when the shared_ptr is released at the end of scope.
  Module::ScopedThreadOwner const owner(parameter);
  const auto instance = getInstance(parameter);
  if (!instance) {
    DEBUG_PRINT(Debug::Server, "Reject read command in shutdown");
    return false;
  }

  if (auto message = instance->getValidMessage(connection, asdu)) {

    UnexpectedMessageCause cause = NO_ERROR_CAUSE;
    bool success = false;

    if (auto station = instance->getStation(message->getCommonAddress())) {
      if (auto point = station->getPoint(message->getIOA())) {

        // read not allowed for binary counter / integrated values and
        // protection equipment events (104 clause 9: COT 5 exists for types
        // 1, 3, 5, 7, 9, 11, 13, 20, 21 and 30..36 only)
        if (point->getInfo()->getCategory() ==
            Object::InfoCategory::MONITORING_STATUS) {

          // value polling callback
          point->onBeforeRead();
          success = true;

          try {
            // answer the requesting client only, not every connected peer
            instance->transmit(point, CS101_COT_REQUEST,
                               message->getOriginatorAddress(), connection,
                               instance->getConnectionId(connection));
          } catch (const std::exception &e) {
            std::cerr << "[c104.Server] read] Auto respond failed for "
                      << TypeID_toString(point->getType()) << " at IOA "
                      << point->getInformationObjectAddress() << ": "
                      << e.what() << std::endl;
          }

        } else {
          cause = INVALID_TYPE_ID;
        }
      } else {
        cause = UNKNOWN_IOA;
      }
    } else {
      cause = UNKNOWN_CA;
    }

    // C_RD_NA_1 has no confirmation (IEC 60870-5-101 7.3.4.3, 7.4.14; 104
    // table 4): the reply is the object itself with COT 5, a rejected read is
    // answered by the mirrored request with COT 44..47 only
    if (cause != NO_ERROR_CAUSE) {
      instance->onUnexpectedMessage(connection, message, cause);
    }
  }

  if (debug) {
    char ipAddrStr[60];
    IMasterConnection_getPeerAddress(connection, ipAddrStr, 60);

    DEBUG_PRINT_CONDITION(true, Debug::Server,
                          "read_handler] IOA " + std::to_string(ioAddress) +
                              " | IP " + std::string(ipAddrStr) + " | OA " +
                              std::to_string(CS101_ASDU_getOA(asdu)) +
                              " | CA " +
                              std::to_string(CS101_ASDU_getCA(asdu)) +
                              " | TOTAL " + TICTOCNOW(begin));
  }
  return true;
} catch (...) {
  // lib60870 calls this from C code: nothing may leave it
  reportContainedFailure("Server", "read_handler");
  return true; // no further reply by lib60870
}

bool Server::asduHandler(void *parameter, IMasterConnection connection,
                         CS101_ASDU asdu) try {
  bool const debug = DEBUG_TEST(Debug::Server);
  std::chrono::steady_clock::time_point begin;
  if (debug) {
    begin = std::chrono::steady_clock::now();
  }

  // ~Server() must not join this thread, see Module::ScopedThreadOwner.
  // Keyed by parameter and declared before instance, so the marker is
  // still active when the shared_ptr is released at the end of scope.
  Module::ScopedThreadOwner const owner(parameter);
  const auto instance = getInstance(parameter);
  if (!instance) {
    DEBUG_PRINT(Debug::Server, "Reject asdu in shutdown");
    return false;
  }

  // file transfer (types 120..127) has its own state machine (V3 plan F1)
  // the raw octet: a peer may send any value, an enum load would be UB
  const auto rawType = rawTypeId(asdu, instance->appLayerParameters);
  if (rawType >= static_cast<int>(F_FR_NA_1) &&
      rawType <= static_cast<int>(F_SC_NB_1)) {
    instance->handleFileAsdu(connection, asdu);
    return true;
  }

  // message with more than one object is not allowed for command type ids
  if (auto message = instance->getValidMessage(connection, asdu)) {

    CommandResponseState responseState = RESPONSE_STATE_FAILURE;
    UnexpectedMessageCause cause = NO_ERROR_CAUSE;
    // after a positive ACT_CON of an executed command: return information
    // and activation termination (DEC-11)
    std::shared_ptr<Object::DataPoint> followUpRelated;
    bool followUpTerminate = false;
    // the related point belongs to no station (mirror of a magic point)
    bool followUpOwned = false;

    // clock synchronization (IEC 60870-5-104 7.6)
    if (message->getType() == C_CS_NA_1) {
      if (message->getCauseOfTransmission() != CS101_COT_ACTIVATION) {
        // only an activation synchronizes the clock
        responseState = RESPONSE_STATE_NONE;
        cause = UNKNOWN_COT;
      } else if (message->getIOA() != 0) {
        // the information object address of C_CS_NA_1 is 0: the negative
        // mirror with COT 47 is the single reply (DEC-18)
        responseState = RESPONSE_STATE_NONE;
        cause = UNKNOWN_IOA;
      } else if (auto info = message->getInfo()) {
        // decoded in the addressed station's timezone, UTC for the global CA
        const auto time = info->getReportedAt();
        // the confirmation carries the clock before the synchronization
        const auto before = Object::DateTime::now();

        char ipAddrStr[60];
        IMasterConnection_getPeerAddress(connection, ipAddrStr, 60);

        // "ip:port": the callback gets the ip only, like on_connect; the
        // port of a client is chosen by its system for every connection
        std::string ip(ipAddrStr);
        if (const auto separator = ip.rfind(':');
            separator != std::string::npos) {
          ip.erase(separator);
        }

        // execute python callback
        const auto state = instance->onClockSync(ip, time);

        DEBUG_PRINT_CONDITION(debug, Debug::Server,
                              "clock_sync_handler] TIME " + time.toString());
        if (state == RESPONSE_STATE_SUCCESS) {
          // accepted: the supervised time tags are valid again (B5), before
          // the confirmation so that it is not flagged invalid itself
          instance->markClockSynchronized(message->getCommonAddress());
        }
        // ResponseState.NONE: the callback answers itself, as in v2
        if (state != RESPONSE_STATE_NONE) {
          instance->sendClockSyncConfirmation(connection, asdu, before,
                                              state != RESPONSE_STATE_SUCCESS);
        }
        // answered above
        responseState = RESPONSE_STATE_NONE;
      } else {
        // IncomingMessage rejects zero-object ASDUs, guard anyway
        DEBUG_PRINT_CONDITION(debug, Debug::Server,
                              "clock_sync_handler] Missing information");
        responseState = RESPONSE_STATE_FAILURE;
      }
    } else if (message->getType() == C_RP_NA_1) {
      // reset process (101 7.2.6.27, 104 7.1, V3 plan DEC-13)
      if (message->isTest() || message->isNegative() ||
          message->getCauseOfTransmission() != CS101_COT_ACTIVATION) {
        responseState = RESPONSE_STATE_NONE;
        cause = UNKNOWN_COT;
      } else if (message->getIOA() != 0) {
        // the information object address of C_RP_NA_1 is 0: the negative
        // mirror with COT 47 is the single reply (DEC-18)
        responseState = RESPONSE_STATE_NONE;
        cause = UNKNOWN_IOA;
      } else {
        std::uint8_t qrp = IEC60870_QRP_NOT_USED;
        if (InformationObject io = CS101_ASDU_getElement(asdu, 0)) {
          qrp = ResetProcessCommand_getQRP(
              reinterpret_cast<ResetProcessCommand>(io));
          InformationObject_destroy(io);
        }
        instance->handleResetProcess(connection, asdu, qrp);
        // answered above
        responseState = RESPONSE_STATE_NONE;
      }
    } else {
      const auto type = message->getType();
      // process commands only (45..51, 58..64); other types reaching this
      // handler (parameters, reset process, ...) are not implemented and
      // answered with COT 44 below
      if ((type >= C_SC_NA_1 && type <= C_BO_NA_1) ||
          (type >= C_SC_TA_1 && type <= C_BO_TA_1)) {
        // only an ACTIVATION may select or execute a command
        // a DEACTIVATION may only cancel the requester's own
        // selection and never executes a command
        const auto cot = message->getCauseOfTransmission();
        if (type <= C_BO_NA_1 && instance->requireCommandTimeTag.load()) {
          // only the commands with time tag are used towards this station
          // (104 9.5): negative mirror, COT 44
          responseState = RESPONSE_STATE_NONE;
          cause = UNKNOWN_TYPE_ID;
        } else if (type >= C_SC_TA_1 && instance->dropLateCommand(message)) {
          // a late command gets no answer at all and is never executed (104
          // clause 8): no confirmation, no mirror, no selection touched
          responseState = RESPONSE_STATE_NONE;
        } else if (message->isTest() || message->isNegative()) {
          // fail closed: a flagged command carries no executable request.
          // Commands in test mode are not supported and a negative (P/N)
          // activation is not a request, so neither may reach select(),
          // execute() or cancelSelection(). Rejecting here keeps every point
          // and selection untouched; onUnexpectedMessage() below answers with
          // a negative UNKNOWN_COT echo and no confirmation is reflected.
          responseState = RESPONSE_STATE_NONE;
          cause = UNKNOWN_COT;
        } else if (cot != CS101_COT_ACTIVATION &&
                   cot != CS101_COT_DEACTIVATION) {
          // reflected confirmations (7, 9, 10) must never execute a command
          responseState = RESPONSE_STATE_NONE;
          cause = UNKNOWN_COT;
        } else if (auto station =
                       instance->getStation(message->getCommonAddress())) {
          if (auto point = station->getPoint(message->getIOA())) {
            // same information class, with or without time tag; a magic
            // point takes every command (mirror, V3 plan I2)
            if (point->isMagic() ||
                point->matchesType(message->getType(), true)) {

              if (cot == CS101_COT_DEACTIVATION) {
                // cancel only the requester's own matching selection
                // the select/execute flag of the cancel request is
                // ignored and a command is never executed by a DEACTIVATION.
                // A point in DIRECT command mode has no selection, so the
                // request is answered negatively. responseState stays NONE so
                // the generic block below does not reflect a second
                // confirmation: the DEACT_CON is the single answer.
                const bool cancelled =
                    instance->cancelSelection(connection, message);
                instance->sendDeactivationConfirmation(connection, asdu,
                                                       !cancelled);
                responseState = RESPONSE_STATE_NONE;
              } else if (hasForbiddenCommandState(message->getInfo())) {
                // double/step command state 0 or 3 is not permitted (101
                // 7.2.6.16/17): negative confirmation, the point and its
                // on_receive callback never see it
                responseState = RESPONSE_STATE_FAILURE;
              } else if (message->isSelectCommand()) {
                if (point->isMagic()) {
                  // confirmed, no selection is kept (DEC-I2)
                  responseState = RESPONSE_STATE_SUCCESS;
                } else if (SELECT_AND_EXECUTE_COMMAND ==
                           point->getCommandMode()) {
                  responseState = instance->select(connection, message)
                                      ? RESPONSE_STATE_SUCCESS
                                      : RESPONSE_STATE_FAILURE;
                } else {
                  std::cerr << "[c104.Point] Failed to select point in DIRECT "
                               "command mode"
                            << std::endl;
                  responseState = RESPONSE_STATE_FAILURE;
                }
              } else {
                responseState = instance->execute(connection, message, point);

                if (responseState == RESPONSE_STATE_SUCCESS) {
                  followUpTerminate = instance->terminatesCommand(
                      message->getType(),
                      SELECT_AND_EXECUTE_COMMAND == point->getCommandMode());
                  if (point->isMagic()) {
                    // the commanded state in the monitoring type, at the
                    // same address (DEC-I2)
                    followUpRelated =
                        instance->mirrorReturnPoint(station, point);
                    followUpOwned = static_cast<bool>(followUpRelated);
                  } else if (point->getRelatedInformationObjectAutoReturn()) {
                    // send related point info in case of auto return
                    if (const auto related_ioa =
                            point->getRelatedInformationObjectAddress()) {
                      followUpRelated = station->getPoint(related_ioa.value());
                    }
                  }
                }

              } // else: message->isSelectCommand()

            } else {
              cause = MISMATCHED_TYPE_ID;
            }
          } else {
            cause = UNKNOWN_IOA;
          }
        } else {
          cause = UNKNOWN_CA;
        }
      } else if (type == P_AC_NA_1) {
        // parameter activation: only QPA 3, act/deact of the periodic
        // transmission of the addressed object (101 7.4.9, V3 plan E3)
        const auto cot = message->getCauseOfTransmission();
        if (message->isTest() || message->isNegative() ||
            (cot != CS101_COT_ACTIVATION && cot != CS101_COT_DEACTIVATION)) {
          responseState = RESPONSE_STATE_NONE;
          cause = UNKNOWN_COT;
        } else if (auto station =
                       instance->getStation(message->getCommonAddress())) {
          if (auto point = station->getPoint(message->getIOA())) {
            std::uint8_t qpa = IEC60870_QPA_NOT_USED;
            if (InformationObject io = CS101_ASDU_getElement(asdu, 0)) {
              qpa = ParameterActivation_getQuality(
                  reinterpret_cast<ParameterActivation>(io));
              InformationObject_destroy(io);
            }
            const auto category = point->getInfo()->getCategory();
            const bool periodic =
                category == Object::InfoCategory::MONITORING_STATUS ||
                category == Object::InfoCategory::MONITORING_COUNTER;
            responseState = RESPONSE_STATE_FAILURE;
            if (qpa == IEC60870_QPA_DE_ACT_OBJECT_TRANSMISSION && periodic) {
              const bool enabled = cot == CS101_COT_ACTIVATION;
              responseState = instance->onParameterActivation(point, enabled);
              if (responseState == RESPONSE_STATE_SUCCESS) {
                // for every master: the point's own periodic transmission
                point->setPeriodicTransmission(enabled);
              }
            }
          } else {
            cause = UNKNOWN_IOA;
          }
        } else {
          cause = UNKNOWN_CA;
        }
      } else if (type >= P_ME_NA_1 && type <= P_ME_NC_1) {
        // parameter of measured values (101 7.4.9, V3 plan E2)
        responseState = RESPONSE_STATE_NONE;
        const auto cot = message->getCauseOfTransmission();
        if (message->isTest() || message->isNegative() ||
            cot != CS101_COT_ACTIVATION) {
          // only an activation loads a parameter
          cause = UNKNOWN_COT;
        } else if (auto station =
                       instance->getStation(message->getCommonAddress())) {
          if (auto point = station->getPoint(message->getIOA())) {
            if (!point->isMagic() && !point->matchesType(type, false)) {
              cause = MISMATCHED_TYPE_ID;
            } else {
              instance->handleParameter(connection, message, point);
            }
          } else {
            cause = UNKNOWN_IOA;
          }
        } else {
          cause = UNKNOWN_CA;
        }
      } else {
        cause = INVALID_TYPE_ID;
      }
    }

    // a rejected ASDU gets exactly one reply, the negative mirror below
    // (101 7.2.3, DEC-18); a confirmation is only sent for requests that were
    // understood
    if (cause != NO_ERROR_CAUSE) {
      responseState = RESPONSE_STATE_NONE;
    }

    // confirm activation (COT 7) or deactivation (COT 9)
    if (responseState != RESPONSE_STATE_NONE) {
      const bool negative = responseState == RESPONSE_STATE_FAILURE;
      if (message->getCauseOfTransmission() == CS101_COT_ACTIVATION) {
        instance->sendActivationConfirmation(connection, asdu, negative);
        // only after a positive ACT_CON sent by the server itself; with
        // ResponseState.NONE the application confirms and terminates
        if (!negative && (followUpRelated || followUpTerminate)) {
          instance->scheduleCommandFollowUp(
              connection, asdu, message->getOriginatorAddress(),
              std::move(followUpRelated), followUpTerminate, followUpOwned);
        }
      } else if (message->getCauseOfTransmission() == CS101_COT_DEACTIVATION) {
        instance->sendDeactivationConfirmation(connection, asdu, negative);
      }
    }

    // report error cause
    if (cause != NO_ERROR_CAUSE) {
      instance->onUnexpectedMessage(connection, message, cause);
    }
  }

  if (debug) {
    char ipAddrStr[60];
    IMasterConnection_getPeerAddress(connection, ipAddrStr, 60);

    DEBUG_PRINT_CONDITION(
        true, Debug::Server,
        "asdu_handler] TYPE " +
            std::to_string(rawTypeId(asdu, instance->appLayerParameters)) +
            " | IP " + std::string(ipAddrStr) + " | OA " +
            std::to_string(CS101_ASDU_getOA(asdu)) + " | CA " +
            std::to_string(CS101_ASDU_getCA(asdu)) + " | TOTAL " +
            TICTOCNOW(begin));
  }
  return true;
} catch (...) {
  // lib60870 calls this from C code: nothing may leave it
  reportContainedFailure("Server", "asdu_handler");
  return true; // no further reply by lib60870
}
