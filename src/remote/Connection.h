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
 * @file Connection.h
 * @brief manage 60870-5-104 connection from scada to a remote terminal unit
 *
 * @package iec104-python
 * @namespace Remote
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#ifndef C104_REMOTE_CONNECTION_H
#define C104_REMOTE_CONNECTION_H

#include "ProtocolParameters.h"
#include "module/Callback.h"
#include "module/GilAwareMutex.h"
#include "object/FileInfo.h"
#include "object/Station.h"
#include "types.h"

#include <condition_variable>
#include <deque>

namespace Remote {
class Connection;

/**
 * @brief connections of one client to the same process image, of which only
 * one is started (redundancy group, IEC 60870-5-104 clause 10, V3 plan G2)
 */
struct RedundancyGroup {
  /// @brief guards started
  std::mutex mutex;
  /// @brief members in the order given, fixed at creation
  std::vector<std::weak_ptr<Connection>> members;
  /// @brief the member chosen to carry user data, empty if none is open
  std::weak_ptr<Connection> started;
  /// @brief owner of the members, also after a member was removed from it
  std::weak_ptr<Client> client;
};

/**
 * @brief connection model for connections via client component to remote
 * servers
 */
class Connection : public std::enable_shared_from_this<Connection> {
public:
  // noncopyable
  Connection(const Connection &) = delete;
  Connection &operator=(const Connection &) = delete;

  /**
   * @brief Create a new (still closed) connection to a remote server identified
   * via ip and port
   * @param client client instance reference
   * @param ip ip address or hostname of remote server
   * @param port port address of remote server
   * @param command_timeout_ms default timeout for command confirmation
   * @param init connection initialization procedure
   * @param transport_security communication encryption instance reference
   * @param originator_address client identification address
   * @return owning pointer of new Connection instance
   * @throws std::invalid_argument if ip or port invalid
   */
  [[nodiscard]] static std::shared_ptr<Connection> create(
      std::shared_ptr<Client> client, const std::string &ip,
      const uint_fast16_t port = IEC_60870_5_104_DEFAULT_PORT,
      const uint_fast16_t command_timeout_ms = 10000,
      const ConnectionInit init = INIT_ALL,
      std::shared_ptr<Remote::TransportSecurity> transport_security = nullptr,
      const uint_fast8_t originator_address = 0) {
    // Not using std::make_shared because the constructor is private.
    auto connection = std::shared_ptr<Connection>(
        new Connection(std::move(client), ip, port, command_timeout_ms, init,
                       std::move(transport_security), originator_address));

    // track reference as weak pointer for safe static callbacks
    std::lock_guard<std::mutex> lock(instanceMapMutex);
    instanceMap[connection->instanceKey] = connection;

    return connection;
  }

  /**
   * @brief Close and destroy a connection to a remote server
   */
  ~Connection();

  /**
   * Getter for connectionString to remote server
   * @return ip:port string
   */
  std::string getConnectionString() const;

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
   * Getter for connection state
   * @return connection state enum
   */
  ConnectionState getState() const;

  /**
   * @brief Setter for originatorAddress: who is the originator of a client
   * message
   * @param address originator address of a client message
   */
  void setOriginatorAddress(std::uint_fast8_t address);

  /**
   * @brief Getter for originatorAddress: who is the originator of a client
   * message
   * @return originator address of a client message
   */
  std::uint_fast8_t getOriginatorAddress() const;

  /// @brief test if direct commands wait for the activation termination
  bool isAwaitActivationTermination() const;

  /**
   * @brief wait for ACT_TERM after ACT_CON for direct commands too (DEC-11);
   * select-and-execute commands always wait, as in v2
   */
  void setAwaitActivationTermination(bool value);

  /// @brief test if set-point commands wait for the activation termination
  bool isAwaitSetpointTermination() const;

  /// @brief set-point commands wait for ACT_TERM (optional, 101 7.4.7)
  void setAwaitSetpointTermination(bool value);

  /// @brief test if bitstring commands wait for the activation termination
  bool isAwaitBitstringTermination() const;

  /// @brief bitstring commands wait for ACT_TERM (direct mode only)
  void setAwaitBitstringTermination(bool value);

  // ---- file transfer (V3 plan F2, DEC-16) ----

  /// @brief largest file in octets that read_file accepts
  std::uint_fast32_t getMaxFileSize() const;
  /// @throws std::invalid_argument outside 1..16777215
  void setMaxFileSize(std::uint_fast32_t value);

  /**
   * @brief read the file directory of a station (F_SC_NA_1 with COT 5)
   * @throws Remote::FileTransferError on refusal or timeout
   */
  std::vector<std::shared_ptr<Object::FileInfo>>
  readDirectory(std::uint_fast16_t commonAddress, std::uint_fast32_t ioa,
                std::uint_fast32_t timeout_ms);

  /**
   * @brief read a file (monitor direction, 101 7.4.11.2.6)
   * @return the sections of the file
   * @throws Remote::FileTransferError on refusal, checksum failure, limit,
   * abort or timeout
   */
  std::vector<std::string> readFile(std::uint_fast16_t commonAddress,
                                    std::uint_fast32_t ioa,
                                    std::uint_fast16_t nameOfFile,
                                    std::uint_fast32_t timeout_ms);

