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
 * @file Station.cpp
 * @brief 60870-5-104 station
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "object/Station.h"
#include "Client.h"
#include "Server.h"
#include "remote/Connection.h"
#include "transformer/Type.h"

using namespace Object;

Station::Station(std::uint_fast16_t st_commonAddress,
                 std::shared_ptr<Server> st_server,
                 std::shared_ptr<Remote::Connection> st_connection)
    : commonAddress(st_commonAddress), server(st_server),
      connection(st_connection) {
  DEBUG_PRINT(Debug::Station, "Created");
}

Station::~Station() {
  {
    std::scoped_lock<Module::GilAwareMutex> const lock(points_mutex);
    pointIoaMap.clear();
    points.clear();
  }
  DEBUG_PRINT(Debug::Station, "Removed");
}

std::uint_fast16_t Station::getCommonAddress() const { return commonAddress; }

StationTime Station::getTimeSettings() const {
  std::lock_guard<std::mutex> const lock(time_mutex);
  auto settings = timeSettings;
  settings.forceInvalid =
      clockSyncTimeout.has_value() && !isClockSynchronizedLocked();
  return settings;
}

bool Station::isClockSynchronizedLocked() const {
  if (!lastClockSync.has_value()) {
    return false;
  }
  if (!clockSyncTimeout.has_value()) {
    return true;
  }
  return std::chrono::steady_clock::now() - lastClockSync.value() <
         clockSyncTimeout.value();
}

std::optional<std::chrono::microseconds> Station::getClockSyncTimeout() const {
  std::lock_guard<std::mutex> const lock(time_mutex);
  return clockSyncTimeout;
}

void Station::setClockSyncTimeout(
    const std::optional<std::chrono::microseconds> timeout) {
  if (timeout.has_value() && timeout.value() <= std::chrono::microseconds(0)) {
    throw std::invalid_argument("Clock sync timeout must be positive");
  }
  if (timeout.has_value() && !isLocal()) {
    throw std::invalid_argument(
        "Clock sync supervision is only available on server stations");
  }
  std::lock_guard<std::mutex> const lock(time_mutex);
  clockSyncTimeout = timeout;
}

bool Station::isClockSynchronized() const {
  std::lock_guard<std::mutex> const lock(time_mutex);
  return isClockSynchronizedLocked();
}

void Station::markClockSynchronized() {
  std::lock_guard<std::mutex> const lock(time_mutex);
  lastClockSync = std::chrono::steady_clock::now();
}

void Station::resetClockSynchronization() {
  std::lock_guard<std::mutex> const lock(time_mutex);
  lastClockSync.reset();
}

std::chrono::seconds Station::getTimeZoneOffset() const {
  std::lock_guard<std::mutex> const lock(time_mutex);
  return timeSettings.offset;
}

void Station::setTimeZoneOffset(const std::chrono::seconds offset) {
  DateTime::assertTimeZoneOffset(offset);
  std::lock_guard<std::mutex> const lock(time_mutex);
  timeSettings.offset = offset;
}

bool Station::isDaylightSavingTime() const {
  std::lock_guard<std::mutex> const lock(time_mutex);
  return timeSettings.daylightSavingTime;
}

void Station::setDaylightSavingTime(const bool value) {
  std::lock_guard<std::mutex> const lock(time_mutex);
  timeSettings.daylightSavingTime = value;
}

bool Station::isAutoTimeSubstituted() const {
  std::lock_guard<std::mutex> const lock(time_mutex);
  return timeSettings.autoSubstituted;
}

void Station::setAutoTimeSubstituted(const bool value) {
  std::lock_guard<std::mutex> const lock(time_mutex);
  timeSettings.autoSubstituted = value;
}

std::uint_fast32_t Station::getBackgroundScanInterval_ms() const {
  return backgroundScan_ms.load();
}

void Station::setBackgroundScanInterval_ms(
    const std::uint_fast32_t interval_ms) {
  if (!isLocal()) {
    throw std::invalid_argument("background_scan_ms is only available for "
                                "server-sided stations");
  }
  {
    std::lock_guard<std::mutex> const lock(time_mutex);
    nextBackgroundScan = std::chrono::steady_clock::now() +
                         std::chrono::milliseconds(interval_ms);
  }
  backgroundScan_ms.store(interval_ms);
}

bool Station::takeBackgroundScan(
    const std::chrono::steady_clock::time_point now) {
  const auto interval = backgroundScan_ms.load();
  if (interval == 0) {
    return false;
  }
  std::lock_guard<std::mutex> const lock(time_mutex);
  if (now < nextBackgroundScan) {
    return false;
  }
  nextBackgroundScan = now + std::chrono::milliseconds(interval);
  return true;
}

bool Station::isTimeDayOfWeek() const {
  std::lock_guard<std::mutex> const lock(time_mutex);
  return timeSettings.dayOfWeek;
}

void Station::setTimeDayOfWeek(const bool value) {
  std::lock_guard<std::mutex> const lock(time_mutex);
  timeSettings.dayOfWeek = value;
}

