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
 * @file Client.h
 * @brief operate a scada unit
 *
 * @package iec104-python
 * @namespace
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#ifndef C104_CLIENT_H
#define C104_CLIENT_H

#include "types.h"

#include "module/Callback.h"
#include "module/GilAwareMutex.h"
#include "module/TaskLimiter.h"
#include "remote/Connection.h"
#include "remote/TransportSecurity.h"

/**
 * @brief service model for IEC60870-5-104 communication as client
 */
class Client : public std::enable_shared_from_this<Client> {

  // @todo import/export station with DataPoints to string
  // @todo add callback each packet
public:
  // noncopyable
  Client(const Client &) = delete;
  Client &operator=(const Client &) = delete;

  /**
   * @brief Factory method to create a shared pointer to a Client instance.
   *
   * @param tick_rate_ms Tick rate in milliseconds for the Client execution
   * loop. Defaults to 100.
   * @param timeout_ms Timeout in milliseconds for Client operations. Defaults
   * to 10000.
   * @param transport_security Shared pointer to a TransportSecurity object for
   * remote communication. Defaults to nullptr.
   * @return A shared pointer to the newly created Client instance.
   */
  [[nodiscard]] static std::shared_ptr<Client> create(
      std::uint_fast16_t tick_rate_ms = 100,
      std::uint_fast16_t timeout_ms = 10000,
      std::shared_ptr<Remote::TransportSecurity> transport_security = nullptr) {
    // Not using std::make_shared because the constructor is private.
    return std::shared_ptr<Client>(
        new Client(tick_rate_ms, timeout_ms, std::move(transport_security)));
  }

  /**
   * @brief Close and destroy all connections of this connection handler
   */
  ~Client();

  /**
   * @brief start reconnect thread
   */
  void start();

  /**
   * @brief stop reconnect thread
   */
  void stop();

  /**
   * @brief test if the client is currently active
   * @return information on active state of client
   */
  bool isRunning();

  /**
   * @brief Sets the originator address of all client connections to the new
   * value if not changed per connection
   * @param address originator address of a client message
   */
  void setOriginatorAddress(std::uint_fast8_t address);

  /**
   * @brief Getter for originatorAddress: who is the originator of a client
   * message
   * @return originator address of a client message
   */
  std::uint_fast8_t getOriginatorAddress() const;

  // CONNECTION HANDLING

  /**
   * @brief Checks if the client has active (established and not muted)
   * connections.
   * @return True if there are active connections, otherwise false.
   */
  bool hasConnections() const;

  /**
   * @brief Test if Client has open connections to clients
   * @return information if at least one connection exists
   */
  bool hasOpenConnections() const;

  /**
   * @brief get number of open connections to servers
   * @return open connection count
   */
  std::uint_fast8_t getOpenConnectionCount() const;

  /**
   * @brief Test if Client has active (open and not muted) connections to
   * servers
   * @return information if at least one connection is active
   */
  bool hasActiveConnections() const;

  /**
   * @brief get number of active (open and not muted) connections to servers
   * @return active connection count
   */
  std::uint_fast8_t getActiveConnectionCount() const;

  /**
   * @brief Retrieves the current list of active connections established by the
   * client.
   *
   * This method provides access to the client's connection vector, which
   * contains shared pointers to all active connections established with remote
   * servers.
   *
   * @return A vector of shared pointers to Connection objects representing
   * active connections.
   */
  Remote::ConnectionVector getConnections() const;

  /**
   * @brief Checks if a connection exists for the specified IP and port.
   *
   * @param ip The IP address to check for a connection.
   * @param port The port number to check for a connection.
   * @return True if a connection exists, false otherwise.
   */
  bool hasConnection(const std::string &ip,
                     std::uint_fast16_t port = IEC_60870_5_104_DEFAULT_PORT);

  /**
   * @brief Retrieves a connection to a remote host using the specified IP
   * address and port.
   *
   * @param ip The IP address of the remote host.
   * @param port The port number to connect to on the remote host.
   * @return A shared pointer to the established connection.
   */
  std::shared_ptr<Remote::Connection>
  getConnection(const std::string &ip,
                std::uint_fast16_t port = IEC_60870_5_104_DEFAULT_PORT);