  /**
   * @brief write a file (control direction, 104 7.11)
   * @return true if the server acknowledged the file positively
   * @throws std::invalid_argument for more than 255 sections, an empty
   * section or more than 16777215 octets
   */
  bool writeFile(std::uint_fast16_t commonAddress, std::uint_fast32_t ioa,
                 std::uint_fast16_t nameOfFile,
                 const std::vector<std::string> &sections,
                 std::uint_fast32_t timeout_ms);

  /// @brief delete a file (SCQ 4), true if confirmed positively
  bool deleteFile(std::uint_fast16_t commonAddress, std::uint_fast32_t ioa,
                  std::uint_fast16_t nameOfFile, std::uint_fast32_t timeout_ms);

  /// @brief QueryLog (F_SC_NB_1), true if confirmed positively
  bool queryLog(std::uint_fast16_t commonAddress, std::uint_fast32_t ioa,
                std::uint_fast16_t nameOfFile,
                const std::optional<Object::DateTime> &start,
                const std::optional<Object::DateTime> &stop,
                std::uint_fast32_t timeout_ms);

  /// @throws std::invalid_argument if callable signature does not match
  void setOnFileDirectoryCallback(py::object &callable);

  /// @brief test if frames with the test bit update stored values (E5)
  bool isAcceptTestFrames() const;

  /// @brief frames with the test bit update stored values (101 7.2.3)
  void setAcceptTestFrames(bool value);

  /// @brief test if an end of initialization re-runs the initialization
  bool isReinitOnEndOfInitialization() const;

  /**
   * @brief re-run the configured initialization when the server reports the
   * end of its initialization (M_EI_NA_1, 101 7.4.5, DEC-12)
   */
  void setReinitOnEndOfInitialization(bool value);

  /**
   * @brief handle a received end of initialization (M_EI_NA_1): invoke the
   * client callback, then request a re-initialization
   * @param station reporting station
   * @param coi raw cause of initialization
   */
  void handleEndOfInitialization(std::shared_ptr<Object::Station> station,
                                 std::uint_fast8_t coi);

  /**
   * @brief schedule a re-run of the configured initialization procedure
   * (DEC-12)
   * @details only for started connections with an initialization procedure
   * that sends commands; shares the claim of the initial run, so a burst of
   * requests queues at most one initialization
   * @return true if a re-initialization was scheduled
   */
  bool requestReinitialization();

  /**
   * @brief getter for client
   * @return shared pointer to the owning client instance, optional
   */
  std::shared_ptr<Client> getClient() const;

  /// @brief Client::getReceiveThreadTag() of the owning client, nullptr
  /// without client
  const void *getClientThreadTag() const;

  // Station accessors

  /**
   * @brief Open a created connection to remote server
   */
  void connect();

  /**
   * @brief Close a created connection to remote server
   * @return information on operation success
   */
  void disconnect();

  /**
   * @brief Close the connection and release the reference to the owning
   * client, called if the connection is removed from its client
   */
  void detach();

  /**
   * @brief Test if connection to remote server is open
   * @return information on open state
   */
  bool isOpen() const;

  /**
   * @brief Test if connection to remote server is muted
   * @return information on muted state
   */
  bool isMuted() const;

  /**
   * @brief Test if data transfer is started on this connection
   * @details true once STARTDT was confirmed by the server and until STOPDT is
   * requested or the connection closes. User data (commands, interrogation,
   * read, clock sync, test) may only be sent in this state (IEC 60870-5-104
   * 5.3); the connection state can still be OPEN_MUTED while the
   * initialization sequence runs after STARTDT_CON.
   * @return information on started state
   */
  bool isStarted() const;

  /**
   * @brief Test if an initialization procedure is still queued for this
   * connection
   * @details exposed for the STARTDT_CON flood regression test of
   * SECURITY.md M13; not part of the python API
   * @return information on pending initialization state
   */
  bool isInitializationPending() const;

  /**
   * @brief Run a connection initialization as if the queued task had run
   * @details exposed for the initialization containment regression test of
   * SECURITY.md M13; not part of the python API
   * @return true if the initialization could be claimed and was executed
   */
  bool runPendingInitializationForTesting();

  /**
   * @brief Mute an open connection to remote server - disable messages from
   * server to client
   * @return information on operation success
   */
  bool mute() const;

  /**
   * @brief Unmute an open connection to remote server - enabled messages from
   * server to client
   * @return information on operation success
   */
  bool unmute() const;

  // REDUNDANCY (IEC 60870-5-104 clause 10, V3 plan G2)

  /**
   * @brief join a redundancy group, see Client::addRedundancyGroup()
   */
  void setRedundancyGroup(std::shared_ptr<RedundancyGroup> group);

  /**
   * @brief the redundancy group of this connection or nullptr
   */
  std::shared_ptr<RedundancyGroup> getRedundancyGroup() const;

