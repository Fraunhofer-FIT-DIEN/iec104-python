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
 * @file Server.h
 * @brief operate a remote terminal unit
 *
 * @package iec104-python
 * @namespace
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#ifndef C104_SERVER_H
#define C104_SERVER_H

#include <array>
#include <deque>
#include <set>

#include "ProtocolParameters.h"
#include "object/DateTime.h"
#include "object/FileInfo.h"
#include "remote/Helper.h"
#include "remote/Peer.h"
#include "types.h"

#include "module/Callback.h"
#include "module/GilAwareMutex.h"
#include "module/TaskLimiter.h"
#include "object/Station.h"
#include "remote/TransportSecurity.h"
#include "remote/message/IncomingMessage.h"

/**
 * @brief Represents a selection within the server for select-and-execute
 * patterns.
 *
 * The `Selection` structure is used to maintain information related to a
 * specific select-and-execute process. This includes details such as the select
 * ASDU, originating address (OA), common address (CA), information object
 * address (IOA), and the master connection that initiated the selection.
 * Additionally, it stores the timestamp indicating when the selection was
 * created to test for timeouts.
 */
struct Selection {
  CS101_ASDU asdu;
  uint8_t oa;
  uint16_t ca;
  uint32_t ioa;
  IMasterConnection connection;
  /// @brief id of the owning connection at selection time, see
  /// Server::getConnectionId(); lib60870 recycles IMasterConnection objects,
  /// so the raw pointer alone does not identify a peer
  std::uint64_t connectionId;
  std::chrono::steady_clock::time_point created;
};

/**
 * @brief Per-connection bookkeeping of the server.
 *
 * lib60870 keeps a fixed pool of master connection objects and hands the same
 * `IMasterConnection` pointer to a new peer once the previous one closed. The
 * `id` is unique per Server instance and never reused, so everything that
 * outlives a single callback (selections, scheduled responses) binds to the id
 * instead of the pointer.
 */
struct PeerConnectionState {
  std::uint64_t id;
  bool active;
  /// @brief number lib60870 gave this peer on its connection object, which
  /// is handed to the next peer after a close: a raw send or a close names it
  /// and is refused under the lock of the connection if another peer has
  /// taken the object meanwhile
  std::uint64_t generation{0};
  /// @brief handle of this connection for python
  std::shared_ptr<Remote::Peer> peer{};
};

/**
 * @brief Represents a server capable of handling connections, stations,
 * and transport security for a network-based application.
 *
 * The `Server` class is designed to manage server-client communication,
 * handle multiple connections, and interact with stations defined on this
 * server. It provides robust features for managing connection limits,
 * executing protocol-specific parameters, and integrating externally defined
 * callback execution. The server also supports transport security options
 * and schedule-based periodic tasks.
 */
class Server : public std::enable_shared_from_this<Server> {

  // @todo import/export station with DataPoints to string
public:
  // noncopyable
  Server(const Server &) = delete;
  Server &operator=(const Server &) = delete;

  /**
   * @brief Factory method to create an instance of the Server class.
   *
   * Provides a convenient way to instantiate a `Server` object using
   * shared pointers. The constructor of `Server` is private, so this
   * static method ensures proper allocation and initialization. The method
   * allows customization of the bind IP address, TCP port, tick rate,
   * selection timeout, the maximum number of open connections, and
   * transport security.
   *
   * @param bind_ip The IP address on which the server will accept connections.
   * Defaults to "0.0.0.0".
   * @param tcp_port The TCP port for the server. Defaults to
   * IEC_60870_5_104_DEFAULT_PORT.
   * @param tick_rate_ms The interval, in milliseconds, at which the server
   * executes periodic tasks. Defaults to 100 ms.
   * @param select_timeout_ms The timeout, in milliseconds, for select
   * operations. Defaults to 10000 ms.
   * @param max_open_connections The maximum number of simultaneous open
   * connections allowed. A value of 0 means no limit. Defaults to 0.
   * @param transport_security A shared pointer to a TransportSecurity object to
   * enable secure communication. Defaults to nullptr.
   * @param mode redundancy mode of IEC 60870-5-104 clause 10, fixed for the
   * lifetime of the server. Defaults to CONNECTION_IS_REDUNDANCY_GROUP.
   * @return A `std::shared_ptr` to the created `Server` instance.
   */
  [[nodiscard]] static std::shared_ptr<Server> create(
      std::string bind_ip = "0.0.0.0",
      uint_fast16_t tcp_port = IEC_60870_5_104_DEFAULT_PORT,
      uint_fast16_t tick_rate_ms = 100, uint_fast16_t select_timeout_ms = 10000,
      std::uint_fast8_t max_open_connections = 0,
      std::shared_ptr<Remote::TransportSecurity> transport_security = nullptr,
      CS104_ServerMode mode = CS104_MODE_CONNECTION_IS_REDUNDANCY_GROUP) {
    // Not using std::make_shared because the constructor is private.
    auto server = std::shared_ptr<Server>(
        new Server(bind_ip, tcp_port, tick_rate_ms, select_timeout_ms,
                   max_open_connections, std::move(transport_security), mode));

    // track reference as weak pointer for safe static callbacks
    std::lock_guard<std::mutex> lock(instanceMapMutex);
    instanceMap[server->instanceKey] = server;

    return server;
  }

  // DESTRUCTOR

  /**
   * @brief Close and destroy server
   */
  ~Server();

  /**
   * Getter for ip of remote server
   * @return ip string
   */
  std::string getIP() const;

  /**
   * Getter for port of remote server
   * @return port number
   */
  std::uint_fast16_t getPort() const;

  /**
   * @brief Sets the maximum number of open connections the server can handle
   * simultaneously.
   *
   * This method updates the internal limit for the maximum number of concurrent
   * open connections allowed on the server. When the limit changes, it updates
   * the relevant subsystem responsible for enforcing this constraint.
   *
   * @param max_open_connections The new maximum number of open connections the
   * server should allow.
   */
  void setMaxOpenConnections(std::uint_fast8_t max_open_connections);

  /**
   * @brief Retrieves the maximum number of connections that can be
   * simultaneously open on the server.
   *
   * This method returns the predetermined upper limit for concurrent open
   * connections allowed by the server. It helps manage server capacity and
   * ensures that system resources are properly allocated and protected from
   * exceeding this limit.
   *
   * @return The maximum number of open connections allowed on the server.
   */
  std::uint_fast8_t getMaxOpenConnections() const;

  // REDUNDANCY (IEC 60870-5-104 clause 10, V3 plan G1)

  /**
   * @brief redundancy mode given at construction
   */
  CS104_ServerMode getMode() const { return mode; }

  /**
   * @brief add a redundancy group (mode MULTIPLE_REDUNDANCY_GROUPS only)
   *
   * A client whose IP address is listed joins the group; a group without
   * addresses takes every client no other group lists (at most one such
   * group). Only while the server is not running.
   *
   * @throws std::invalid_argument wrong mode, invalid or duplicate name or
   * address, second catch-all group
   * @throws std::runtime_error the server is running
   */
  void addRedundancyGroup(const std::string &name,
                          const std::vector<std::string> &allowedClients);

  /**
   * @brief names of the configured redundancy groups in insertion order
   */
  std::vector<std::string> getRedundancyGroups() const;

  /**
   * @brief the allowed client addresses of a configured redundancy group
   * @throws std::invalid_argument if no group has this name
   */
  std::vector<std::string>
  getRedundancyGroupClients(const std::string &name) const;

  /**
   * @brief how long a selection of a select-and-execute command stays valid
   */
  std::uint_fast32_t getSelectTimeout_ms() const {
    return static_cast<std::uint_fast32_t>(selectTimeout_ms.count());
  }