  /**
   * @brief add a new remote server connection to this client and return the new
   * connection object
   * @param ip remote terminal units ip address
   * @param port remote terminal units port
   * @param init communication initiation commands
   * @return owning pointer to new created Connection instance
   * @throws std::invalid_argument if ip or port invalid
   */
  std::shared_ptr<Remote::Connection>
  addConnection(const std::string &ip,
                std::uint_fast16_t port = IEC_60870_5_104_DEFAULT_PORT,
                ConnectionInit init = INIT_ALL,
                const std::optional<std::string> &local_ip = std::nullopt,
                std::uint_fast16_t local_port = 0);

  /**
   * @brief close and remove an existing remote server connection from this
   * client
   * @param ip remote terminal units ip address
   * @param port remote terminal units port
   * @return true if the connection was removed, false if it does not exist
   */
  bool removeConnection(const std::string &ip,
                        std::uint_fast16_t port = IEC_60870_5_104_DEFAULT_PORT);

  /**
   * @brief Get Connection object for a certain commonAddress
   * @param commonAddress common address that should be reached via remote
   * connection
   * @return Connection
   */
  std::shared_ptr<Remote::Connection>
  getConnectionFromCommonAddress(uint_fast16_t commonAddress);

  /**
   * @brief form a redundancy group (IEC 60870-5-104 clause 10, V3 plan G2)
   *
   * Exactly one connection of the group is started, the others stay open and
   * stopped. Only while the client is stopped.
   *
   * @param members at least two closed connections of this client that are
   * not in a group and do not use Init.MUTED
   * @throws std::invalid_argument invalid members
   * @throws std::runtime_error the client is running
   */
  void addRedundancyGroup(
      const std::vector<std::shared_ptr<Remote::Connection>> &members);

  /**
   * @brief the redundancy groups of this client, members in group order
   */
  std::vector<std::vector<std::shared_ptr<Remote::Connection>>>
  getRedundancyGroups() const;

  /**
   * @brief reestablish lost connections
   */
  void reconnectAll() const;

  /**
   * @brief close all connections to remote servers
   * @return information on operation success
   */
  void disconnectAll() const;

  /**
   * @brief set python callback that will be executed on incoming message from
   * unknown station
   * @throws std::invalid_argument if callable signature does not match
   */
  void setOnNewStationCallback(py::object &callable);

  /**
   * @brief Execute configured callback handlers on receiving station
   * information from a not yet known common address.
   *
   * @param connection A shared pointer to the connection object representing
   * the remote connection.
   * @param common_address The common address associated with the new station.
   */
  void onNewStation(std::shared_ptr<Remote::Connection> connection,
                    std::uint_fast16_t common_address);

  /**
   * @brief set python callback that will be executed on incoming message from
   * unknown point
   * @throws std::invalid_argument if callable signature does not match
   */
  void setOnNewPointCallback(py::object &callable);

  /**
   * @brief Execute configured callback handlers on receiving point information
   * from a not yet known information object address.
   *
   * @param station Shared pointer to the station object where the point is to
   * be added.
   * @param io_address The input/output address associated with the new point.
   * @param type The type identifier for the new point, conforming to the
   * IEC60870-5 standard.
   */
  void onNewPoint(std::shared_ptr<Object::Station> station,
                  std::uint_fast32_t io_address, IEC60870_5_TypeID type);

  /**
   * @brief set python callback that will be executed on incoming end of
   * initialization messages
   * @throws std::invalid_argument if callable signature does not match
   */
  void setOnEndOfInitializationCallback(py::object &callable);

  /**
   * @brief Execute configured callback handlers on receiving and end of
   * initialization message from a station.
   *
   * @param station A shared pointer to the station object representing the
   * initialized station.
   * @param cause The cause of initialization, indicating the reason for the
   * initialization event.
   */
  void onEndOfInitialization(std::shared_ptr<Object::Station> station,
                             std::uint8_t cause);

  /**
   * @brief getter for tickRate_ms
   * @return minimum interval between two periodic tasks
   */
  std::uint_fast16_t getTickRate_ms() const;

  /**
   * @brief default time a new connection waits for the answer to a command
   */
  std::uint_fast16_t getCommandTimeout_ms() const { return commandTimeout_ms; }