  /**
   * @brief the members of the redundancy group of this connection, empty
   * outside a group
   */
  std::vector<std::shared_ptr<Connection>> getRedundancyMembers() const;

  /**
   * @brief manual switch-over (104 10.2): STOPDT on the started connection of
   * the group, wait for STOPDT_CON, then STARTDT on this connection and wait
   * for STARTDT_CON
   *
   * @param timeout_ms how long to wait for each confirmation
   * @return true if this connection is started
   * @throws std::invalid_argument the connection is not in a group
   */
  bool activate(std::uint_fast32_t timeout_ms);

  /**
   * @brief connection initialization procedure given at creation
   */
  ConnectionInit getInit() const { return init.load(); }

  // LOCAL ADDRESS AND BUFFER (V3 plan G3)

  /**
   * @brief bind the connection to a local IPv4 address and TCP port; only
   * for a new connection, see Client::addConnection()
   * @param local_ip local IPv4 address, "0.0.0.0" for any
   * @param local_port local TCP port, 0: chosen by the operating system
   * @throws std::invalid_argument invalid address or port
   */
  void setLocalAddress(const std::string &local_ip,
                       std::uint_fast16_t local_port);

  /**
   * @brief local IPv4 address given at creation, empty if none
   */
  std::string getLocalIP() const { return localIp; }

  /**
   * @brief local TCP port given at creation, 0 if chosen by the system
   */
  std::uint_fast16_t getLocalPort() const { return localPort; }

  /**
   * @brief whether k I frames wait for their acknowledgement, so the next
   * one cannot be sent now (IEC 60870-5-104 5.5)
   */
  bool isTransmitBufferFull() const;

  // Client accessors

  /**
   * @brief Setter for muted state
   * @param value value of new muted state (true = muted, false = unmuted)
   */
  void setMuted(bool value);

  /**
   * @brief Setter for open state: Mark connection as open
   */
  void setOpen();

  /**
   * @brief Setter for open state: Mark connection as closed, start reconnect
   * state
   */
  void setClosed();

  /**
   * @brief let every call that waits for a response return now, as failed:
   * the link is closed and no response can arrive
   */
  void abortPendingResponses();

  /**
   * @brief the client stops: drop a pending initialization and wake everyone
   * who waits for a response, so the thread of the client can be joined
   * without waiting for a command timeout
   */
  void abortForStop();

  /**
   * @brief close the socket of a connection that opened after disconnect()
   * was requested while it was still connecting (OPEN_AWAIT_CLOSED)
   * @details runs on a neutral thread started by setOpen(), so it neither
   * depends on the client's run thread nor self-joins the receive thread
   */
  void closePendingOpen();

  /**
   * @brief add command id to awaiting command result map
   * @param cmdId unique command id
   * @param state command process state
   * @throws std::runtime_error if cmdId already in use
   */
  void prepareCommandSuccess(const std::string &cmdId,
                             CommandProcessState state);

  /**
   * @brief mark a command success as failed to fail fast
   * @param cmdId unique command id
   */
  void cancelCommandSuccess(const std::string &cmdId);

  /**
   * @brief Wait for command confirmation and success information, release
   * outgoing message LOCK for this command and get information on last commands
   * success
   * @details Returns immediately if the result was already delivered by
   * setCommandSuccess() before this call, so a fast peer response cannot be
   * mistaken for a timeout. Blocks up to the client command timeout otherwise,
   * and reports false on timeout.
   * @param cmdId unique command id
   * @return information on last command success
   */
  bool awaitCommandSuccess(const std::string &cmdId);

  /**
   * @brief Set success state of last command
   * @param message incoming message
   */
  void setCommandSuccess(std::shared_ptr<Message::IncomingMessage> message);

  /**
   * @brief Test if Stations exists at this NetworkStation
   * @return information on availability of child Station objects
   */
  bool hasStations() const;

  /**
   * @brief Get a list of all Stations
   * @return vector with object stationer
   */
  Object::StationVector getStations() const;

  /**
   * @brief Get a Station that exists at this NetworkStation and is identified
   * via information object address
   * @return Stationer to Station or nullptr
   */
  std::shared_ptr<Object::Station>
  getStation(std::uint_fast16_t commonAddress) const;

  /**
   * @brief Checks whether a remote Station with the given common address exists
   * on this client Connection.
   * @param commonAddress The common address (CA) used to identify the Station.
   * @return True if a Station with the specified common address exists,
   * otherwise false.
   */
  bool hasStation(std::uint_fast16_t commonAddress) const;

  /**
   * @brief Adds a new remote Station to this client Connection.
   * @param commonAddress The common address (CA) that uniquely identifies the
   * new Station.
   * @return A shared pointer to the newly added Station.
   */
  std::shared_ptr<Object::Station> addStation(std::uint_fast16_t commonAddress);

  /**
   * @brief Removes an existing remote Station from this client Connection.
   *
   * @param commonAddress The common address (CA) of the Station to be removed.
   * @return True if the Station was successfully removed, otherwise false.
   */
  bool removeStation(std::uint_fast16_t commonAddress);