  /**
   * @brief number of ASDUs in the event buffers of the redundancy groups,
   * summed over all groups; always 0 in CONNECTION_IS_REDUNDANCY_GROUP mode
   * (lib60870 counts no per-connection buffer) and before the first start
   * (V3 plan G3)
   */
  std::uint_fast32_t getQueuedMessageCount() const;

  /**
   * @brief whether events are kept in a group event buffer while no master
   * is started (SINGLE_ and MULTIPLE_REDUNDANCY_GROUPS)
   */
  bool buffersEvents() const {
    return mode != CS104_MODE_CONNECTION_IS_REDUNDANCY_GROUP;
  }

  // CONNECTION HANDLING

  /**
   * @brief start listening for client connections, send periodic broadcasts
   * @throws std::runtime_error if slave thread failed to start
   */
  void start();

  /**
   * @brief stop listening for client connections
   */
  void stop();

  /**
   * @brief test if the server is currently active
   * @return information on active state of server
   */
  bool isRunning() const;

  /**
   * @brief Test if Stations exists at this NetworkStation
   * @return information on availability of child Station objects
   */
  bool hasStations() const;

  /**
   * @brief Checks if a given master connection already exists in the server.
   *
   * This method inspects the internal connection map to determine whether
   * the provided master connection has already been registered with the server.
   *
   * @param connection The master connection to verify its existence.
   * @return True if the connection exists, otherwise false.
   */
  bool isExistingConnection(IMasterConnection connection);

  /**
   * @brief Retrieves the stable id of a master connection.
   *
   * The id is assigned when the connection is first seen and changes if
   * lib60870 reuses the connection object for a new peer, see
   * PeerConnectionState.
   *
   * @param connection The master connection to look up.
   * @return The id, or an empty optional if the connection is unknown.
   */
  std::optional<std::uint64_t>
  getConnectionId(IMasterConnection connection) const;

  /**
   * @brief Test if Server has open connections to clients
   *
   * Reads the counter maintained by the connection events (see
   * connectionEventHandler) and is therefore safe to call from python and
   * from connection callbacks.
   *
   * @return information if at least one connection exists
   */
  bool hasOpenConnections() const;

  /**
   * @brief get number of open connections to clients
   *
   * Counts every connection lib60870 reported as opened and not yet closed,
   * independent of its STARTDT/STOPDT state. Use getActiveConnectionCount()
   * for the active subset.
   *
   * @return open connection count
   */
  std::uint_fast8_t getOpenConnectionCount() const;

  /**
   * @brief Test if Server has active (open and not muted) connections to
   * clients
   *
   * An active connection is an open connection that completed STARTDT and has
   * not been deactivated by STOPDT again.
   *
   * @return information if at least one connection is active
   */
  bool hasActiveConnections() const;

  /**
   * @brief whether a spontaneous event can be sent now or kept for a master
   * that starts later: running, and a started connection or a group event
   * buffer (G1)
   */
  bool canTransmitEvent() const {
    // queuesReady: enabled turns true before CS104_Slave_start() created the
    // event buffers, lib60870 does not test them for NULL
    return enabled.load() && queuesReady.load() &&
           (hasActiveConnections() || buffersEvents());
  }

  /**
   * @brief get number of active (open and not muted) connections to clients
   * @return active connection count
   */
  std::uint_fast8_t getActiveConnectionCount() const;

  /**
   * @brief Get a list of all Stations
   * @return vector with station objects
   */
  Object::StationVector getStations() const;

  /**
   * @brief Retrieves a Station that exists on this Server, identified by the
   * given information object address.
   * @param commonAddress The common address (CA) that uniquely identifies the
   * Station.
   * @return A shared pointer to the Station if it exists, or nullptr if no
   * matching Station is found.
   */
  std::shared_ptr<Object::Station>
  getStation(std::uint_fast16_t commonAddress) const;

  /**
   * @brief Checks whether a Station with the given common address exists on
   * this Server.
   * @param commonAddress The common address (CA) used to identify the Station.
   * @return True if a Station with the specified common address exists,
   * otherwise false.
   */
  bool hasStation(std::uint_fast16_t commonAddress) const;

  /**
   * @brief Adds a new Station to this Server.
   * @param commonAddress The common address (CA) that uniquely identifies the
   * new Station.
   * @return A shared pointer to the newly added Station.
   */
  std::shared_ptr<Object::Station> addStation(std::uint_fast16_t commonAddress);

  /**
   * @brief Removes an existing Station from this Server.
   *
   * @param commonAddress The common address (CA) of the Station to be removed.
   * @return True if the Station was successfully removed, otherwise false.
   */
  bool removeStation(std::uint_fast16_t commonAddress);

  /**
   * @brief Get a validated view onto the protocol parameters to be able to
   * read and update these. Writes are range checked and rejected while the
   * server is running; the view keeps the server alive.
   */
  std::shared_ptr<ProtocolParameters> getParameters() const;

  /**
   * @brief set python callback that will be executed on incoming message
   * @throws std::invalid_argument if callable signature does not match
   */
  void setOnReceiveRawCallback(py::object &callable);

  /**
   * @brief set python callback that sees every received ASDU before the
   * server handles it and may claim it (V3 plan I5)
   * @throws std::invalid_argument if callable signature does not match
   */
  void setOnReceiveAsduCallback(py::object &callable);

  /**
   * @brief send the octets of an ASDU without checking their content
   * @param data octets from the type identification on
   * @param peer one connection (high priority queue), or none: queued for
   * every master like a spontaneous message
   * @return if the ASDU was queued
   * @throws std::invalid_argument if the length is not that of an ASDU
   */
  bool sendAsdu(const std::string &data,
                const std::shared_ptr<Remote::Peer> &peer);

  /**
   * @brief write the octets of a frame to the socket of one connection as
   * they are (through TLS if the connection uses it), nothing is checked or
   * counted
   * @param frame octets of one or more APDUs
   * @param peer the connection
   * @return if all octets were written
   * @throws std::invalid_argument if the frame is empty or too long or the
   * peer is missing
   */
  bool sendRaw(const std::string &frame,
               const std::shared_ptr<Remote::Peer> &peer);

  /**
   * @brief send a mirror of a received message with another cause to its
   * sender only (confirmation or termination issued by the application)
   * @return if the mirror was queued
   */
  bool replyTo(const Remote::Message::IncomingMessage &message,
               CS101_CauseOfTransmission cause, bool negative);

  /**
   * @brief the open connections of masters
   */
  std::vector<std::shared_ptr<Remote::Peer>> getPeers() const;

  /**
   * @brief Execute configured callback handlers on receiving raw messages.
   *
   * @param msg Pointer to the raw message data received.
   * @param msgSize Size of the raw message data received in bytes.
   */
  void onReceiveRaw(unsigned char *msg, int msgSize);

  /**
   * @brief set python callback that will be executed on outgoing message
   * @throws std::invalid_argument if callable signature does not match
   */
  void setOnSendRawCallback(py::object &callable);

  /**
   * @brief Execute configured callback handlers on sending raw messages.
   *
   * @param msg Pointer to the raw message data received.
   * @param msgSize Size of the raw message data received in bytes.
   */
  void onSendRaw(unsigned char *msg, int msgSize);

  /**
   * @brief set python callback that will be executed on incoming clock sync
   * command
   * @throws std::invalid_argument if callable signature does not match
   */
  void setOnClockSyncCallback(py::object &callable);