  /**
   * @brief Schedules a periodic task to be executed at a specified interval.
   *
   * @param task A callable object representing the task to be executed
   * periodically.
   * @param interval The interval in milliseconds at which the task should be
   * executed. Must be at least 50ms. Throws std::out_of_range if the interval
   * is less than 50ms.
   */
  void schedulePeriodicTask(const std::function<void()> &task,
                            std::int_fast32_t interval);

  /**
   * @brief Schedules a task to be executed after a specified delay (or
   * instant).
   *
   * The order of execution will depend on the timestamp calculated from current
   * time + delay. The delay may be negative for high priority tasks.
   *
   * @param task The function to be executed.
   * @param delay The delay in milliseconds before the task is executed. A
   * negative delay executes the task immediately.
   */
  void scheduleTask(const std::function<void()> &task,
                    std::int_fast32_t delay = 0);

  /**
   * @brief reserve a slot for a task that notifies Python about a peer frame
   * @param what notification name used in the drop warning
   * @return token to capture in the task, or nullptr if the notification has
   * to be dropped because too many notifications are pending
   */
  Module::TaskLimiter::Token acquireNotificationToken(const char *what) {
    return notificationLimiter.acquire(what);
  }

  /**
   * @brief access the limiter of peer frame notification tasks (testing)
   */
  const Module::TaskLimiter &getNotificationLimiter() const {
    return notificationLimiter;
  }

  /**
   * @brief number of tasks currently waiting in the client task queue
   * (testing)
   * @details lets a test prove that repeated peer frames do not grow the queue
   * @return amount of queued tasks
   */
  [[nodiscard]] std::size_t getPendingTaskCount() const;

  /**
   * @brief Execute every due task as if the run thread had executed it
   * @details exposed for the state-change notification regression test of
   * SECURITY.md M13; not part of the python API. The run thread must not be
   * active, tasks scheduled for a later timestamp stay queued.
   * @return amount of executed tasks
   */
  std::size_t runPendingTasksForTesting();

  /**
   * @brief Drop the queued tasks as a stopping run thread does
   * @details exposed for the state-change notification regression test of
   * SECURITY.md M13; not part of the python API.
   * @return amount of discarded tasks
   */
  std::size_t discardPendingTasksForTesting();

  /**
   * @brief Make the next task scheduling attempts fail with a bad_alloc
   * @details exposed for the handler regression test of SECURITY.md M13: it
   * injects the allocation failures that a lib60870 callback must contain.
   * The run thread must not be active while this is armed; not part of the
   * python API.
   * @param enabled whether scheduling attempts throw
   */
  void setTaskSchedulingFailureForTesting(bool enabled);

private:
  /**
   * @brief Create a new remote connection handler instance that acts as a
   * client
   * @details create a map of possible connections
   * @param tick_rate_ms intervall in milliseconds between the client checks
   * connection states
   * @param timeout_ms timeout in milliseconds before an inactive connection
   * @param transport_security communication encryption instance reference
   * gets closed
   */
  Client(std::uint_fast16_t tick_rate_ms, std::uint_fast16_t timeout_ms,
         std::shared_ptr<Remote::TransportSecurity> transport_security);

  /**
   * @brief Schedules timers for data points associated with clients' stations.
   *
   * This method iterates through all active client connections and their
   * respective stations. For each data point that has a timer set to execute
   * before the current time, it schedules a task to trigger the data point's
   * timer callback.
   */
  void scheduleDataPointTimer();

  /// @brief minimum interval between two periodic tasks
  const std::uint_fast16_t tickRate_ms{100};

  /// @brief timeout in milliseconds before an inactive connection gets closed
  const std::uint_fast16_t commandTimeout_ms{10000};

  /// @brief tls handler
  const std::shared_ptr<Remote::TransportSecurity> security{nullptr};

  /// @brief originator address of outgoing messages
  std::atomic_uint_fast8_t originatorAddress{0};

  /// @brief state that describes if the client component is enabled or not
  std::atomic_bool enabled{false};

  /// @brief injected task scheduling failure state (testing)
  std::atomic_bool failTaskSchedulingForTesting{false};

  /// @brief MUTEX Lock to access connectionMap
  mutable Module::GilAwareMutex connections_mutex{"Client::connections_mutex"};

  /// @brief list of all created connections to remote servers
  Remote::ConnectionVector connections;

  /// @brief redundancy groups (G2), guarded by connections_mutex
  std::vector<std::shared_ptr<Remote::RedundancyGroup>> redundancyGroups;