  /**
   * @brief Get a validated view onto the protocol parameters to be able to
   * read and update these. Writes are range checked and rejected unless the
   * connection is CLOSED; the view keeps the connection alive.
   */
  std::shared_ptr<ProtocolParameters> getParameters() const;

  /**
   * @brief set python callback that will be executed on incoming message
   * @throws std::invalid_argument if callable signature does not match
   */
  void setOnReceiveRawCallback(py::object &callable);

  /**
   * @brief set python callback that sees every received ASDU before the
   * connection handles it and may claim it (V3 plan I5)
   * @throws std::invalid_argument if callable signature does not match
   */
  void setOnReceiveAsduCallback(py::object &callable);

  /**
   * @brief send the octets of an ASDU without checking their content
   * @param data octets from the type identification on
   * @return if the ASDU was sent
   * @throws std::invalid_argument if the length is not that of an ASDU
   */
  bool sendAsdu(const std::string &data);

  /**
   * @brief write the octets of a frame to the socket as they are (through
   * TLS if the connection uses it), nothing is checked or counted
   * @param frame octets of one or more APDUs
   * @return if all octets were written (or queued, see sendLater)
   * @throws std::invalid_argument if the frame is empty or too long
   */
  bool sendRaw(const std::string &frame);

  /**
   * @brief Execute configured callback handlers on receiving raw messages.
   *
   * @param msg Pointer to the raw message data.
   * @param msgSize Size of the raw message data in bytes.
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
   * @param msg Pointer to the raw message data to be sent.
   * @param msgSize Size of the raw message in bytes.
   */
  void onSendRaw(unsigned char *msg, int msgSize);

  /**
   * @brief set python callback that will be executed on connection state
   * changes
   * @throws std::invalid_argument if callable signature does not match
   */
  void setOnStateChangeCallback(py::object &callable);

  /**
   * @brief set python callback that will be executed on unexpected incoming
   * messages
   * @throws std::invalid_argument if callable signature does not match
   */
  void setOnUnexpectedMessageCallback(py::object &callable);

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
  void onUnexpectedMessage(std::shared_ptr<Message::IncomingMessage> message,
                           UnexpectedMessageCause cause);

  /**
   * @brief getter for connectedAt
   * @return the time point the currently active connection was established,
   * optional
   */
  std::optional<std::chrono::system_clock::time_point> getConnectedAt() const;

  /**
   * @brief getter for disconnectedAt
   * @return the time point the last connection was disconnected, nothing if
   * currently connected or never connected
   */
  std::optional<std::chrono::system_clock::time_point>
  getDisconnectedAt() const;

  /**
   * @brief send interrogation command
   * @param commonAddress
   * @param cause
   * @param qualifier
   * @param wait_for_response
   * @return success information
   * @throws std::invalid_argument if qualifier is invalid
   */
  bool interrogation(std::uint_fast16_t commonAddress,
                     CS101_CauseOfTransmission cause = CS101_COT_ACTIVATION,
                     CS101_QualifierOfInterrogation qualifier = QOI_STATION,
                     bool wait_for_response = true);

  /**
   * @brief send counter interrogation command
   * @param commonAddress station address
   * @param cause transmission reason
   * @param qualifier targeted counters
   * @param freeze counter behaviour
   * @param wait_for_response blocking or non-blocking
   * @return success information
   * @throws std::invalid_argument if qualifier is invalid
   */
  bool
  counterInterrogation(std::uint_fast16_t commonAddress,
                       CS101_CauseOfTransmission cause = CS101_COT_ACTIVATION,
                       CS101_QualifierOfCounterInterrogation qualifier =
                           CS101_QualifierOfCounterInterrogation::GENERAL,
                       CS101_FreezeOfCounterInterrogation freeze =
                           CS101_FreezeOfCounterInterrogation::READ,
                       bool wait_for_response = true);

  /**
   * @brief send clock synchronization command
   * @param commonAddress station address
   * @param wait_for_response blocking or non-blocking
   * @param dateTime time to send, the current time if empty (taken when the
   * command is sent); expressed in the station's timezone, UTC for the global
   * common address or an unknown station
   * @return success information
   * @throws std::invalid_argument if the wall clock is outside 2000..2099
   */
  bool clockSync(std::uint_fast16_t commonAddress,
                 bool wait_for_response = true,
                 std::optional<Object::DateTime> dateTime = std::nullopt);

  /**
   * @brief activate or deactivate the periodic transmission of a point at the
   * server (P_AC_NA_1, QPA 3, 101 7.4.9, V3 plan E3)
   * @param point client-sided state, measured value or counter point
   * @param enabled ACTIVATION (true) or DEACTIVATION (false)
   * @param wait_for_response wait for ACT_CON or DEACT_CON
   * @return true if confirmed positively (or sent, without waiting)
   */
  bool setPeriodicTransmission(std::shared_ptr<Object::DataPoint> point,
                               bool enabled, bool wait_for_response);

  /**
   * @brief cancel the selection of a select-and-execute command point
   * (DEACTIVATION, waits for DEACT_CON, V3 plan D7)
   * @param point client command point in select-and-execute mode
   * @return true if the server confirmed the cancel positively
   * @throws std::invalid_argument for other points
   */
  bool cancelSelection(std::shared_ptr<Object::DataPoint> point);