  /**
   * @brief Handles the clock synchronization request initiated from a specific
   * client.
   *
   * This method processes a clock synchronization request from a client,
   * encapsulated with the client's IP address and the target synchronization
   * time. It facilitates actions such as invoking a Python callback, processing
   * the time data into a structured format, and determining the appropriate
   * response state.
   *
   * @param _ip The IP address of the client requesting clock synchronization.
   * @param time The target synchronization time represented as a
   * std::chrono::system_clock::time_point object.
   * @return CommandResponseState indicating the result of the synchronization
   * process. Possible values include:
   *         - RESPONSE_STATE_SUCCESS: The synchronization process was
   * successful.
   *         - RESPONSE_STATE_FAILURE: The synchronization process failed.
   *         - RESPONSE_STATE_NONE: No specific response was generated.
   */
  CommandResponseState onClockSync(std::string _ip,
                                   const Object::DateTime &time);

  /**
   * @brief set python callback that will be executed on unexpected incoming
   * messages
   * @throws std::invalid_argument if callable signature does not match
   */
  void setOnUnexpectedMessageCallback(py::object &callable);

  /**
   * @brief set python callback that will be executed on incoming reset
   * process commands (V3 plan DEC-13)
   * @throws std::invalid_argument if callable signature does not match
   */
  void setOnResetProcessCallback(py::object &callable);

  /**
   * @brief set python callback that decides on parameter activations
   * (P_AC_NA_1 with QPA 3, V3 plan E3)
   * @throws std::invalid_argument if callable signature does not match
   */
  void setOnParameterActivationCallback(py::object &callable);

  /**
   * @brief execute the parameter activation callback
   * @return the callback's answer, FAILURE without callback or if it raised
   */
  CommandResponseState
  onParameterActivation(std::shared_ptr<Object::DataPoint> point, bool enabled);

  /**
   * @brief execute the reset process callback
   * @param station addressed station, nullptr for the global common address
   * @param qualifier GENERAL_RESET or RESET_PENDING_INFO_WITH_TIME_TAG
   * @return the callback's answer, FAILURE without callback or if it raised
   */
  CommandResponseState onResetProcess(std::shared_ptr<Object::Station> station,
                                      CS101_QualifierOfResetProcess qualifier);

  /**
   * @brief handle a validated reset process command (activation, IOA 0):
   * confirm it (one ACT_CON per station for the global common address) and,
   * after a positive general reset, close the requesting connection and
   * announce the reset with M_EI_NA_1 on the next started connection
   */
  void handleResetProcess(IMasterConnection connection, CS101_ASDU asdu,
                          std::uint8_t qrp);

  /**
   * @brief Execute configured callback handlers on receiving unexpected
   * messages from a client
   *
   * @param connection The master connection from which the unexpected message
   * was received.
   * @param message A shared pointer to the incoming message that triggered the
   * unexpected event.
   * @param cause The reason why the message was classified as unexpected (e.g.,
   * unknown type ID or invalid cause-of-transmission).
   */
  void
  onUnexpectedMessage(IMasterConnection connection,
                      std::shared_ptr<Remote::Message::IncomingMessage> message,
                      UnexpectedMessageCause cause);

  /**
   * @brief set python callback that will be executed on incoming connection
   * requests
   * @throws std::invalid_argument if callable signature does not match
   */
  void setOnConnectCallback(py::object &callable);

  /**
   * @brief getter for tickRate_ms
   * @return minimum interval between two periodic tasks
   */
  std::uint_fast16_t getTickRate_ms() const;

  /**
   * @brief test if counter interrogation commands may freeze and reset
   * counters (DEC-9)
   */
  bool isCounterFreezeEnabled() const;

  /// @brief test if executed direct commands get an activation termination
  bool isSendActivationTermination() const;

  /**
   * @brief send ACT_TERM after the positive ACT_CON of executed direct
   * commands too (101 7.4.7, DEC-11); false: only select-and-execute (v2)
   */
  void setSendActivationTermination(bool value);

  /// @brief test if set-point commands get an activation termination
  bool isSetpointActivationTermination() const;

  /// @brief send ACT_TERM for set-point commands (optional, 101 7.4.7)
  void setSetpointActivationTermination(bool value);

  /// @brief test if bitstring commands get an activation termination
  bool isBitstringActivationTermination() const;

  /// @brief send ACT_TERM for bitstring commands (optional)
  void setBitstringActivationTermination(bool value);

  /// @brief maximum delay of time-tagged commands, std::nullopt: no check
  std::optional<std::chrono::milliseconds> getMaxCommandDelay() const;

  /**
   * @brief drop time-tagged commands outside this window silently (104
   * clause 8, V3 plan D9)
   * @throws std::invalid_argument if the value is not positive
   */
  void setMaxCommandDelay(std::optional<std::chrono::milliseconds> value);

  /// @brief test if commands without time tag are refused
  bool isRequireCommandTimeTag() const;

  /// @brief refuse commands without time tag, 45..51 (104 9.5)
  void setRequireCommandTimeTag(bool value);

  /**
   * @brief set python callback for dropped late commands
   * @throws std::invalid_argument if callable signature does not match
   */
  void setOnLateCommandCallback(py::object &callable);

  // ---- file transfer (V3 plan F1, DEC-16) ----

  /// @brief test if file transfer requests are handled (default false)
  bool isFileTransferEnabled() const;
  /// @brief handle file transfer requests; false: answered with COT 44
  void setFileTransferEnabled(bool value);

  /// @brief largest file in octets, both directions
  std::uint_fast32_t getMaxFileSize() const;
  /// @throws std::invalid_argument outside 1..16777215
  void setMaxFileSize(std::uint_fast32_t value);

  /// @brief largest number of sections of a file
  std::uint_fast16_t getMaxFileSections() const;
  /// @throws std::invalid_argument outside 1..255
  void setMaxFileSections(std::uint_fast16_t value);

  /// @brief supervision time of a file transfer step
  std::uint_fast32_t getFileTransferTimeout_ms() const;
  /// @throws std::invalid_argument for 0
  void setFileTransferTimeout_ms(std::uint_fast32_t value);

  void setOnFileDirectoryCallback(py::object &callable);
  void setOnFileRequestCallback(py::object &callable);
  void setOnFileAnnouncedCallback(py::object &callable);
  void setOnFileReceivedCallback(py::object &callable);
  void setOnFileDeleteCallback(py::object &callable);
  void setOnFileQueryCallback(py::object &callable);

  /**
   * @brief send a directory spontaneously (COT 3) to all clients
   * @param commonAddress station
   * @param entries files and subdirectories, split over several ASDUs
   */
  void transmitFileDirectory(
      std::uint_fast16_t commonAddress,
      const std::vector<std::shared_ptr<Object::FileInfo>> &entries);

  /// @brief test if the server announces its start with M_EI_NA_1
  bool isAutoEndOfInitialization() const;

  /**
   * @brief send M_EI_NA_1 (COI local power on) per station when the first
   * connection is started after start() (101 7.4.1, 104 10.3, DEC-12)
   */
  void setAutoEndOfInitialization(bool value);

  /**
   * @brief test if an executed command of this type gets an ACT_TERM
   * @param type command type
   * @param selectAndExecute the command was selected before
   */
  bool terminatesCommand(IEC60870_5_TypeID type, bool selectAndExecute) const;

  /**
   * @brief schedule return information and activation termination after the
   * positive ACT_CON of an executed command, in this order (DEC-11)
   * @param connection commanding connection
   * @param asdu EXECUTE frame, cloned for the termination
   * @param originator originator address of the command
   * @param related related point for auto return, or nullptr
   * @param terminate send the activation termination
   * @param keepRelated keep the related point alive until it was sent: the
   * return information of a magic point belongs to no station
   */
  void scheduleCommandFollowUp(IMasterConnection connection, CS101_ASDU asdu,
                               std::uint_fast8_t originator,
                               std::shared_ptr<Object::DataPoint> related,
                               bool terminate, bool keepRelated = false);

  /**
   * @brief return information of a command mirrored by a magic point: a
   * point of the matching monitoring class at the same address that belongs
   * to no station (V3 plan DEC-I2)
   * @return nullptr if the command has no monitoring counterpart
   */
  std::shared_ptr<Object::DataPoint>
  mirrorReturnPoint(const std::shared_ptr<Object::Station> &station,
                    const std::shared_ptr<Object::DataPoint> &point);

