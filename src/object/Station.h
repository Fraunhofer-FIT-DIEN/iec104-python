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
 * @file Station.h
 * @brief 60870-5-104 station
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#ifndef C104_OBJECT_STATION_H
#define C104_OBJECT_STATION_H

#include "DataPoint.h"
#include "module/GilAwareMutex.h"
#include "object/DateTime.h"
#include "types.h"

#include <map>
#include <set>
#include <vector>

namespace Object {

class Station : public std::enable_shared_from_this<Station> {
public:
  // noncopyable
  Station(const Station &) = delete;
  Station &operator=(const Station &) = delete;

  /**
   * @brief Creates a new Station instance with the specified parameters.
   *
   * This static method creates a Station object with the provided common
   * address and optional server or remote connection references. The
   * constructor is private, so this method must be used to instantiate a
   * Station.
   *
   * @param st_commonAddress The unique common address of the station.
   * @param st_server A shared pointer to the owning server, if applicable.
   * Default is nullptr.
   * @param st_connection A shared pointer to the remote connection, if
   * applicable. Default is nullptr.
   * @return A shared pointer to the newly created Station instance.
   */
  [[nodiscard]] static std::shared_ptr<Station>
  create(std::uint_fast16_t st_commonAddress,
         std::shared_ptr<Server> st_server = nullptr,
         std::shared_ptr<Remote::Connection> st_connection = nullptr) {
    // Not using std::make_shared because the constructor is private.
    return std::shared_ptr<Station>(new Station(
        st_commonAddress, std::move(st_server), std::move(st_connection)));
  }

  /**
   * @brief Remove station and cleanup all related DataPoints
   */
  ~Station();

  // @todo import/export station with DataPoints to string

private:
  /// @brief tick rate of the owning server or client
  /// @throws std::runtime_error if the owner no longer exists
  std::uint_fast16_t ownerTickRate_ms();

  explicit Station(std::uint_fast16_t st_commonAddress,
                   std::shared_ptr<Server> st_server,
                   std::shared_ptr<Remote::Connection> st_connection);

  /// @brief unique common address of this station
  const std::uint_fast16_t commonAddress{0};

  /// @brief server object reference (only local station)
  std::weak_ptr<Server> server;

  /// @brief remote connection object reference (only remote station)
  std::weak_ptr<Remote::Connection> connection;

  /// @brief guards server and connection, which are reset by detach() while
  /// other threads read them
  mutable std::mutex parent_mutex;

  /// @brief child DataPoint objects (owned by this Station)
  DataPointVector points{};

  /// @brief mutex to lock member read/write access
  mutable Module::GilAwareMutex points_mutex{"Station::points_mutex"};

  /// @brief lookup hashmap {IOA, child DataPoint} for O(1) getPoint(); kept in
  /// sync with `points` under points_mutex (IOA 0 is a regular key)
  std::unordered_map<std::uint_fast32_t, std::shared_ptr<DataPoint>>
      pointIoaMap{};

  /// @brief members of interrogation groups 1..16 (V3 plan DEC-8), guarded
  /// by groups_mutex
  std::map<std::uint8_t, std::set<std::uint_fast32_t>> interrogationGroups{};

  /// @brief members of counter interrogation groups 1..4, guarded by
  /// groups_mutex
  std::map<std::uint8_t, std::set<std::uint_fast32_t>> counterGroups{};

  /// @brief guards interrogationGroups and counterGroups. Lock order:
  /// points_mutex before groups_mutex; never held while calling out
  mutable std::mutex groups_mutex;

  /// @brief time settings (V3 plan DEC-5), guarded by time_mutex
  StationTime timeSettings{};

  /// @brief clock synchronization supervision interval (B5), guarded by
  /// time_mutex; empty = no supervision
  std::optional<std::chrono::microseconds> clockSyncTimeout{};

  /// @brief last accepted clock synchronization, guarded by time_mutex
  std::optional<std::chrono::steady_clock::time_point> lastClockSync{};

  /// @brief guards timeSettings, never held while calling out
  mutable std::mutex time_mutex;

  /// @brief background scan interval (E4), 0 = off
  std::atomic<std::uint_fast32_t> backgroundScan_ms{0};

  /// @brief next background scan, guarded by time_mutex
  std::chrono::steady_clock::time_point nextBackgroundScan{};