  /**
   * @brief send reset process command (C_RP_NA_1, V3 plan DEC-13)
   * @param commonAddress station address
   * @param qualifier kind of reset
   * @param wait_for_response blocking or non-blocking, completes on ACT_CON
   * @return success information
   */
  bool resetProcess(std::uint_fast16_t commonAddress,
                    CS101_QualifierOfResetProcess qualifier =
                        CS101_QualifierOfResetProcess::GENERAL_RESET,
                    bool wait_for_response = true);

  /**
   * @brief send test command
   * @param commonAddress station address
   * @param with_time include a timestamp in the test command
   * @param wait_for_response blocking or non-blocking
   * @return success information
   */
  bool test(std::uint_fast16_t commonAddress, bool with_time = true,
            bool wait_for_response = true);

  /**
   * @brief transmit a command to a remote server
   * @param point control point
   * @param cause reason for transmission
   * @param timestamp with or without time tag, std::nullopt follows the point
   * @param originator originator address of this command, 0: that of the
   * connection
   * @returns if operation was successful
   * @throws std::invalid_argument if point type is not supported for this
   * operation
   */
  bool transmit(std::shared_ptr<Object::DataPoint> point,
                CS101_CauseOfTransmission cause,
                std::optional<bool> timestamp = std::nullopt,
                std::uint_fast8_t originator = 0);

  /**
   * @brief add command id to awaiting command result map
   * @param message outgoing message
   * @param wait_for_response blocking or non-blocking
   * @param state command process state
   * @returns if command preparation was successfully (no collision with active
   * sequence)
   */
  bool command(std::shared_ptr<Message::OutgoingMessage> message,
               bool wait_for_response = true,
               CommandProcessState state = COMMAND_AWAIT_CON);

  /**
   * @brief send a point read command to remote server
   * @param point monitoring point
   * @param wait_for_response blocking or non-blocking
   * @returns if operation was successful
   * @throws std::invalid_argument if point type is not supported for this
   * operation
   */
  bool read(std::shared_ptr<Object::DataPoint> point,
            bool wait_for_response = true);

  /**
   * Retrieves the shared instance of the Connection associated with the given
   * key.
   *
   * This function is a thread-safe method to access Connection instances stored
   * in an internal instance map. A weak reference is used for storage, and the
   * function returns a shared pointer to the associated Connection instance. If
   * the key is not found in the map or the associated weak reference has
   * expired, a null shared pointer is returned.
   *
   * @param key A pointer serving as the unique identifier for the desired
   * Connection instance.
   * @return A shared pointer to the Connection instance associated with the
   * given key, or a null shared pointer if the key is not found or the instance
   * has been deallocated.
   */
  static std::shared_ptr<Connection> getInstance(void *key);

  /// @brief all live connections (c104 atexit hook)
  static std::vector<std::shared_ptr<Connection>> getAllInstances();

  /**
   * @brief Key under which this instance is registered for the static lib60870
   * callbacks, see getInstance().
   *
   * @return opaque, process-wide unique token (not the object address)
   */
  [[nodiscard]] void *getCallbackKey() const noexcept { return instanceKey; }

  /**
   * @brief Callback for logging incoming and outgoing byteStreams
   * @param parameter reference to custom bound connection data
   * @param msg pointer to first character of message
   * @param msgSize character count of message
   * @param sent direction of message
   * @warning DEBUG FUNCTION, IN ORDER TO ACTIVE THIS CALLBACK REMOVE COMMENT
   * WRAPPER IN Connect(connectionState)
   */
  static void rawMessageHandler(void *parameter, uint_fast8_t *msg, int msgSize,
                                bool sent);

  /**
   * @brief Callback to handle connection state changes
   * @param parameter reference to custom bound connection data
   * @param connection internal CS104_Connection connection object reference
   * @param event state change event (opened,closed,muted,unmuted identified via
   * constants)
   */
  static void connectionHandler(void *parameter, CS104_Connection connection,
                                CS104_ConnectionEvent event);

  /**
   * @brief Callback to handle incomming reports from remote servers
   * @param parameter reference to custom bound connection data
   * @param address NOT USED IN CS104 - relict from CS101
   * @param asdu incoming message formatted as ASDU object
   * @return
   */
  static bool asduHandler(void *parameter, int address, CS101_ASDU asdu);

private:
  /**
   * @brief Create a new (still closed) connection to a remote server identified
   * via ip and port
   * @param _client client instance reference
   * @param _ip ip address or hostname of remote server
   * @param _port port address of remote server
   * @param command_timeout_ms default timeout for command confirmation
   * @param init connection initialization procedure
   * @param transport_security communication encryption instance reference
   * @param originator_address client identification address
   * @throws std::invalid_argument if ip or port invalid
   */
  Connection(std::shared_ptr<Client> _client, const std::string &_ip,
             uint_fast16_t _port, uint_fast16_t command_timeout_ms,
             ConnectionInit init,
             std::shared_ptr<Remote::TransportSecurity> transport_security,
             uint_fast8_t originator_address);