  /**
   * @brief allow counter interrogation commands with FRZ 1..3 (freeze,
   * freeze with reset, reset) from any connected master
   */
  void setCounterFreezeEnabled(bool enabled);

  /**
   * @brief transmit a datapoint related message to a remote client
   * @param point datapoint that should be send via server
   * @param cause reason for transmission
   * @param originator address of originator
   * @param connection answer only this client (e.g. a read request), nullptr
   * broadcasts to all clients
   * @param connectionId stable id of connection (see getConnectionId()), the
   * message is dropped if the connection object was reused by another peer
   * @param timestamp with or without time tag, std::nullopt follows the point
   * (causes 1, 2 and 20..36 never carry one)
   * @return information on operation success
   * @throws std::invalid_argument if point type is not supported for this
   * operation
   */
  bool transmit(std::shared_ptr<Object::DataPoint> point,
                CS101_CauseOfTransmission cause, uint_fast8_t originator = 0,
                IMasterConnection connection = nullptr,
                std::optional<std::uint64_t> connectionId = std::nullopt,
                std::optional<bool> timestamp = std::nullopt,
                bool test = false);

  /**
   * @brief send a message object to a remote client
   * @param message message that should be send via server
   * @param connection send to a single client identified via internal
   * connection object
   * @param connectionId stable id of connection (see getConnectionId())
   * @return information on operation success
   */
  bool send(std::shared_ptr<Remote::Message::OutgoingMessage> message,
            IMasterConnection connection = nullptr,
            std::optional<std::uint64_t> connectionId = std::nullopt);

  /**
   * @brief Sends a batch of messages to connected clients
   *
   * This method is used to process and transmit a batch of data points
   * encapsulated within a `Remote::Message::Batch` object. The method verifies
   * various preconditions and constructs an ASDU (Application Service Data
   * Unit) for transmission. The ASDU is populated with information derived from
   * the batch and connection parameters, and is then sent to the master
   * connection, either with high or low priority, based on the cause of the
   * transmission. The method ensures that the ASDU and associated resources are
   * managed appropriately during this process.
   *
   * @param batch A shared pointer to the `Remote::Message::Batch` object
   *              containing the data points to be transmitted. The batch must
   *              have valid data points.
   * @param connection The master connection (`IMasterConnection`) through which
   *                   the batch will be sent. If null, the batch is processed
   * and sent in low-priority mode.
   * @return True if the batch is successfully processed and transmitted,
   *         otherwise false.
   */
  bool sendBatch(std::shared_ptr<Remote::Message::Batch> batch,
                 IMasterConnection connection = nullptr,
                 bool autoTransmit = false);

  /**
   * @brief Sends an activation confirmation ASDU to the master connection.
   *
   * This method is responsible for cloning incoming ASDUs into confirmation
   * messages to the master connection. The message can either confirm or reject
   * the activation request based on the specified parameters. If the ASDU is
   * intended for a global common address, it is sent to all connected stations.
   * Otherwise, it is sent directly to the requesting connection.
   *
   * @param connection The master connection to which the activation
   * confirmation will be sent.
   * @param asdu The ASDU (Application Service Data Unit) to be modified and
   * sent.
   * @param negative A flag indicating whether the confirmation is negative
   * (true) or positive (false).
   */
  void sendActivationConfirmation(IMasterConnection connection, CS101_ASDU asdu,
                                  bool negative = false);

  /**
   * @brief answer a clock synchronization command (IEC 60870-5-104 7.6)
   * @details The ACT_CON carries the server's clock reading taken before the
   * synchronization, per addressed station in its timezone; for the global
   * common address one ACT_CON per station.
   * @param connection requesting connection
   * @param asdu received C_CS_NA_1 command
   * @param before clock reading taken before the synchronization
   * @param negative reject the command
   */
  void sendClockSyncConfirmation(IMasterConnection connection, CS101_ASDU asdu,
                                 const Object::DateTime &before, bool negative);

  /// @brief record an accepted clock synchronization for the addressed
  /// station, all stations for the global common address (B5)
  void markClockSynchronized(std::uint_fast16_t commonAddress);

  /**
   * @brief Sends a deactivation confirmation ASDU to the master connection.
   *
   * This method clones the incoming DEACTIVATION ASDU into a confirmation
   * message with the Cause of Transmission set to deactivation confirmation
   * (CS101_COT_DEACTIVATION_CON). It answers a cancel request the way
   * sendActivationConfirmation() answers an activation: a positive
   * confirmation reports that the requester's own matching selection was
   * cancelled, a negative one that no such selection existed. If the ASDU is
   * intended for a global common address, it is sent to all connected
   * stations; otherwise it is sent directly to the requesting connection.
   *
   * @param connection The master connection to which the deactivation
   * confirmation will be sent.
   * @param asdu The ASDU (Application Service Data Unit) to be cloned and
   * modified for the confirmation.
   * @param negative A flag indicating whether the confirmation is negative
   * (true) or positive (false).
   */
  void sendDeactivationConfirmation(IMasterConnection connection,
                                    CS101_ASDU asdu, bool negative = false);

  /**
   * @brief Sends an activation termination ASDU to the master connection.
   *
   * This method clones and tansforms the incoming ASDU with the Cause of
   * Transmission (COT) set to activation termination
   * (CS101_COT_ACTIVATION_TERMINATION). It accounts for global or specific
   * common addresses when sending the ASDU to the connected master station(s).
   *
   * @param connection The master connection through which the ASDU will be
   * sent.
   * @param asdu The Application Service Data Unit (ASDU) to be sent, modified
   *             within the function.
   * @param connectionId If set, the message is only sent while @p connection
   *             still carries this id (see getConnectionId()), i.e. it is
   *             dropped if the peer that caused it closed and lib60870 reused
   *             the connection object for a new peer.
   */
  void sendActivationTermination(
      IMasterConnection connection, CS101_ASDU asdu,
      std::optional<std::uint64_t> connectionId = std::nullopt);

  /**
   * @brief Sends an End of Initialization message (M_EI_NA_1) to the client.
   *
   * This method sends an End of Initialization (M_EI_NA_1) message using the
   * given common address and cause of initialization.
   * This is typically used to signal the completion of a configuration
   * and that some configurations got reset to initial values.
   *
   * @param commonAddress The common address (source) where the message is sent.
   *                      This is used to identify the originating system.
   * @param cause The cause of initialization (`CS101_CauseOfInitialization`)
   * that specifies the reason for sending the initialization message.
   */
  void sendEndOfInitialization(std::uint_fast16_t commonAddress,
                               CS101_CauseOfInitialization cause) const;

  /**
   * @brief Send periodic measurement broadcasts
   */
  void sendPeriodicInventory();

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

private:
  /**
   * @brief Create a new remote connection handler instance that acts as a
   * server
   * @param bind_ip ip-address the server should listen on for incoming client
   * requests
   * @param tcp_port port for listening to connections from clients
   * @param tick_rate_ms Interval in milliseconds between two cyclic measurement
   * transmissions
   * @param select_timeout_ms Interval in milliseconds until a select times out
   * @param max_open_connections maximum number of allowed open connections
   * @param transport_security communication encryption instance reference
   */
  Server(const std::string &bind_ip, std::uint_fast16_t tcp_port,
         std::uint_fast16_t tick_rate_ms, std::uint_fast16_t select_timeout_ms,
         std::uint_fast8_t max_open_connections,
         std::shared_ptr<Remote::TransportSecurity> transport_security,
         CS104_ServerMode mode);