  /// @brief synchronized state, time_mutex must be held
  bool isClockSynchronizedLocked() const;

public:
  /**
   * @brief getter for commonAddress
   * @return unique common address of this station
   */
  std::uint_fast16_t getCommonAddress() const;

  /**
   * @brief getter for server
   * @return shared pointer to the owning server instance, optional
   */
  std::shared_ptr<Server> getServer();

  /**
   * @brief getter for connection
   * @return shared pointer to the owning connection instance, optional
   */
  std::shared_ptr<Remote::Connection> getConnection();

  /// @brief snapshot of the time settings used to encode and decode time tags
  StationTime getTimeSettings() const;

  /// @brief offset of the station's wall clock from UTC, without summer time
  std::chrono::seconds getTimeZoneOffset() const;

  /// @throws std::invalid_argument if offset is outside +-86400 seconds
  void setTimeZoneOffset(std::chrono::seconds offset);

  bool isDaylightSavingTime() const;
  void setDaylightSavingTime(bool value);

  bool isAutoTimeSubstituted() const;
  void setAutoTimeSubstituted(bool value);

  bool isTimeDayOfWeek() const;
  void setTimeDayOfWeek(bool value);

  /// @brief background scan interval in ms, 0 = off (101 7.4.13, E4)
  std::uint_fast32_t getBackgroundScanInterval_ms() const;

  /// @throws std::invalid_argument for client-sided stations
  void setBackgroundScanInterval_ms(std::uint_fast32_t interval_ms);

  /**
   * @brief test if the background scan is due and start the next interval
   * @param now current time of the server's periodic task
   * @return true if the station has to send its background scan now
   */
  bool takeBackgroundScan(std::chrono::steady_clock::time_point now);

  bool isTimeSummerBit() const;
  void setTimeSummerBit(bool value);

  /**
   * @brief clock synchronization supervision interval (IEC 60870-5-104 7.6)
   * @return empty if not supervised
   */
  std::optional<std::chrono::microseconds> getClockSyncTimeout() const;

  /**
   * @brief supervise clock synchronization: while no clock synchronization
   * was accepted since the server started, or the last one is older than
   * timeout, every outgoing time tag of this station is flagged invalid
   * @param timeout interval, empty disables the supervision
   * @throws std::invalid_argument if timeout is not positive or the station
   * is not a local (server) station
   */
  void setClockSyncTimeout(std::optional<std::chrono::microseconds> timeout);

  /**
   * @brief a clock synchronization was accepted and, if supervised, the
   * timeout has not elapsed since
   */
  bool isClockSynchronized() const;

  /// @brief record an accepted clock synchronization (server only)
  void markClockSynchronized();

  /// @brief forget the last clock synchronization (server start)
  void resetClockSynchronization();

  /**
   * @brief Test if DataPoints exists at this NetworkStation
   * @return information on availability of child DataPoint objects
   */
  bool hasPoints() const;

  /**
   * @brief Get a list of all DataPoints
   * @return vector with object pointer
   */
  DataPointVector getPoints() const;

  /**
   * @brief Get a DataPoint that exists at this NetworkStation and is identified
   * via information object address (0..MAX_INFORMATION_OBJECT_ADDRESS)
   * @return Pointer to DataPoint or nullptr
   */
  std::shared_ptr<DataPoint>
  getPoint(std::uint_fast32_t informationObjectAddress);

  /**
   * @brief Add a DataPoint to this Station
   * @param informationObjectAddress information object address
   * @param type iec60870-5-104 information type
   * @param reportInterval_ms auto reporting interval
   * @param relatedInformationObjectAddress related information object address,
   * if any
   * @param relatedInformationObjectAutoReturn auto transmit related point on
   * command
   * @param commandMode command transmission mode (direct or select-and-execute)
   * @throws std::invalid_argument if type is invalid
   * @throws std::runtime_error if the station's server or client no longer
   * exists
   */
  std::shared_ptr<DataPoint>
  addPoint(std::uint_fast32_t informationObjectAddress, IEC60870_5_TypeID type,
           std::uint_fast16_t reportInterval_ms = 0,
           std::optional<std::uint_fast32_t> relatedInformationObjectAddress =
               std::nullopt,
           bool relatedInformationObjectAutoReturn = false,
           CommandTransmissionMode commandMode = DIRECT_COMMAND);