  /**
   * @brief state of the run loop, shared with the run thread
   * @details the run thread only touches this object, never the Client: a
   * ~Client() on a thread the run thread may be waiting for (a connection's
   * receive thread) detaches the run thread instead of joining it, and the
   * loop state stays alive as long as that thread needs it (SECURITY L20)
   */
  struct RunLoop {
    /// @brief guards tasks
    std::mutex mutex;
    /// @brief wakes the run thread
    std::condition_variable wait;
    /// @brief scheduled tasks
    std::priority_queue<Task> tasks;
    /// @brief the run thread keeps running while true
    std::atomic_bool active{false};
  };

  /// @brief run loop state, see RunLoop
  const std::shared_ptr<RunLoop> loop{std::make_shared<RunLoop>()};

  /// @brief bounds tasks fed by peer frames (SECURITY)
  Module::TaskLimiter notificationLimiter{
      "c104.Client", Module::MAX_PENDING_NOTIFICATION_TASKS};

  /// @brief client thread to execute reconnects
  std::thread *runThread = nullptr;

  /// @brief serializes start() and stop() (run thread ownership). Taken
  /// without the GIL and before connections_mutex, never from a callback.
  std::mutex lifecycle_mutex{};

  /// @brief key of the marker a receive thread of one of the connections
  /// sets while it runs a handler, see getReceiveThreadTag()
  const char receiveThreadTag{0};

  /// @brief whether the calling thread runs a callback of this client (its
  /// run thread or the receive thread of one of its connections)
  bool isCallbackThread() const;

  /// @brief lock lifecycle_mutex; from a callback of this client only if it
  /// is free, otherwise std::runtime_error (stop() may wait for that thread)
  std::unique_lock<std::mutex> lockLifecycle(const char *name);

  /// @brief python callback function pointer
  Module::Callback<void> py_onNewStation{
      "Client.on_new_station", "(client: c104.Client, connection: "
                               "c104.Connection, common_address: int) -> None"};

  /// @brief python callback function pointer
  Module::Callback<void> py_onNewPoint{
      "Client.on_new_point", "(client: c104.Client, station: c104.Station, "
                             "io_address: int, point_type: c104.Type) -> None"};

  /// @brief python callback function pointer
  Module::Callback<void> py_onEndOfInitialization{
      "Client.on_station_initialized",
      "(client: c104.Client, station: c104.Station, "
      "cause: c104.Coi) -> None"};

  /**
   * @brief client thread function
   * @param ownerKey thread owner marker key (the client address, never
   * dereferenced)
   * @param loop run loop state, the only object the thread touches
   */
  static void thread_run(const void *ownerKey, std::shared_ptr<RunLoop> loop);

public:
  /**
   * @brief stop every client that owns a live connection, called by the c104
   * atexit hook (run threads joined, connections closed while the interpreter
   * is still fully alive). Must not be called from a callback.
   */
  static void stopAllForShutdown();

  /**
   * @brief key for Module::ScopedThreadOwner: a receive thread of a connection
   * marks itself with it while it runs a handler, so the client still
   * recognizes the thread after a callback removed that connection
   */
  const void *getReceiveThreadTag() const noexcept { return &receiveThreadTag; }

private:
  /// @brief stop and join the client thread, must not be called from it
  void stopRunThread();

  /**
   * @brief Get Connection object for a certain connection identified via
   * connectionString
   * @param connectionString ip:port string of remote server
   * @return Connection
   */
  std::shared_ptr<Remote::Connection>
  getConnectionFromString(const std::string &connectionString);

public:
  /**
   * @brief Converts the current client instance state into a string
   * representation.
   *
   * @return A string representation of the client instance, including
   * originator address, number of active connections, and memory address of the
   * object.
   */
  std::string toString() const {
    size_t len = 0;
    {
      std::scoped_lock<Module::GilAwareMutex> const lock(connections_mutex);
      len = connections.size();
    }
    std::ostringstream oss;
    oss << "<104.Client originator_address="
        << std::to_string(originatorAddress.load())
        << ", #connections=" << std::to_string(len) << " at " << std::hex
        << std::showbase << reinterpret_cast<std::uintptr_t>(this) << ">";
    return oss.str();
  };
};

#endif // C104_CLIENT_H