  /**
   * @brief Schedules timers for data points associated with servers' stations.
   *
   * This method iterates through all active client connections and their
   * respective stations. For each data point that has a timer set to execute
   * before the current time, it schedules a task to trigger the data point's
   * timer callback.
   */
  void scheduleDataPointTimer();

  /**
   * @brief Sends a prepared response ASDU to a master connection.
   *
   * Existence of the connection (and, if given, its id) is verified and the
   * ASDU is enqueued while connection_mutex is held, so the connection cannot
   * be closed and handed to a new peer in between. For the global common
   * address the ASDU is sent once per station with the station's common
   * address.
   *
   * @param connection The master connection to send to.
   * @param connectionId If set, the id the connection must still carry.
   * @param asdu Prepared ASDU, modified in place for the global common address.
   * @return True if the connection was found and the ASDU was sent.
   */
  /**
   * @brief answer a rejected ASDU with its negative mirror (101 7.2.3)
   * @param connection requesting connection
   * @param asdu rejected ASDU
   * @param cause COT 44..47
   */
  void sendNegativeMirror(IMasterConnection connection, CS101_ASDU asdu,
                          CS101_CauseOfTransmission cause);

  /**
   * @brief send a copy of a request as reply of one station
   * @param connection requesting connection
   * @param asdu request
   * @param commonAddress common address of the answering station
   * @param cause cause of transmission of the reply
   * @param negative P/N bit
   */
  void sendStationReply(IMasterConnection connection, CS101_ASDU asdu,
                        std::uint_fast16_t commonAddress,
                        CS101_CauseOfTransmission cause, bool negative);

  /// @brief owner of a heap ASDU (CS101_ASDU_create or Remote::cloneAsdu)
  struct AsduDeleter {
    void operator()(sCS101_ASDU *asdu) const { CS101_ASDU_destroy(asdu); }
  };
  using OwnedAsdu = std::unique_ptr<sCS101_ASDU, AsduDeleter>;

  /// @brief a copy of a request as reply of one station, see sendStationReply
  OwnedAsdu makeStationReply(CS101_ASDU asdu, std::uint_fast16_t commonAddress,
                             CS101_CauseOfTransmission cause,
                             bool negative) const;

  /**
   * @brief encode the points of a batch into as many ASDUs as needed
   * @param batch points of one type, station and cause
   * @param autoTransmit called by the periodic transmission (polls the points
   * with on_before_auto_transmit instead of on_before_read)
   */
  std::vector<OwnedAsdu>
  encodeBatch(const std::shared_ptr<Remote::Message::Batch> &batch,
              bool autoTransmit) const;

  /// @brief result of an attempt to put an ASDU into a connection's queue
  enum class EnqueueResult { SENT, FULL, GONE };

  /**
   * @brief put an ASDU into the high-priority queue of one connection
   * @return GONE if the connection was closed or handed to another peer, FULL
   * if the queue refused it
   */
  EnqueueResult enqueueToConnection(IMasterConnection connection,
                                    std::uint64_t connectionId,
                                    CS101_ASDU asdu);

  /**
   * @brief replies of an interrogation that wait for room in the
   * high-priority queue of their connection (V3 plan E1)
   * @details lib60870 has no low-priority queue per connection: interrogation
   * replies go through the high-priority queue (100 ASDUs) like command
   * confirmations. They are handed over in portions of at most
   * REPLY_HIGH_WATER ASDUs not yet sent, so the queue cannot overflow and a
   * command confirmation always finds room and overtakes the rest of a
   * running interrogation.
   */
  struct ReplyQueue {
    std::uint64_t connectionId{0};
    std::deque<OwnedAsdu> frames;
    bool scheduled{false};
    /// @brief ASDUs handed to lib60870 and not yet seen on the wire
    std::uint64_t outstanding{0};
    /// @brief sent I frames of the connection at the last pump
    std::uint64_t lastSent{0};
  };

  static constexpr std::uint64_t REPLY_HIGH_WATER = 50;
  static constexpr std::int_fast32_t REPLY_RETRY_MS = 2;

  /// @brief MUTEX Lock to access replyQueues, taken before connection_mutex
  mutable std::mutex reply_mutex;

  /// @brief pending interrogation replies per connection
  std::map<IMasterConnection, ReplyQueue> replyQueues;

  // ---- file transfer (V3 plan F1) ----

  /// @brief step of the file transfer of one connection
  enum class FileState {
    IDLE,
    /// a callback decides, frames of this transfer are refused meanwhile
    PENDING,
    /// download: F_FR sent, waiting for the file call (SCQ 2)
    DOWNLOAD_SELECTED,
    /// download: F_SR sent, waiting for the section call (SCQ 6)
    DOWNLOAD_SECTION_CALL,
    /// download: segments and F_LS (LSQ 3) sent, waiting for F_AF
    DOWNLOAD_SECTION_ACK,
    /// download: F_LS (LSQ 1) sent, waiting for F_AF
    DOWNLOAD_FILE_ACK,
    /// upload: file or section acknowledged, waiting for F_SR or F_LS
    UPLOAD_SECTION_READY,
    /// upload: section called, receiving segments until F_LS (LSQ 3)
    UPLOAD_SEGMENTS
  };

  /// @brief the one file transfer of a connection (both directions)
  struct FileTransfer {
    std::uint64_t connectionId{0};
    /// @brief changes on every new transfer, a late callback result of an
    /// older one is dropped
    std::uint64_t generation{0};
    FileState state{FileState::IDLE};
    std::uint16_t ca{0};
    std::uint32_t ioa{0};
    std::uint16_t nof{0};
    std::uint8_t oa{0};
    /// @brief download: sections to send, upload: sections received
    std::vector<std::string> sections;
    /// @brief index of the current section
    std::size_t section{0};
    /// @brief upload: announced length of the file
    std::uint32_t announced{0};
    /// @brief upload: octets of the acknowledged sections
    std::uint32_t received{0};
    /// @brief upload: announced length of the current section
    std::uint32_t sectionLength{0};
    /// @brief upload: segments of the current section
    std::string buffer;
    std::chrono::steady_clock::time_point lastActivity{};
  };

  std::atomic_bool fileTransferEnabled{false};
  std::atomic<std::uint_fast32_t> maxFileSize{1048576};
  std::atomic<std::uint_fast16_t> maxFileSections{255};
  std::atomic<std::uint_fast32_t> fileTransferTimeout_ms{3000};

  /// @brief MUTEX Lock to access fileTransfers, never held while calling out
  mutable std::mutex file_mutex;
  std::map<IMasterConnection, FileTransfer> fileTransfers;
  std::uint64_t fileGeneration{0};

  /// @brief handle a file transfer ASDU (types 120..127), any COT
  void handleFileAsdu(IMasterConnection connection, CS101_ASDU asdu);

  /// @brief abort transfers whose supervision time elapsed
  void checkFileTransferTimeouts();

  /// @brief drop the transfer of a closed connection
  void dropFileTransfer(IMasterConnection connection);

  /// @brief run a file callback on the bounded task path
  /// @return false if the notification limit refused it
  bool scheduleFileTask(const char *what, std::function<void(Server &)> task);

  /// @brief directory ASDUs (SQ = 1 per run of consecutive addresses)
  std::vector<OwnedAsdu> encodeFileDirectory(
      std::uint_fast16_t commonAddress, std::uint8_t oa,
      CS101_CauseOfTransmission cot,
      const std::vector<std::shared_ptr<Object::FileInfo>> &entries) const;

  /// @brief a file transfer frame with one information object (consumed)
  OwnedAsdu fileFrame(std::uint16_t ca, std::uint8_t oa,
                      CS101_CauseOfTransmission cot, bool negative,
                      InformationObject io) const;

  /// @brief segments and last segment of one section of a download
  void appendSection(std::vector<OwnedAsdu> &frames,
                     const FileTransfer &transfer) const;