  /// @brief client object reference
  std::weak_ptr<Client> client{};

  /// @brief keeps the TLS configuration alive for as long as the lib60870
  /// connection (which holds a raw pointer to it) exists, independent of the
  /// owning client's lifetime
  std::shared_ptr<Remote::TransportSecurity> security{nullptr};

  /// @brief unique key passed to lib60870 as handler parameter and used in
  /// instanceMap, see Module::nextCallbackKey()
  void *const instanceKey;

  /// @brief guards client, which is reset by detach() while other threads
  /// read it
  mutable std::mutex client_mutex;

  /// @brief MUTEX Lock to access non atomic connection information
  mutable Module::GilAwareMutex connection_mutex{
      "Connection::connection_mutex"};

  /// @brief timeout in milliseconds before an inactive connection gets closed
  std::atomic_uint_fast16_t commandTimeout_ms{10000};

  /// @brief IP address of remote server
  std::string ip = "";

  /// @brief Port of remote server
  std::uint_fast16_t port = 0;

  /// @brief connection initialization commands
  std::atomic<ConnectionInit> init{INIT_ALL};

  /// @brief originator address of outgoing messages
  std::atomic_uint_fast8_t originatorAddress{0};

  /// @brief direct commands wait for ACT_TERM (DEC-11, default as v2)
  std::atomic_bool awaitActivationTermination{false};

  /// @brief M_EI_NA_1 re-runs the initialization (DEC-12)
  std::atomic_bool reinitOnEndOfInitialization{true};

  /// @brief test frames update stored values (E5)
  std::atomic_bool acceptTestFrames{false};

  /// @brief a decoded file transfer frame for the waiting caller (F2)
  struct FileFrame {
    int type{0};
    int cot{0};
    bool negative{false};
    std::uint16_t ca{0};
    std::uint32_t ioa{0};
    std::uint16_t nof{0};
    std::uint8_t nos{0};
    /// @brief FRQ, SRQ, SCQ, LSQ or AFQ
    std::uint8_t qualifier{0};
    std::uint32_t length{0};
    std::uint8_t chs{0};
    std::string data;
    std::vector<std::shared_ptr<Object::FileInfo>> entries;
    bool lastEntry{false};
  };

  std::atomic<std::uint_fast32_t> maxFileSize{1048576};

  /// @brief serializes the file transfer calls of this connection
  std::mutex file_call_mutex;

  /// @brief guards fileInbox and fileTransferActive
  std::mutex file_inbox_mutex;
  std::condition_variable file_cv;
  std::deque<FileFrame> fileInbox;
  bool fileTransferActive{false};
  bool fileInboxOverflow{false};

  /// @brief entries of a spontaneous directory whose last entry (LFD) has
  /// not arrived yet, per common address; guarded by file_inbox_mutex
  std::map<std::uint16_t, std::vector<std::shared_ptr<Object::FileInfo>>>
      spontaneousDirectory;

  /// @brief drop the collected entries of unfinished spontaneous directories
  void clearSpontaneousDirectory();

  /// @brief route a received file ASDU (types 120..127, receive thread)
  void handleFileAsdu(CS101_ASDU asdu);

  /// @brief start collecting file frames for the calling thread
  void beginFileTransfer();
  /// @brief stop collecting, drop what is left
  void endFileTransfer();

  /// @brief next collected frame, nullopt on timeout or a lost connection
  /// @throws Remote::FileTransferError if the inbox overflowed
  std::optional<FileFrame>
  awaitFileFrame(std::chrono::steady_clock::time_point deadline);

  /// @brief send one file information object (consumed)
  bool sendFileObject(CS101_CauseOfTransmission cot, std::uint16_t ca,
                      InformationObject io);

  /// @brief set-point commands wait for ACT_TERM (DEC-11)
  std::atomic_bool awaitSetpointTermination{true};

  /// @brief bitstring commands wait for ACT_TERM (DEC-11)
  std::atomic_bool awaitBitstringTermination{false};

  /// @brief connectionString to remote server (ip:port)
  std::string connectionString = "";

  /// @brief internal connection object
  CS104_Connection connection = nullptr;

  /// @brief how often was a connection opened successfully to remote server
  std::atomic_uint_fast16_t connectionCount{0};

  /// @brief STARTDT confirmed and no STOPDT requested since, see isStarted()
  mutable std::atomic_bool transferStarted{false};

  /// @brief local IPv4 address, empty if the system chooses (G3)
  std::string localIp{};

  /// @brief local TCP port, 0 if the system chooses (G3)
  std::uint_fast16_t localPort{0};

  /// @brief counts STOPDT_CON, see activate()
  std::atomic_uint_fast32_t stopConfirmations{0};

  /// @brief guards redundancyGroup
  mutable std::mutex group_mutex{};

  /// @brief redundancy group, nullptr outside a group (G2)
  std::shared_ptr<RedundancyGroup> redundancyGroup;

  /**
   * @brief whether this opened connection may send STARTDT: always outside a
   * group, in a group only if no other open member is the started one (then
   * this one becomes it)
   */
  bool claimStart();