bool Station::isTimeSummerBit() const {
  std::lock_guard<std::mutex> const lock(time_mutex);
  return timeSettings.summerBit;
}

void Station::setTimeSummerBit(const bool value) {
  std::lock_guard<std::mutex> const lock(time_mutex);
  timeSettings.summerBit = value;
}

std::shared_ptr<Server> Station::getServer() {
  std::lock_guard<std::mutex> const lock(parent_mutex);
  return server.lock();
}

std::shared_ptr<Remote::Connection> Station::getConnection() {
  std::lock_guard<std::mutex> const lock(parent_mutex);
  return connection.lock();
}

bool Station::hasPoints() const {
  std::scoped_lock<Module::GilAwareMutex> const lock(points_mutex);

  return !points.empty();
}

DataPointVector Station::getPoints() const {
  std::scoped_lock<Module::GilAwareMutex> const lock(points_mutex);

  return points;
}

std::shared_ptr<DataPoint>
Station::getPoint(const std::uint_fast32_t informationObjectAddress) {
  // IOA 0 is a valid address (DataPoint accepts 0..MAX_IOA)
  std::scoped_lock<Module::GilAwareMutex> const lock(points_mutex);
  auto const it = pointIoaMap.find(informationObjectAddress);
  if (it == pointIoaMap.end()) {
    return {nullptr};
  }
  return it->second;
}

std::shared_ptr<DataPoint> Station::addPoint(
    const std::uint_fast32_t informationObjectAddress,
    const IEC60870_5_TypeID type, const std::uint_fast16_t reportInterval_ms,
    const std::optional<std::uint_fast32_t> relatedInformationObjectAddress,
    const bool relatedInformationObjectAutoReturn,
    const CommandTransmissionMode commandMode) {
  // fromType refuses a type without information class
  // DEC-6: equals the information of that type, timestamped if the type
  // carries a time tag
  return addPoint(informationObjectAddress, Transformer::fromType(type),
                  Transformer::hasTimeTag(type), reportInterval_ms,
                  relatedInformationObjectAddress,
                  relatedInformationObjectAutoReturn, commandMode);
}

std::shared_ptr<DataPoint> Station::addPoint(
    const std::uint_fast32_t informationObjectAddress,
    std::shared_ptr<Information> info, const std::optional<bool> timestamped,
    const std::uint_fast16_t reportInterval_ms,
    const std::optional<std::uint_fast32_t> relatedInformationObjectAddress,
    const bool relatedInformationObjectAutoReturn,
    const CommandTransmissionMode commandMode) {
  if (!info) {
    throw std::invalid_argument("Information must not be None");
  }
  const auto tickRate_ms = ownerTickRate_ms();

  // dedup and insert under the same lock, so two threads adding the same IOA
  // concurrently cannot both succeed
  std::scoped_lock<Module::GilAwareMutex> const lock(points_mutex);
  if (pointIoaMap.count(informationObjectAddress) > 0) {
    return {nullptr};
  }

  DEBUG_PRINT(Debug::Station, "add_point] " + info->name() + " | IOA " +
                                  std::to_string(informationObjectAddress));

  auto point = DataPoint::create(
      informationObjectAddress, std::move(info), timestamped,
      shared_from_this(), reportInterval_ms, relatedInformationObjectAddress,
      relatedInformationObjectAutoReturn, commandMode, tickRate_ms);

  points.push_back(point);
  pointIoaMap.emplace(informationObjectAddress, point);
  return point;
}

std::uint_fast16_t Station::ownerTickRate_ms() {
  // forward tickRate_ms
  uint_fast16_t tickRate_ms = 0;
  if (auto sv = getServer()) {
    tickRate_ms = sv->getTickRate_ms();
  } else if (auto co = getConnection()) {
    if (auto cl = co->getClient()) {
      tickRate_ms = cl->getTickRate_ms();
    }
  }
  // Server and Client enforce tickRate_ms >= 50, so 0 means the owner is gone.
  // Reject here, so a DataPoint always has a valid tick rate (report interval
  // and timer checks divide by it).
  if (tickRate_ms == 0) {
    throw std::runtime_error("Cannot add a point to a station whose server or "
                             "client no longer exists");
  }
  return tickRate_ms;
}

std::shared_ptr<DataPoint>
Station::addMagicPoint(const std::uint_fast32_t informationObjectAddress) {
  const auto tickRate_ms = ownerTickRate_ms();

  std::scoped_lock<Module::GilAwareMutex> const lock(points_mutex);
  if (pointIoaMap.count(informationObjectAddress) > 0) {
    return {nullptr};
  }

  DEBUG_PRINT(Debug::Station, "add_magic_point] IOA " +
                                  std::to_string(informationObjectAddress));

  auto point = DataPoint::createMagic(informationObjectAddress,
                                      shared_from_this(), tickRate_ms);

  points.push_back(point);
  pointIoaMap.emplace(informationObjectAddress, point);
  return point;
}