  /**
   * @brief append replies for a connection in order and send what fits
   * @param connection requesting connection
   * @param frames replies, sent in this order after earlier queued replies
   */
  void queueReply(IMasterConnection connection, std::vector<OwnedAsdu> frames,
                  std::optional<std::uint64_t> expectedId = std::nullopt);

  /**
   * @brief hand queued replies to lib60870 as far as the queue has room,
   * schedule a retry for the rest
   * @param connection connection whose replies are sent
   * @param fromTask called by the scheduled retry
   */
  void pumpReplies(IMasterConnection connection, bool fromTask);

  /// @brief drop the queued replies of a closed connection
  void dropReplies(IMasterConnection connection);

  /**
   * @brief load a parameter of measured values (activation with a known
   * point of the same type) and confirm it with the value in operation
   * (101 7.4.9, V3 plan E2)
   */
  void handleParameter(
      IMasterConnection connection,
      const std::shared_ptr<Remote::Message::IncomingMessage> &message,
      const std::shared_ptr<Object::DataPoint> &point);

  /// @brief sent I frames per connection, counted lock-free on the
  /// connection's own thread (lib60870 holds its stateLock there)
  struct SentCounter {
    std::atomic<void *> key{nullptr};
    std::atomic<std::uint64_t> count{0};
  };
  std::array<SentCounter, 128> sentCounters{};

  /// @brief count a sent I frame of a connection
  void countSentFrame(IMasterConnection connection);

  /// @brief number of I frames sent to a connection so far
  std::uint64_t sentFrames(IMasterConnection connection) const;

  bool sendToConnection(IMasterConnection connection,
                        std::optional<std::uint64_t> connectionId,
                        CS101_ASDU asdu, bool expandGlobal = true);

  /**
   * @brief Cleans up expired selections within the server.
   *
   * The `cleanupSelections` method removes outdated selections from the
   * server's selection list. This process iterates through the current
   * selections to determine if their lifetime has exceeded the configured
   * selection timeout. Expired selections end without activation
   * termination (DEC-11).
   */
  void cleanupSelections();

  /**
   * @brief Removes all selections associated with the specified master
   * connection.
   *
   * This method iterates over the current selections and removes any selections
   * that are tied to the provided master connection id and frees their ASDU
   * copies, because the connection is expected to be lost.
   *
   * @param connectionId The id of the master connection whose associated
   * selections are to be removed, see getConnectionId().
   */
  void dropConnectionSelections(std::uint64_t connectionId);

  /**
   * @brief Removes all selections without sending an activation termination.
   *
   * Used by stop() and the destructor: the peers are gone and a connection
   * object reused after a restart must not inherit a selection.
   */
  void clearSelections();

  /**
   * @brief Selects a control point for execution in the server.
   *
   * The select method identifies a specific control point based on the details
   * provided in the incoming message. If the selection criteria are met (i.e.,
   * the control point type is valid, or it is not time-expired), the selection
   * is registered or updated. If the control point is selected by another
   * connection and that selection has not expired, the new selection is
   * rejected. An expired selection of another connection is taken over
   * silently and @p connection becomes the owner. A connection without an
   * entry in the connection map cannot select.
   *
   * @param connection The master connection that initiated the selection
   * process.
   * @param message A shared pointer to the incoming message containing control
   * point details such as type, originator address, common address, and
   * information object address.
   *
   * @return True if the selection was successfully created or updated; false
   * otherwise.
   */
  bool select(IMasterConnection connection,
              const std::shared_ptr<Remote::Message::IncomingMessage> &message);

  /**
   * @brief Cancels the requesting connection's own selection.
   *
   * Handles a command DEACTIVATION: looks up the selection addressed by the
   * message's common and information object addresses and removes it, but
   * only if it is owned by @p connection (same stable connection id, see
   * getConnectionId()) and has not expired. A missing, foreign, unknown or
   * expired selection is left untouched, so no peer can affect another
   * peer's selection through a cancel request.
   *
   * No activation termination is scheduled: the caller
   * answers with a DEACT_CON that already reports the outcome, and the
   * cancelled command must never execute afterwards.
   *
   * @param connection The master connection that requested the cancellation.
   * @param message A shared pointer to the incoming DEACTIVATION message
   * addressing the selection to cancel.
   *
   * @return True if the matching selection of this very connection was
   * removed; false if no cancellable selection exists.
   */
  bool cancelSelection(
      IMasterConnection connection,
      const std::shared_ptr<Remote::Message::IncomingMessage> &message);

  /**
   * @brief Executes a command on a specified data point based on an incoming
   * message.
   *
   * This method processes a command received from a remote source and executes
   * it on a target data point. In the case of select-and-execute command mode,
   * it ensures that the command was properly selected before execution. If the
   * selection conditions are not met, the command execution fails.
   * A consumed selection ends here; the activation termination follows the
   * ACT_CON, see scheduleCommandFollowUp() (DEC-11).
   *
   * @param connection A reference to the master connection initiating the
   * command.
   * @param message A shared pointer to the incoming message containing command
   * details.
   * @param point A shared pointer to the target data point to execute the
   * command on.
   * @return A `CommandResponseState` value indicating the result of the command
   * execution. Possible values are:
   *         - RESPONSE_STATE_FAILURE: Command execution failed.
   *         - RESPONSE_STATE_SUCCESS: Command execution succeeded.
   *         - RESPONSE_STATE_NONE: No response state determined.
   */
  CommandResponseState
  execute(IMasterConnection connection,
          std::shared_ptr<Remote::Message::IncomingMessage> message,
          std::shared_ptr<Object::DataPoint> point);

  /// @brief IP address of remote server
  const std::string ip{};

  ///< @brief Port of remote server
  const std::uint_fast16_t port = 0;

  /// @brief minimum interval between two periodic tasks
  const std::uint_fast16_t tickRate_ms{100};

  /// @brief selection init timestamp, to test against timeout
  const std::chrono::milliseconds selectTimeout_ms{10000};

  /// @brief tls handler
  const std::shared_ptr<Remote::TransportSecurity> security{nullptr};

  /// @brief unique key passed to lib60870 as handler parameter and used in
  /// instanceMap, see Module::nextCallbackKey()
  void *const instanceKey;

  /// @brief vector of stations accessible via this connection
  Object::StationVector stations{};

  /// @brief access mutex to lock station vector access
  mutable Module::GilAwareMutex station_mutex{"Server::station_mutex"};

  /// @brief lib60870-c slave struct
  CS104_Slave slave = nullptr;

  /// @brief state that defines if server thread should be running
  std::atomic_bool enabled{false};

  /// @brief server thread state
  std::atomic_bool running{false};

  /// @brief parameters of current server intance
  CS101_AppLayerParameters appLayerParameters;

  /// @brief counter interrogation may freeze and reset counters (DEC-9)
  std::atomic_bool counterFreezeEnabled{false};

  /// @brief ACT_TERM for executed direct commands (DEC-11)
  std::atomic_bool directActivationTermination{true};

  /// @brief ACT_TERM for set-point commands (DEC-11)
  std::atomic_bool setpointActivationTermination{true};

  /// @brief ACT_TERM for bitstring commands (DEC-11)
  std::atomic_bool bitstringActivationTermination{false};

  /// @brief maximum command delay in ms, negative: no check (D9)
  std::atomic<std::int64_t> maxCommandDelay_ms{-1};

  /// @brief refuse commands without time tag (D9)
  std::atomic_bool requireCommandTimeTag{false};

  /**
   * @brief drop a time-tagged command outside max_command_delay (D9)
   * @return true if the command is late: it must not be answered or executed
   */
  bool dropLateCommand(
      const std::shared_ptr<Remote::Message::IncomingMessage> &message);