  /**
   * @brief Add a DataPoint defined by an information to this Station
   * @param informationObjectAddress information object address
   * @param info initial information, the point stores a private copy; its
   * class defines the point (V3 plan DEC-6)
   * @param timestamped send with time tag by default, std::nullopt derives it
   * from info (DEC-7)
   * @param reportInterval_ms auto reporting interval
   * @param relatedInformationObjectAddress related information object address,
   * if any
   * @param relatedInformationObjectAutoReturn auto transmit related point on
   * command
   * @param commandMode command transmission mode (direct or select-and-execute)
   * @return the point, nullptr if the address is already in use
   * @throws std::invalid_argument if info or an option is invalid
   * @throws std::runtime_error if the station's server or client no longer
   * exists
   */
  std::shared_ptr<DataPoint>
  addPoint(std::uint_fast32_t informationObjectAddress,
           std::shared_ptr<Information> info,
           std::optional<bool> timestamped = std::nullopt,
           std::uint_fast16_t reportInterval_ms = 0,
           std::optional<std::uint_fast32_t> relatedInformationObjectAddress =
               std::nullopt,
           bool relatedInformationObjectAutoReturn = false,
           CommandTransmissionMode commandMode = DIRECT_COMMAND);

  /**
   * @brief add a magic point: a point whose information class, and with it
   * its type, is not fixed (V3 plan phase I), see DataPoint::createMagic()
   * @return the new point, nullptr if the address is already in use
   * @throws std::invalid_argument if the address is invalid
   * @throws std::runtime_error if the station's server or client no longer
   * exists
   */
  std::shared_ptr<DataPoint>
  addMagicPoint(std::uint_fast32_t informationObjectAddress);

  /**
   * @brief Removes an existing DataPoint from this Station.
   * @param informationObjectAddress The address of the information object to be
   * removed.
   * @return True if the DataPoint was successfully found and removed, otherwise
   * false.
   */
  bool removePoint(std::uint_fast32_t informationObjectAddress);

  /**
   * @brief set the group memberships of a point of this station (DEC-8)
   * @details monitoring states and measured values: interrogation groups
   * 1..16, counters: counter interrogation groups 1..4; replaces previous
   * memberships, duplicates are ignored
   * @throws std::invalid_argument for a client station, a point of another
   * station, a point type without groups or a group out of range
   */
  void setPointGroups(const std::shared_ptr<DataPoint> &point,
                      const std::vector<int> &groups);

  /**
   * @brief group memberships of a point, ascending
   */
  std::vector<std::uint8_t>
  getPointGroups(std::uint_fast32_t informationObjectAddress) const;

  /**
   * @brief members of an interrogation group (1..16) or counter
   * interrogation group (1..4), ascending by information object address
   * @throws std::invalid_argument if the group is out of range
   */
  DataPointVector getGroup(int group, bool counter = false) const;

  /**
   * @brief test if this station belongs to a server instance and not a
   * connection (client)
   * @return if it has a server
   */
  bool isLocal();

  /**
   * @brief Sends the end of initialization signal with the specified cause.
   * @param cause The reason for the initialization end, as defined in
   * CS101_CauseOfInitialization.
   * @throws std::runtime_error if the station is not a server.
   */
  void sendEndOfInitialization(CS101_CauseOfInitialization cause);

  /**
   * @brief Remove reference to station, do not call this method, this is called
   * by Station::removePoint
   */
  void detach();

  /**
   * @brief Generates a string representation of the Station object.
   *
   * This method provides a detailed description of the Station object,
   * including its common address, the number of data points, and its memory
   * address.
   *
   * @return A string representing the Station object.
   */
  std::string toString() const {
    size_t len = 0;
    {
      std::scoped_lock<Module::GilAwareMutex> const lock(points_mutex);
      len = points.size();
    }
    std::ostringstream oss;
    oss << "<104.Station common_address=" << std::to_string(commonAddress)
        << ", #points=" << std::to_string(len) << " at " << std::hex
        << std::showbase << reinterpret_cast<std::uintptr_t>(this) << ">";
    return oss.str();
  };
};

/**
 * @brief vector definition of Station objects
 */
typedef std::vector<std::shared_ptr<Station>> StationVector;
} // namespace Object

#endif // C104_OBJECT_STATION_H