  /**
   * @brief this connection carries user data now (STARTDT_CON received)
   */
  void markStarted();

  /**
   * @brief the started member of the group closed: start the next open
   * member (104 10.5, 10.6), or none if no member is open
   */
  void failOver();

  /// @brief current state of state machine behaviour
  std::atomic<ConnectionState> state{CLOSED};

  /// @brief the user asked for this connection to stay closed: set by
  /// disconnect(), cleared by connect(); a queued automatic reconnect honours
  /// it
  std::atomic_bool keepClosed{false};

  /// @brief incremented by every close that schedules a reconnect, a queued
  /// reconnect only runs if no newer close superseded it
  std::atomic_uint_fast64_t closeGeneration{0};

  /// @brief lib60870 sized its send buffer from k (first connect)
  std::atomic_bool everConnected{false};

  /// @brief serializes protocol parameter writes against the CLOSED ->
  /// connecting transition in connect(); never held while acquiring the GIL
  mutable std::mutex parameters_mutex;

  /**
   * @brief connect without touching keepClosed
   * @param automatic true for a queued reconnect, which is skipped if the
   * user asked the connection to stay closed
   */
  void connectImpl(bool automatic);

  /**
   * @brief check if the calling thread runs a handler of this connection or
   * the ASDU handler of any connection
   * @details true on the receive thread inside a lib60870 handler (and on a
   * TLS event thread, see Module::ScopedThreadOwner::ANY); closing the
   * lib60870 connection there would join the calling thread (SECURITY.md M2).
   * Also true inside the ASDU handler of another connection: lib60870 holds
   * the state lock of that connection there, so two connections whose
   * callbacks send on or close each other would wait for each other forever
   */
  bool isOwnThread() const noexcept;

  /**
   * @brief must a close or reopen of the link, which joins the receive
   * thread, run on a neutral thread? True on a receive thread and inside
   * every python callback: the callback of another object may be waited for
   * by exactly the thread that would be joined here
   */
  bool joinsLater() const noexcept;

  /// @brief key for Module::ScopedThreadOwner: the calling thread runs the
  /// ASDU handler of some connection, with the lib60870 state lock held
  inline static const char asduHandlerTag{0};

  /**
   * @brief run a send once the current callback returned: lib60870 holds the
   * state lock of the connection while it calls the ASDU handler, a send from
   * that thread would wait for it forever
   * @return if the work was queued (the client still exists)
   */
  bool sendLater(std::function<void(Connection &)> work);

  /**
   * @brief refuse a call that waits for a response inside a python callback
   * of any object, on any thread: the callback would block its thread (a
   * receive thread, the run thread of a client or server, the caller) until
   * the response or the timeout
   * @param name name of the call for the message
   * @param wait_for_response the call is refused only if it waits
   * @throws std::runtime_error inside a python callback
   */
  static void refuseWaitInCallback(const char *name, bool wait_for_response);

  /**
   * @brief a command issued from a callback of a connection: sent once
   * the callback returned
   * @throws std::runtime_error if the caller wants to wait for the response,
   * which the blocked thread itself would have to receive
   */
  bool sendFromOwnThread(const char *name, bool wait_for_response,
                         std::function<void(Connection &)> work);

  /**
   * @brief run work on a detached neutral thread holding a strong reference
   * @param work the blocking part of connect/disconnect/detach
   * @throws std::system_error if the thread cannot be started
   */
  void runDetached(void (*work)(Connection &));

  /// @brief close the lib60870 connection and connect asynchronously again
  void reopenLink();

  /**
   * @brief close the lib60870 connection, the blocking part of disconnect()
   * @param awaitingReconnect true if disconnect() interrupted a queued
   * reconnect, then the state becomes CLOSED once the close returned
   */
  void closeLink(bool awaitingReconnect);

  /// @brief token of the initialization task claimed by setMuted(), 0 if no
  /// initialization is pending
  /// @details a peer may repeat STARTDT_CON as often as it wants: only the
  /// caller that flips this value from 0 to a token schedules a task, so a
  /// frame flood cannot queue one initialization per frame (SECURITY.md M13)
  std::atomic<std::uint_fast64_t> initClaim{0};

  /// @brief source of unique claim tokens for initClaim
  std::atomic_uint_fast64_t initClaimSequence{0};

  /// @brief timestamp of last successfully connection opening
  std::atomic<std::chrono::system_clock::time_point> connectedAt{};

  /// @brief timestamp of last disconnect
  std::atomic<std::chrono::system_clock::time_point> disconnectedAt{};

  /// @brief MUTEX Lock to wait for command response
  mutable Module::GilAwareMutex expectedResponseMap_mutex{
      "Connection::expectedResponseMap_mutex"};

  /// @brief awaited command responses (must be access with
  /// expectedResponseMap_mutex)
  std::map<std::string, CommandProcessState> expectedResponseMap{};

  /// @brief count expected occurrences of command responses (must be access
  /// with expectedResponseMap_mutex)
  std::map<std::string, std::uint_fast16_t> expectedResponseMapCount{};