  /// @brief announce the start with M_EI_NA_1 (DEC-12)
  std::atomic_bool autoEndOfInitialization{true};

  /// @brief the first started connection after start() is still to come
  std::atomic_bool startAnnouncementPending{false};

  /// @brief MUTEX Lock to access connectionMap
  mutable Module::GilAwareMutex connection_mutex{"Server::connection_mutex"};

  /// @brief map of all connections to store connection state
  std::map<IMasterConnection, PeerConnectionState> connectionMap{};

  /// @brief last connection id handed out, guarded by connection_mutex
  std::uint64_t lastConnectionId{0};

  /// @brief MUTEX Lock to access selectionVEcotr
  mutable Module::GilAwareMutex selection_mutex{"Server::selection_mutex"};

  /// @brief vector of all selections
  std::vector<Selection> selectionVector{};

  /// @brief number of active connections, maintained under connection_mutex
  std::atomic_uint_fast8_t activeConnections{0};

  /// @brief number of open connections, maintained under connection_mutex by
  /// connectionEventHandler; never read from lib60870 on a python path
  std::atomic_uint_fast8_t openConnections{0};

  /// @brief maximum number of connections (0-255), 0 = no limit
  std::atomic_uint_fast8_t maxOpenConnections{0};

  /// @brief redundancy mode, fixed at construction (G1)
  const CS104_ServerMode mode;

  /// @brief configured redundancy groups (name, allowed clients), guarded by
  /// lifecycle_mutex; lib60870 owns the group objects
  std::vector<std::pair<std::string, std::vector<std::string>>>
      redundancyGroups;

  /// @brief guards queuesReady and groupHandles: lib60870 creates the event
  /// buffers in CS104_Slave_start(). Never held while waiting for a thread.
  mutable std::mutex queue_mutex{};

  /// @brief the event buffers exist (set after the first start, cleared while
  /// a start replaces them); written under queue_mutex, read without it by
  /// the senders
  std::atomic_bool queuesReady{false};

  /// @brief lib60870 objects of redundancyGroups, owned by the slave
  std::vector<CS104_RedundancyGroup> groupHandles;

  std::priority_queue<Task> tasks;

  /// @brief bounds tasks fed by peer frames (SECURITY)
  Module::TaskLimiter notificationLimiter{
      "c104.Server", Module::MAX_PENDING_NOTIFICATION_TASKS};

  /// @brief server thread to execute periodic transmission
  std::thread *runThread = nullptr;

  /// @brief server thread mutex to not lock thread execution
  mutable std::mutex runThread_mutex{};

  /// @brief serializes start() and stop() (run thread ownership and the
  /// lib60870 slave start/stop) and protocol parameter writes against them.
  /// Taken without the GIL and before any other server mutex, never from a
  /// callback.
  mutable std::mutex lifecycle_mutex{};

  /// @brief whether the calling thread runs a callback of this server (its
  /// run thread or a lib60870 thread inside one of its handlers)
  bool isCallbackThread() const noexcept;

  /// @brief lock lifecycle_mutex; from a callback of this server only if it
  /// is free, otherwise std::runtime_error (stop() may wait for that thread)
  std::unique_lock<std::mutex> lockLifecycle(const char *name) const;

  /// @brief conditional variable to stop server thread without waiting for
  /// another loop
  mutable std::condition_variable_any runThread_wait{};

  /// @brief instance weak pointer list for safe static callbacks
  static std::unordered_map<void *, std::weak_ptr<Server>> instanceMap;

  /// @brief mutex to lock instanceMap read/write access
  static std::mutex instanceMapMutex;

  /// @brief python callback function pointer
  Module::Callback<void> py_onReceiveRaw{
      "Server.on_receive_raw", "(server: c104.Server, data: bytes) -> None"};

  /// @brief python callback function pointer
  Module::Callback<bool> py_onReceiveAsdu{
      "Server.on_receive_asdu",
      "(server: c104.Server, peer: c104.Peer, asdu: bytes) -> bool"};

  /// @brief lib60870 plugin that feeds on_receive_asdu; lib60870 keeps the
  /// pointer until the slave is destroyed, which may happen on a detached
  /// thread after this object is gone (see ~Server): shared ownership
  std::shared_ptr<sCS101_SlavePlugin> asduPlugin{
      std::make_shared<sCS101_SlavePlugin>()};

  /// @brief python callback function pointer
  Module::Callback<void> py_onSendRaw{
      "Server.on_send_raw", "(server: c104.Server, data: bytes) -> None"};

  /// @brief python callback function pointer
  Module::Callback<void> py_onLateCommand{"Server.on_late_command",
                                          "(server: c104.Server, message: "
                                          "c104.IncomingMessage, delay: "
                                          "datetime.timedelta) -> None"};

  Module::Callback<CommandResponseState> py_onClockSync{
      "Server.on_clock_sync", "(server: c104.Server, ip: str, date_time: "
                              "c104.DateTime) -> c104.ResponseState"};

  /// @brief python callback function pointer
  Module::Callback<void> py_onUnexpectedMessage{
      "Server.on_unexpected_message",
      "(server: c104.Server, message: c104.IncomingMessage, cause: c104.Umc) "
      "-> None"};

  Module::Callback<py::object> py_onFileDirectory{
      "Server.on_file_directory",
      "(server: c104.Server, station: c104.Station, io_address: int) -> "
      "list[c104.FileInfo]"};
  Module::Callback<py::object> py_onFileRequest{
      "Server.on_file_request",
      "(server: c104.Server, station: c104.Station, io_address: int, "
      "name_of_file: int) -> list[bytes] | None"};
  Module::Callback<bool> py_onFileAnnounced{
      "Server.on_file_announced",
      "(server: c104.Server, station: c104.Station, io_address: int, "
      "name_of_file: int, length: int) -> bool"};
  Module::Callback<CommandResponseState> py_onFileReceived{
      "Server.on_file_received",
      "(server: c104.Server, station: c104.Station, io_address: int, "
      "name_of_file: int, sections: list[bytes]) -> c104.ResponseState"};
  Module::Callback<bool> py_onFileDelete{
      "Server.on_file_delete",
      "(server: c104.Server, station: c104.Station, io_address: int, "
      "name_of_file: int) -> bool"};
  Module::Callback<bool> py_onFileQuery{
      "Server.on_file_query",
      "(server: c104.Server, station: c104.Station, io_address: int, "
      "name_of_file: int, start: c104.DateTime | None, stop: c104.DateTime "
      "| None) -> bool"};

  /// @brief python callback function pointer
  Module::Callback<CommandResponseState> py_onParameterActivation{
      "Server.on_parameter_activation",
      "(server: c104.Server, point: c104.Point, enabled: bool) -> "
      "c104.ResponseState"};

  /// @brief python callback function pointer
  Module::Callback<CommandResponseState> py_onResetProcess{
      "Server.on_reset_process",
      "(server: c104.Server, station: c104.Station | None, qualifier: "
      "c104.Qrp) -> c104.ResponseState"};

  /// @brief MUTEX Lock to access resetPendingStations
  mutable std::mutex resetPending_mutex;

  /// @brief stations that announce a remote reset (M_EI_NA_1, COI 2) on the
  /// next started connection (DEC-13)
  std::set<std::uint_fast16_t> resetPendingStations{};

  /// @brief close a connection unless lib60870 handed it to another peer
  void closeConnection(IMasterConnection connection,
                       std::uint64_t connectionId);

  /// @brief python callback function pointer
  Module::Callback<bool> py_onConnect{"Server.on_connect",
                                      "(server: c104.Server, ip: str) -> bool"};

  /// @brief server thread function
  void thread_run();

  /// @brief stop and join the server thread, must not be called from it
  void stopRunThread();