bool Station::removePoint(const std::uint_fast32_t informationObjectAddress) {
  // declared before the lock: the last reference to the point may be dropped
  // here, and its callbacks release python objects, whose finalizers may call
  // back into this station; that must not happen under points_mutex
  std::shared_ptr<DataPoint> point;
  std::scoped_lock<Module::GilAwareMutex> const lock(points_mutex);

  DEBUG_PRINT(Debug::Station,
              "remove_point] IOA " + std::to_string(informationObjectAddress));

  auto const it = pointIoaMap.find(informationObjectAddress);
  if (it == pointIoaMap.end()) {
    return false;
  }

  point = it->second;
  pointIoaMap.erase(it);
  points.erase(std::remove(points.begin(), points.end(), point), points.end());
  {
    // lock order: points_mutex (held) before groups_mutex
    std::lock_guard<std::mutex> const groups_lock(groups_mutex);
    for (auto *groups : {&interrogationGroups, &counterGroups}) {
      for (auto &group : *groups) {
        group.second.erase(informationObjectAddress);
      }
    }
  }
  point->detach();

  return true;
}

bool Station::isLocal() {
  std::lock_guard<std::mutex> const lock(parent_mutex);
  return !server.expired();
}

void Station::sendEndOfInitialization(const CS101_CauseOfInitialization cause) {
  if (auto sv = getServer()) {
    return sv->sendEndOfInitialization(commonAddress, cause);
  }

  throw std::runtime_error(
      "Cannot send end of initialization: not a server station");
}

void Station::detach() {
  std::lock_guard<std::mutex> const lock(parent_mutex);
  server.reset();
  connection.reset();
}

void Station::setPointGroups(const std::shared_ptr<DataPoint> &point,
                             const std::vector<int> &groups) {
  if (!isLocal()) {
    throw std::invalid_argument("Groups are only available for server-sided "
                                "points");
  }
  if (!point) {
    throw std::invalid_argument("Point must not be None");
  }
  const auto category = point->getInfo()->getCategory();
  const bool counter = category == InfoCategory::MONITORING_COUNTER;
  // parameters of measured values are reported by group interrogation too
  if (!counter && category != InfoCategory::MONITORING_STATUS &&
      category != InfoCategory::PARAMETER) {
    throw std::invalid_argument(
        "Groups are only available for monitoring states, measured values, "
        "counters and parameters, but not for " +
        point->getInfo()->name());
  }
  const int maximum = counter ? 4 : 16;
  std::set<std::uint8_t> wanted;
  for (const int group : groups) {
    if (group < 1 || group > maximum) {
      throw std::invalid_argument(
          std::string(counter ? "Counter interrogation" : "Interrogation") +
          " group " + std::to_string(group) + " is out of range 1.." +
          std::to_string(maximum));
    }
    wanted.insert(static_cast<std::uint8_t>(group));
  }

  const auto ioa = point->getInformationObjectAddress();
  // lock order: points_mutex before groups_mutex
  std::scoped_lock<Module::GilAwareMutex> const lock(points_mutex);
  auto const it = pointIoaMap.find(ioa);
  if (it == pointIoaMap.end() || it->second != point) {
    throw std::invalid_argument("Point does not belong to this station");
  }
  std::lock_guard<std::mutex> const groups_lock(groups_mutex);
  auto &target = counter ? counterGroups : interrogationGroups;
  for (auto &group : target) {
    group.second.erase(ioa);
  }
  for (const auto group : wanted) {
    target[group].insert(ioa);
  }
}

std::vector<std::uint8_t> Station::getPointGroups(
    const std::uint_fast32_t informationObjectAddress) const {
  std::vector<std::uint8_t> result;
  std::lock_guard<std::mutex> const groups_lock(groups_mutex);
  for (const auto *groups : {&interrogationGroups, &counterGroups}) {
    for (const auto &group : *groups) {
      if (group.second.count(informationObjectAddress) > 0) {
        result.push_back(group.first);
      }
    }
  }
  // a point is either a counter or not: one of the maps is empty for it
  return result;
}

DataPointVector Station::getGroup(const int group, const bool counter) const {
  const int maximum = counter ? 4 : 16;
  if (group < 1 || group > maximum) {
    throw std::invalid_argument(
        std::string(counter ? "Counter interrogation" : "Interrogation") +
        " group " + std::to_string(group) + " is out of range 1.." +
        std::to_string(maximum));
  }
  DataPointVector result;
  // lock order: points_mutex before groups_mutex
  std::scoped_lock<Module::GilAwareMutex> const lock(points_mutex);
  std::lock_guard<std::mutex> const groups_lock(groups_mutex);
  const auto &source = counter ? counterGroups : interrogationGroups;
  auto const members = source.find(static_cast<std::uint8_t>(group));
  if (members == source.end()) {
    return result;
  }
  for (const auto ioa : members->second) {
    auto const it = pointIoaMap.find(ioa);
    if (it != pointIoaMap.end()) {
      result.push_back(it->second);
    }
  }
  return result;
}