  /// @brief terminations still expected before a command with several
  /// answering stations succeeds (global interrogation, V3 plan D2)
  std::map<std::string, std::size_t> expectedTerminations{};

  /// @brief Condition to wait for successfully command confirmation and success
  /// information or timeout
  std::condition_variable_any response_wait{};

  /// @brief vector of stations accessible via this connection
  Object::StationVector stations{};

  /// @brief access mutex to lock station vector access
  mutable Module::GilAwareMutex stations_mutex{"Connection::stations_mutex"};

  /// @brief sequence counter number
  std::atomic_uint_fast64_t testSequenceCounter{0};

  /// @brief instance weak pointer list for safe static callbacks
  static std::unordered_map<void *, std::weak_ptr<Connection>> instanceMap;

  /// @brief mutex to lock instanceMap read/write access
  static std::mutex instanceMapMutex;

  /// @brief python callback function pointer
  Module::Callback<void> py_onReceiveRaw{
      "Connection.on_receive_raw",
      "(connection: c104.Connection, data: bytes) -> None"};

  /// @brief python callback function pointer
  Module::Callback<bool> py_onReceiveAsdu{
      "Connection.on_receive_asdu",
      "(connection: c104.Connection, asdu: bytes) -> bool"};

  /// @brief python callback function pointer
  Module::Callback<void> py_onSendRaw{
      "Connection.on_send_raw",
      "(connection: c104.Connection, data: bytes) -> None"};

  /// @brief python callback function pointer
  Module::Callback<void> py_onFileDirectory{
      "Connection.on_file_directory",
      "(connection: c104.Connection, station: c104.Station, entries: "
      "tuple[c104.FileInfo, ...]) -> None"};

  /// @brief python callback function pointer
  Module::Callback<void> py_onUnexpectedMessage{
      "Connection.on_unexpected_message",
      "(connection: c104.Connection, message: c104.IncomingMessage, cause: "
      "c104.Umc) "
      "-> None"};

  /// @brief python callback function pointer
  Module::Callback<void> py_onStateChange{
      "Connection.on_state_change",
      "(connection: c104.Connection, state: c104.ConnectionState) -> None"};

  /**
   * @brief update the connection state and trigger the on state change callback
   * handler
   */
  void setState(ConnectionState connectionState);

  /**
   * @brief change the state only if it still is the expected one, and notify
   * @return if the state was changed
   */
  bool transition(ConnectionState expected, ConnectionState desired);

  /**
   * @brief emit the state change callback and diagnostic for a transition that
   * was already published to `state` by the caller
   * @details the callback task holds a notification limiter token, so a peer
   * that drives transitions faster than the callback runs gets its excess
   * notifications dropped instead of growing the client task queue. A dropped
   * notification only loses the callback: the state transition itself is
   * already published when this is called
   * @param prev state the caller replaced
   * @param connectionState state the caller published
   */
  void notifyStateChange(ConnectionState prev, ConnectionState connectionState);

  /**
   * @brief claim the right to schedule the connection initialization
   * @param claim receives the unique token of the claim on success
   * @return true if this caller flipped the guard from free to claimed and is
   * therefore the only one allowed to schedule a task
   */
  bool beginInit(std::uint_fast64_t &claim);

  /**
   * @brief release an initialization claim
   * @param claim token returned by beginInit(); a claim taken over by a newer
   * opening leaves the guard untouched
   */
  void endInit(std::uint_fast64_t claim);

  /**
   * @brief drop any initialization claim, used when the connection closes
   * @details the queued task may have been dropped by a stopped client thread,
   * so the closing side has to reset the guard instead of waiting for the task
   */
  void cancelInit();

  /**
   * @brief execute a queued connection initialization
   * @details returns without touching the state if the claim was cancelled or
   * overtaken by a newer opening while the task waited in the queue. The claim
   * is released on every exit path and a still muted connection of this
   * generation is unmuted afterwards even if a step failed
   * @param claim token returned by beginInit() when the task was scheduled
   * @param procedure initialization procedure to run
   * @param reinit a re-initialization of a started connection (DEC-12): the
   * state is left untouched, a mute set meanwhile by the user stays
   */
  void runInit(std::uint_fast64_t claim, ConnectionInit procedure,
               bool reinit = false);

public:
  /**
   * @brief Returns a string representation of the Connection object, including
   * its state, IP address, port, number of stations, and memory address.
   *
   * @return A formatted string describing the current state of the Connection.
   */
  std::string toString() const {
    size_t len = 0;
    {
      std::scoped_lock<Module::GilAwareMutex> const lock(stations_mutex);
      len = stations.size();
    }
    std::ostringstream oss;
    oss << "<104.Connection ip=" << ip << ", port=" << std::to_string(port)
        << ", state=" << ConnectionState_toString(state)
        << ", #stations=" << std::to_string(len) << " at " << std::hex
        << std::showbase << reinterpret_cast<std::uintptr_t>(this) << ">";
    return oss.str();
  };
};

/**
 * @brief vector definition of Connection objects
 */
typedef std::vector<std::shared_ptr<Connection>> ConnectionVector;

} // namespace Remote

#endif // C104_REMOTE_CONNECTION_H