  /// @brief server thread function
  // @todo use callback thread
  // void thread_callback();

public:
  /**
   * @brief Retrieves the selector associated with a given common address (ca)
   * and information object address (ioa) from the selection vector.
   *
   * This function searches for a matching selector in the selection vector
   * based on the provided parameters. If a selection is found
   * and the time elapsed since its creation does not exceed
   * the configured selection timeout, the function returns the selector;
   * otherwise, it returns an empty optional.
   *
   * @param ca The common address to search for.
   * @param ioa The information object address to search for.
   * @return An optional containing the selector if found and valid;
   *         otherwise, an empty optional.
   */
  std::optional<uint8_t> getSelector(uint16_t ca, uint32_t ioa);

  /**
   * @brief Retrieves the shared instance of the Server associated with the
   * given key.
   *
   * This function is a thread-safe method to access Server instances stored in
   * an internal instance map. A weak reference is used for storage, and the
   * function returns a shared pointer to the associated Server instance. If the
   * key is not found in the map or the associated weak reference has expired, a
   * null shared pointer is returned.
   *
   * @param key A pointer serving as the unique identifier for the desired
   * Server instance.
   * @return A shared pointer to the Server instance associated with the given
   * key, or a null shared pointer if the key is not found or the instance has
   * been deallocated.
   */
  static std::shared_ptr<Server> getInstance(void *key);

  /**
   * @brief stop every live server, called by the c104 atexit hook
   * @details joins the lib60870 threads (handshakes, connections) while the
   * interpreter is still fully alive, so no thread is left waiting for the GIL
   * during finalization. Must not be called from a callback.
   */
  static void stopAllForShutdown();

  /**
   * @brief Key under which this instance is registered for the static lib60870
   * callbacks, see getInstance().
   *
   * @return opaque, process-wide unique token (not the object address)
   */
  [[nodiscard]] void *getCallbackKey() const noexcept { return instanceKey; }

  /**
   * @brief Callback to accept or decline incoming client connections
   * @param parameter reference to custom bound connection data
   * @param ipAddress ip address of client
   * @return
   */
  static bool connectionRequestHandler(void *parameter, const char *ipAddress);

  /**
   * @brief Callback to handle connection state changes
   * @param parameter reference to custom bound connection data
   * @param connection reference to internal connection object
   * @param event state change event (opened,closed,muted,unmuted identified via
   * constants)
   */
  static void connectionEventHandler(void *parameter,
                                     IMasterConnection connection,
                                     CS104_PeerConnectionEvent event);

  /**
   * @brief validate incoming ASDU, send negative response if invalid receiver
   * station or return ASDU wrapped in a IncomingMessage facade otherwise
   * @param connection reference to internal connection object
   * @param asdu incoming ASDU packet
   * @return
   */
  std::shared_ptr<Remote::Message::IncomingMessage>
  getValidMessage(IMasterConnection connection, CS101_ASDU asdu);

  /**
   * @brief Callback for logging incoming and outgoing byteStreams
   * @param parameter reference to custom bound connection data
   * @param connection reference to internal connection object
   * @param msg pointer to first character of message
   * @param msgSize character count of message
   * @param sent direction of message
   * @warning DEBUG FUNCTION, IN ORDER TO ACTIVE THIS CALLBACK REMOVE COMMENT
   * WRAPPER IN CONSTRUCTOR
   */
  /**
   * @brief lib60870 common address check, applied to test commands only
   * (C_TS_TA_1, 104 8.8)
   * @param parameter instance key
   * @param ca common address of the received ASDU
   * @return false for a test command to an unknown station (COT 46)
   */
  static bool isCAAllowedHandler(void *parameter, int ca);

  static void rawMessageHandler(void *parameter, IMasterConnection connection,
                                uint_fast8_t *msg, int msgSize, bool sent);

  /**
   * @brief lib60870 slave plugin: called for every received ASDU before the
   * built-in handling of lib60870 and before the handlers of this class
   * @return HANDLED if on_receive_asdu claimed the ASDU
   */
  static CS101_SlavePlugin_Result
  pluginAsduHandler(void *parameter, IMasterConnection connection,
                    CS101_ASDU asdu);

  /**
   * @brief state of a connection that just opened, with its handle; call
   * with connection_mutex held
   */
  PeerConnectionState newPeerState(IMasterConnection connection,
                                   const char *address, bool active);

  /// @brief mark every handle closed and forget the connections; call with
  /// connection_mutex held
  void clearConnections();

  // /**
  //  * @brief Callback for reacting on incoming clock sync command and sending
  //  * responses
  //  * @param parameter reference to custom bound connection data
  //  * @param connection reference to internal connection object
  //  * @param asdu incoming ASDU packet
  //  * @param newtime synchronized current timestamp formated as CP56Time2a
  //  * @return if command was handled.. if not it will be passed to asduHandler
  //  */
  // static bool clockSyncHandler(void *parameter, IMasterConnection connection,
  // CS101_ASDU asdu, CP56Time2a newtime);

  /**
   * @brief Callback for reacting on incoming interrogation command and sending
   * responses
   * @param parameter reference to custom bound connection data
   * @param connection reference to internal connection object
   * @param asdu incoming ASDU packet
   * @param qoi which group of states and measurements are requested for
   * interrogation (group 1-16 or general represented in constants)
   * @return if command was handled.. if not it will be passed to asduHandler
   */
  static bool interrogationHandler(void *parameter,
                                   IMasterConnection connection,
                                   CS101_ASDU asdu,
                                   QualifierOfInterrogation qoi);

  /**
   * @brief Callback for reacting on incoming counter interrogation command and
   * sending responses
   * @param parameter reference to custom bound connection data
   * @param connection reference to internal connection object
   * @param asdu incoming ASDU packet
   * @param qcc which group of counters are requested for interrogation (group
   * 1-4 or general represented in constants)
   * @return if command was handled.. if not it will be passed to asduHandler
   */
  static bool counterInterrogationHandler(void *parameter,
                                          IMasterConnection connection,
                                          CS101_ASDU asdu, QualifierOfCIC qcc);

  /**
   * @brief Callback for reacting on incoming read request command and sending
   * responses
   * @param parameter reference to custom bound connection data
   * @param connection reference to internal connection object
   * @param asdu incoming ASDU packet
   * @param ioAddress unqiue identifier of information object whom's state/value
   * should be responded
   * @return if command was handled.. if not it will be passed to asduHandler
   */
  static bool readHandler(void *parameter, IMasterConnection connection,
                          CS101_ASDU asdu, int ioAddress);

  /**
   * @brief Callback for reacting on incoming commands
   * @param parameter reference to custom bound connection data
   * @param connection reference to internal connection object
   * @param asdu incoming ASDU packet
   * @return if command was handled.. if not server responds negative
   * confirmation to sender
   */
  static bool asduHandler(void *parameter, IMasterConnection connection,
                          CS101_ASDU asdu);

  /**
   * @brief Generates a string representation of the server instance.
   *
   * This method provides a detailed description of the server instance,
   * including its IP address, port number, the number of connected clients, the
   * number of associated stations, and the memory address of the server object.
   *
   * @return A string containing the server's state and attributes.
   */
  std::string toString() const {
    size_t lencon = 0;
    {
      std::scoped_lock<Module::GilAwareMutex> const lock(connection_mutex);
      lencon = connectionMap.size();
    }
    size_t lenst = 0;
    {
      std::scoped_lock<Module::GilAwareMutex> const lock(station_mutex);
      lenst = stations.size();
    }
    std::ostringstream oss;
    oss << "<104.Server ip=" << ip << ", port=" << std::to_string(port)
        << ", #clients=" << std::to_string(lencon)
        << ", #stations=" << std::to_string(lenst) << " at " << std::hex
        << std::showbase << reinterpret_cast<std::uintptr_t>(this) << ">";
    return oss.str();
  };
};

#endif // C104_SERVER_H
