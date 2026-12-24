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
 * @file DataPoint.cpp
 * @brief 60870-5-104 information object
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "object/DataPoint.h"
#include "Server.h"
#include "module/ScopedGilAcquire.h"
#include "object/Information.h"
#include "object/Station.h"
#include "remote/Connection.h"
#include "remote/message/IncomingMessage.h"
#include "transformer/Type.h"

using namespace Object;

namespace {
/// periodic reports exist for states, measured values and counters, not for
/// protection events; the cause depends on the type (Server, V3 plan C6)
bool isReportable(const Information &info) {
  return info.getCategory() == InfoCategory::MONITORING_COUNTER ||
         info.getCategory() == InfoCategory::MONITORING_STATUS;
}

/// numeric value of a measured value or parameter, if any
std::optional<double> numericValue(const InfoValue &value) {
  if (const auto *n = std::get_if<NormalizedFloat>(&value)) {
    return static_cast<double>(n->get());
  }
  if (const auto *s = std::get_if<LimitedInt16>(&value)) {
    return static_cast<double>(s->get());
  }
  if (const auto *f = std::get_if<float>(&value)) {
    return static_cast<double>(*f);
  }
  if (const auto *i = std::get_if<int32_t>(&value)) {
    return static_cast<double>(*i);
  }
  return std::nullopt;
}

bool isMeasuredValue(const Information &info) {
  return dynamic_cast<const NormalizedInfo *>(&info) ||
         dynamic_cast<const ScaledInfo *>(&info) ||
         dynamic_cast<const ShortInfo *>(&info);
}

/// commands that support select and execute: all except C_BO_*
bool isSelectable(const Information &info) {
  return info.getCategory() == InfoCategory::COMMAND &&
         dynamic_cast<const BinaryCmd *>(&info) == nullptr;
}
} // namespace

std::shared_ptr<DataPoint> DataPoint::create(
    const std::uint_fast32_t dp_ioa, const IEC60870_5_TypeID dp_type,
    std::shared_ptr<Station> dp_station, const std::uint_fast16_t dp_report_ms,
    const std::optional<std::uint_fast32_t> dp_related_ioa,
    const bool dp_related_auto_return,
    const CommandTransmissionMode dp_cmd_mode,
    const std::uint_fast16_t tick_rate_ms) {
  // fromType refuses a type without information class
  return create(dp_ioa, Transformer::fromType(dp_type),
                Transformer::hasTimeTag(dp_type), std::move(dp_station),
                dp_report_ms, dp_related_ioa, dp_related_auto_return,
                dp_cmd_mode, tick_rate_ms);
}

DataPoint::DataPoint(const std::uint_fast32_t dp_ioa,
                     std::shared_ptr<Information> dp_info,
                     const std::optional<bool> dp_timestamped,
                     std::shared_ptr<Station> dp_station,
                     const std::uint_fast16_t dp_report_ms,
                     const std::optional<std::uint_fast32_t> dp_related_ioa,
                     const bool dp_related_auto_return,
                     const CommandTransmissionMode dp_cmd_mode,
                     const std::uint_fast16_t tick_rate_ms)
    : informationObjectAddress(dp_ioa), station(dp_station),
      timerNext(std::chrono::steady_clock::now()),
      relatedInformationObjectAutoReturn(dp_related_auto_return),
      commandMode(dp_cmd_mode), tickRate_ms(tick_rate_ms) {
  if (!dp_info) {
    throw std::invalid_argument("Information must not be None");
  }
  if (dp_info->getCategory() == InfoCategory::GENERIC) {
    throw std::invalid_argument("Information " + dp_info->name() +
                                " cannot define a point");
  }
  // a private, writable copy: points never share state with the caller's
  // object or with each other
  info = dp_info->clone();

  // DEC-7 default: a time tag if the information carries one, or if the
  // class exists with time tag only (protection equipment events)
  const bool ts = dp_timestamped.value_or(info->getRecordedAt().has_value() ||
                                          !Transformer::hasForm(*info, false));
  // throws if the class has no such form, e.g. M_PS_NA_1 with time tag
  (void)Transformer::asType(*info, ts);
  timestamped.store(ts);
  normalizeTimeTag(*info, ts);

  is_server = dp_station && dp_station->isLocal();

  // unsigned is always >= 0
  if (MAX_INFORMATION_OBJECT_ADDRESS < dp_ioa) {
    throw std::invalid_argument("Invalid information object address " +
                                std::to_string(dp_ioa));
  }

  lastSentAt = std::chrono::steady_clock::now();
  setReportInterval_ms(dp_report_ms);

  if (dp_related_ioa.has_value()) {
    if (MAX_INFORMATION_OBJECT_ADDRESS < dp_related_ioa) {
      throw std::invalid_argument(
          "Invalid related information object address " +
          std::to_string(dp_related_ioa.value()));
    }
    relatedInformationObjectAddress = dp_related_ioa.value();
    if (!is_server) {
      throw std::invalid_argument(
          "Related IO address option is only allowed for server-sided points");
    }
  }
  if (relatedInformationObjectAutoReturn) {
    if (MAX_INFORMATION_OBJECT_ADDRESS < relatedInformationObjectAddress) {
      throw std::invalid_argument("Related IO auto return option cannot be "
                                  "used without the related IO address option");
    }
    if (info->getCategory() != InfoCategory::COMMAND) {
      throw std::invalid_argument("Related IO auto return option is only "
                                  "allowed for control types, but not for " +
                                  info->name());
    }
  }

  DEBUG_PRINT(Debug::Point, "Created");
}

DataPoint::DataPoint(const std::uint_fast32_t dp_ioa,
                     std::shared_ptr<Station> dp_station,
                     const std::uint_fast16_t tick_rate_ms)
    : magic(true), informationObjectAddress(dp_ioa), station(dp_station),
      timerNext(std::chrono::steady_clock::now()), tickRate_ms(tick_rate_ms) {
  // no information yet: a plain Information (category GENERIC) stands in,
  // so getInfo() never returns null; hasInfo() tells the difference
  info = std::make_shared<Information>();
  is_server = dp_station && dp_station->isLocal();

  if (MAX_INFORMATION_OBJECT_ADDRESS < dp_ioa) {
    throw std::invalid_argument("Invalid information object address " +
                                std::to_string(dp_ioa));
  }

  // DEC-I7: no interrogation, no periodic transmission
  interrogationEnabled.store(false);
  lastSentAt = std::chrono::steady_clock::now();
  reportInterval_ms.store(0);

  DEBUG_PRINT(Debug::Point, "Created magic");
}

DataPoint::~DataPoint() { DEBUG_PRINT(Debug::Point, "Removed"); }

void DataPoint::refuseMagic(const char *option) const {
  if (magic) {
    throw std::invalid_argument(std::string(option) +
                                " is not available for a magic point");
  }
}

bool DataPoint::hasInfo() const {
  return !magic || getInfo()->getCategory() != InfoCategory::GENERIC;
}

bool DataPoint::matchesType(const IEC60870_5_TypeID type,
                            const bool ignoreTimeTag) const {
  IEC60870_5_TypeID own;
  try {
    own = getType();
  } catch (const std::invalid_argument &) {
    return false;
  }
  return ignoreTimeTag ? Transformer::withoutTimeTag(own) ==
                             Transformer::withoutTimeTag(type)
                       : own == type;
}

std::shared_ptr<Station> DataPoint::getStation() {
  std::lock_guard<std::mutex> const lock(station_mutex);
  return station.lock();
}

std::uint_fast32_t DataPoint::getInformationObjectAddress() const {
  return informationObjectAddress;
}

std::optional<std::uint_fast32_t>
DataPoint::getRelatedInformationObjectAddress() const {
  std::uint_fast32_t ioa = relatedInformationObjectAddress.load();
  if (MAX_INFORMATION_OBJECT_ADDRESS < ioa) {
    return std::nullopt;
  }
  return ioa;
}

void DataPoint::setRelatedInformationObjectAddress(
    const std::optional<std::uint_fast32_t> related_io_address) {
  if (related_io_address.has_value()) {
    refuseMagic("related_io_address");
    if (MAX_INFORMATION_OBJECT_ADDRESS < related_io_address) {
      throw std::invalid_argument(
          "Invalid related information object address " +
          std::to_string(related_io_address.value()));
    }

    if (!is_server) {
      throw std::invalid_argument(
          "Related IO address option is only allowed for server-sided points");
    }
    relatedInformationObjectAddress.store(related_io_address.value());
  } else {
    relatedInformationObjectAddress.store(UNDEFINED_INFORMATION_OBJECT_ADDRESS);
  }
}

bool DataPoint::getRelatedInformationObjectAutoReturn() const {
  return relatedInformationObjectAutoReturn.load();
}

void DataPoint::setRelatedInformationObjectAutoReturn(const bool auto_return) {
  if (auto_return) {
    if (MAX_INFORMATION_OBJECT_ADDRESS <
        relatedInformationObjectAddress.load()) {
      throw std::invalid_argument("Related IO auto return option cannot be "
                                  "used without the related IO address option");
    }
    if (getInfo()->getCategory() != InfoCategory::COMMAND) {
      throw std::invalid_argument("Related IO auto return option is only "
                                  "allowed for control types, but not for " +
                                  getInfo()->name());
    }
  }
  relatedInformationObjectAutoReturn.store(auto_return);
}

CommandTransmissionMode DataPoint::getCommandMode() const {
  return commandMode.load();
}

void DataPoint::setCommandMode(const CommandTransmissionMode mode) {
  if (SELECT_AND_EXECUTE_COMMAND == mode) {
    refuseMagic("command_mode SELECT_AND_EXECUTE");
  }
  if (SELECT_AND_EXECUTE_COMMAND == mode && !isSelectable(*getInfo())) {
    throw std::invalid_argument("Only control points, except for C_BO_* "
                                "support select and execute mode");
  }
  commandMode.store(mode);
}

std::optional<std::uint_fast8_t> DataPoint::getSelectedByOriginatorAddress() {
  if (auto st = getStation()) {
    if (auto server = st->getServer()) {
      return server->getSelector(st->getCommonAddress(),
                                 informationObjectAddress);
    }
  }
  return std::nullopt;
}

IEC60870_5_TypeID DataPoint::getType() const {
  // one lock for class and form: a magic point changes both in setInfo()
  std::lock_guard<std::mutex> const lock(info_mutex);
  return Transformer::asType(*info, timestamped.load());
}

bool DataPoint::isTimestamped() const { return timestamped.load(); }

bool DataPoint::isInterrogationEnabled() const {
  return interrogationEnabled.load();
}

void DataPoint::setInterrogationEnabled(const bool value) {
  if (value) {
    refuseMagic("interrogation_enabled");
  }
  interrogationEnabled.store(value);
}

std::vector<std::uint8_t> DataPoint::getGroups() {
  auto st = getStation();
  if (!st) {
    throw std::invalid_argument("Station reference deleted");
  }
  return st->getPointGroups(informationObjectAddress);
}

void DataPoint::freezeCounter(const bool reset) {
  // info_mutex before the information's state mutex, as in setInfo
  std::lock_guard<std::mutex> const lock(info_mutex);
  auto counter = std::dynamic_pointer_cast<BinaryCounterInfo>(info);
  if (!counter) {
    throw std::invalid_argument("Only counter points can be frozen");
  }
  counter->freeze(reset);
}

void DataPoint::freeze(const bool reset) {
  if (!is_server) {
    throw std::invalid_argument(
        "Only server-sided counter points can be frozen locally");
  }
  freezeCounter(reset);
  if (transmitOnFreeze.load()) {
    // spontaneous, with time tag as selected by timestamped (mode A)
    transmit(CS101_COT_SPONTANEOUS, 0, std::nullopt, true);
  }
}

bool DataPoint::cancelSelection() {
  auto _station = getStation();
  if (!_station) {
    throw std::invalid_argument("Station reference deleted");
  }
  if (_station->isLocal()) {
    throw std::invalid_argument("Cannot cancel a selection as server");
  }
  auto connection = _station->getConnection();
  if (!connection) {
    throw std::invalid_argument("Client connection reference deleted");
  }
  return connection->cancelSelection(shared_from_this());
}

bool DataPoint::isPeriodicTransmission() const {
  if (!is_server) {
    throw std::invalid_argument("periodic_transmission is only available for "
                                "server-sided points");
  }
  return periodicTransmission.load();
}

bool DataPoint::setPeriodicTransmission(const bool enabled,
                                        const bool wait_for_response) {
  refuseMagic("periodic_transmission");
  if (!isReportable(*getInfo())) {
    throw std::invalid_argument(
        "Periodic transmission exists for states, measured values and "
        "counters only, but not for " +
        getInfo()->name());
  }
  if (is_server) {
    periodicTransmission.store(enabled);
    return true;
  }
  auto _station = getStation();
  if (!_station) {
    throw std::invalid_argument("Station reference deleted");
  }
  auto connection = _station->getConnection();
  if (!connection) {
    throw std::invalid_argument("Client connection reference deleted");
  }
  return connection->setPeriodicTransmission(shared_from_this(), enabled,
                                             wait_for_response);
}

bool DataPoint::isTransmitOnFreeze() const { return transmitOnFreeze.load(); }

void DataPoint::setTransmitOnFreeze(const bool value) {
  if (value) {
    refuseMagic("transmit_on_freeze");
  }
  if (!is_server ||
      getInfo()->getCategory() != InfoCategory::MONITORING_COUNTER) {
    throw std::invalid_argument(
        "transmit_on_freeze is only available for server-sided counter points");
  }
  transmitOnFreeze.store(value);
}

void DataPoint::resetCounter() {
  std::lock_guard<std::mutex> const lock(info_mutex);
  auto counter = std::dynamic_pointer_cast<BinaryCounterInfo>(info);
  if (!counter) {
    throw std::invalid_argument("Only counter points can be reset");
  }
  counter->reset();
}

void DataPoint::setGroups(const std::vector<int> &groups) {
  if (!groups.empty()) {
    refuseMagic("groups");
  }
  auto st = getStation();
  if (!st) {
    throw std::invalid_argument("Station reference deleted");
  }
  st->setPointGroups(shared_from_this(), groups);
}

bool DataPoint::isReturnInformation(const Information &target) {
  // COT 11/12 exist for single, double and step position information only
  // (IEC 60870-5-104 clause 9)
  return typeid(target) == typeid(SingleInfo) ||
         typeid(target) == typeid(DoubleInfo) ||
         typeid(target) == typeid(StepInfo);
}

void DataPoint::setTimestamped(const bool value) {
  auto const current = getInfo();
  if (!Transformer::hasForm(*current, value)) {
    // throws with the reason
    (void)Transformer::asType(*current, value);
  }
  timestamped.store(value);
  if (!value) {
    current->setRecordedAt(std::nullopt);
  }
}

std::shared_ptr<Information> DataPoint::getInfo() const {
  std::lock_guard<std::mutex> const lock(info_mutex);
  return info;
}

void DataPoint::makeParameterWritable() {
  std::lock_guard<std::mutex> const lock(info_mutex);
  const auto parameter = std::dynamic_pointer_cast<Parameter>(info);
  if (parameter && parameter->isReadonly()) {
    info = parameter->writableCopy();
  }
}

void DataPoint::normalizeTimeTag(Information &target, const bool timestamped) {
  if (timestamped) {
    if (!target.getRecordedAt().has_value()) {
      target.setRecordedAt(std::chrono::system_clock::now());
    }
  } else if (target.getRecordedAt().has_value()) {
    target.setRecordedAt(std::nullopt);
  }
}

void DataPoint::setInfo(std::shared_ptr<Object::Information> new_info) {
  if (!new_info) {
    throw std::invalid_argument("Information must not be None");
  }
  // store a private copy: the caller's object is never modified by the
  // timestamp normalisation below, and assigning the same object to several
  // points does not make them share mutable state
  new_info = new_info->clone();

  if (magic) {
    // every class that can define a point; the form follows the information
    if (new_info->getCategory() == InfoCategory::GENERIC) {
      throw std::invalid_argument("Information " + new_info->name() +
                                  " cannot define a point");
    }
    const bool ts = new_info->getRecordedAt().has_value() ||
                    !Transformer::hasForm(*new_info, false);
    // throws for a class without type
    (void)Transformer::asType(*new_info, ts);
    normalizeTimeTag(*new_info, ts);
    std::lock_guard<std::mutex> const lock(info_mutex);
    timestamped.store(ts);
    info = std::move(new_info);
    return;
  }

  InfoValue before;
  InfoQuality qualityBefore;
  {
    auto const current = getInfo();
    before = current->getValue();
    qualityBefore = current->getQuality();
    // the class defines the point (DEC-6): exactly the same class, a
    // subclass such as NormalizedValueInfo is another point type
    if (typeid(*new_info) != typeid(*current)) {
      throw std::invalid_argument(
          "Point at IOA " + std::to_string(informationObjectAddress) +
          " requires Information of type " + current->name() + ", but is " +
          new_info->name());
    }
  }
  normalizeTimeTag(*new_info, timestamped.load());

  {
    std::lock_guard<std::mutex> const lock(info_mutex);
    // a counter keeps its frozen reading and pending flags (DEC-9)
    if (auto counter = std::dynamic_pointer_cast<BinaryCounterInfo>(new_info)) {
      if (auto previous = std::dynamic_pointer_cast<BinaryCounterInfo>(info)) {
        counter->adoptFreezeState(*previous);
      }
    }
    info = std::move(new_info);
  }
  reportChange(before, qualityBefore);
}

InfoValue DataPoint::getValue() { return getInfo()->getValue(); }

void DataPoint::setValue(const InfoValue new_value) {
  auto const current = getInfo();
  const auto before = current->getValue();
  const auto qualityBefore = current->getQuality();
  current->setValue(new_value);
  if (timestamped.load()) {
    current->setRecordedAt(std::chrono::system_clock::now());
  }
  reportChange(before, qualityBefore);
}

InfoQuality DataPoint::getQuality() { return getInfo()->getQuality(); }

void DataPoint::setQuality(const InfoQuality new_quality) {
  auto const current = getInfo();
  const auto before = current->getValue();
  const auto qualityBefore = current->getQuality();
  current->setQuality(new_quality);
  if (timestamped.load()) {
    current->setRecordedAt(std::chrono::system_clock::now());
  }
  reportChange(before, qualityBefore);
}

void DataPoint::reportChange(const InfoValue &before,
                             const InfoQuality &qualityBefore) {
  if (!is_server || !spontaneousOnChange.load()) {
    return;
  }
  auto const current = getInfo();
  const auto value = current->getValue();
  const bool qualityChanged = InfoQuality_toString(qualityBefore) !=
                              InfoQuality_toString(current->getQuality());
  const bool valueChanged =
      InfoValue_toString(before) != InfoValue_toString(value);
  if (!qualityChanged && !valueChanged) {
    return;
  }

  auto _station = getStation();
  if (!_station) {
    return;
  }

  // measured values: threshold and limit parameters of E2 decide, compared
  // with the value of the last change-driven transmission (101 7.2.6.24)
  const auto now = numericValue(value);
  if (isMeasuredValue(*current) && now.has_value()) {
    std::optional<double> threshold, low, high;
    for (const auto &candidate : _station->getPoints()) {
      if (candidate->getRelatedInformationObjectAddress() !=
          informationObjectAddress) {
        continue;
      }
      const auto parameter =
          std::dynamic_pointer_cast<Parameter>(candidate->getInfo());
      if (!parameter) {
        continue;
      }
      const auto setting = numericValue(parameter->getValue());
      switch (parameter->getKind()) {
      case CS101_KindOfParameter::THRESHOLD:
        threshold = setting;
        break;
      case CS101_KindOfParameter::LOW_LIMIT:
        low = setting;
        break;
      case CS101_KindOfParameter::HIGH_LIMIT:
        high = setting;
        break;
      default:
        break; // the smoothing factor is not applied
      }
    }
    std::lock_guard<std::mutex> const lock(change_mutex);
    // the first change after enabling compares with the value before it
    if (!changeBaseline.has_value()) {
      changeBaseline = numericValue(before).value_or(*now);
    }
    const double baseline = *changeBaseline;
    bool send = qualityChanged;
    if (!threshold && !low && !high) {
      send = send || valueChanged;
    } else {
      if (threshold && std::abs(*now - baseline) >= std::abs(*threshold)) {
        send = true;
      }
      if (low && ((baseline < *low) != (*now < *low))) {
        send = true;
      }
      if (high && ((baseline > *high) != (*now > *high))) {
        send = true;
      }
    }
    if (!send) {
      return;
    }
    changeBaseline = *now;
  }

  auto server = _station->getServer();
  if (!server) {
    return;
  }
  try {
    server->transmit(shared_from_this(), CS101_COT_SPONTANEOUS);
  } catch (const std::exception &e) {
    DEBUG_PRINT(Debug::Point,
                "report_change] Not sent: " + std::string(e.what()));
  }
}

bool DataPoint::isSpontaneousOnChange() const {
  return spontaneousOnChange.load();
}

void DataPoint::setSpontaneousOnChange(const bool value) {
  if (value) {
    refuseMagic("spontaneous_on_change");
  }
  if (!is_server ||
      getInfo()->getCategory() != InfoCategory::MONITORING_STATUS) {
    throw std::invalid_argument(
        "spontaneous_on_change is only available for server-sided states and "
        "measured values");
  }
  {
    std::lock_guard<std::mutex> const lock(change_mutex);
    changeBaseline.reset();
  }
  spontaneousOnChange.store(value);
}

bool DataPoint::isDoubleTransmission() const {
  return doubleTransmission.load();
}

void DataPoint::setDoubleTransmission(const bool value) {
  if (value) {
    refuseMagic("double_transmission");
  }
  const auto pointInfo = getInfo();
  if (!is_server ||
      pointInfo->getCategory() != InfoCategory::MONITORING_STATUS ||
      !Transformer::hasForm(*pointInfo, false) ||
      !Transformer::hasForm(*pointInfo, true)) {
    throw std::invalid_argument(
        "double_transmission is only available for server-sided single, "
        "double and step position information, bitstrings and measured "
        "values with and without time tag (IEC 60870-5-104 9.6), but not for " +
        pointInfo->name());
  }
  doubleTransmission.store(value);
}

std::optional<std::chrono::system_clock::time_point>
DataPoint::getRecordedAt() const {
  return getInfo()->getRecordedAt();
}

std::chrono::system_clock::time_point DataPoint::getProcessedAt() const {
  return getInfo()->getProcessedAt();
}

void DataPoint::setProcessedAt(
    const std::chrono::system_clock::time_point val) {
  lastSentAt.store(std::chrono::steady_clock::now());
  getInfo()->setProcessedAt(val);
}

std::uint_fast16_t DataPoint::getReportInterval_ms() const {
  return reportInterval_ms.load();
}

void DataPoint::setReportInterval_ms(const std::uint_fast16_t interval_ms) {
  if (interval_ms > 0) {
    refuseMagic("report_ms");
    if (interval_ms < tickRate_ms || interval_ms % tickRate_ms != 0) {
      throw std::range_error("interval_ms (=" + std::to_string(interval_ms) +
                             ") must be a positive integer multiple "
                             "of server/client tickRate_ms (=" +
                             std::to_string(tickRate_ms) + ")");
    }

    // only monitoring points SP,DP,ST,ME,BO + IT
    if (!isReportable(*getInfo())) {
      throw std::invalid_argument(
          "Report interval option is only allowed for "
          "monitoring types (excluding evens), but not for " +
          getInfo()->name());
    }
    if (!is_server) {
      throw std::invalid_argument(
          "Report interval option is only allowed for server-sided points");
    }
  }
  reportInterval_ms.store(interval_ms);
}

std::uint_fast16_t DataPoint::getTimerInterval_ms() const {
  return timerInterval_ms.load();
}

void DataPoint::setOnReceiveCallback(py::object &callable) {
  py_onReceive.reset(callable);
}

CommandResponseState
DataPoint::onReceive(std::shared_ptr<Remote::Message::IncomingMessage> message,
                     const bool store) {
  if (!store) {
    // a test frame the client does not accept: the callback sees it, the
    // point keeps its information (101 7.2.3, E5)
    if (!py_onReceive.is_set()) {
      return RESPONSE_STATE_SUCCESS;
    }
    std::lock_guard<Module::GilAwareMutex> const receive_lock(receive_mutex);
    Module::ScopedGilAcquire const scoped("Point.on_receive");
    // a magic point without information has none to show: None
    return py_onReceive
        .call(shared_from_this(),
              hasInfo() ? getInfo() : std::shared_ptr<Information>{},
              message->snapshot())
        .value_or(RESPONSE_STATE_FAILURE);
  }
  // swap under lock: concurrent readers must never observe a null info
  auto prev = message->getInfo();
  if (!prev) {
    // IncomingMessage rejects zero-object ASDUs, guard anyway
    DEBUG_PRINT(Debug::Point, "on_receive] Missing information at IOA " +
                                  std::to_string(informationObjectAddress));
    return RESPONSE_STATE_FAILURE;
  }
  // one message at a time per point (two masters may command the same point
  // from separate lib60870 connection threads); waits without the GIL
  std::lock_guard<Module::GilAwareMutex> const receive_lock(receive_mutex);
  auto const incoming = prev;
  // a magic point takes the form of what it receives (V3 plan I2/I3)
  const bool incomingTimed = magic && (incoming->getRecordedAt().has_value() ||
                                       !Transformer::hasForm(*incoming, false));
  bool previousTimed = false;
  {
    std::lock_guard<std::mutex> const lock(info_mutex);
    info.swap(prev);
    if (magic) {
      previousTimed = timestamped.exchange(incomingTimed);
    }
  }

  if (!py_onReceive.is_set()) {
    return RESPONSE_STATE_SUCCESS;
  }

  DEBUG_PRINT(Debug::Point, "CALLBACK on_receive at IOA " +
                                std::to_string(informationObjectAddress));
  CommandResponseState res = RESPONSE_STATE_FAILURE;
  {
    Module::ScopedGilAcquire const scoped("Point.on_receive");
    // the handler sees the new value via point and the old one via prev;
    // fail closed: a raising handler or an invalid return value rejects the
    // message, the handler itself stays registered
    // a snapshot: moving its cursor from Python must not affect the caller's
    // iteration over the message
    // a magic point without information had none before: None
    const bool hadInfo = !magic || prev->getCategory() != InfoCategory::GENERIC;
    res = py_onReceive
              .call(shared_from_this(),
                    hadInfo ? prev : std::shared_ptr<Information>{},
                    message->snapshot())
              .value_or(RESPONSE_STATE_FAILURE);
  }

  if (res == RESPONSE_STATE_FAILURE) {
    // rejected: restore the previous information, so a refused command
    // never leaves its value behind in the point (NONE keeps the value, the
    // handler takes over the response via transmit)
    DEBUG_PRINT(Debug::Point, "on_receive] Rejected, restore previous "
                              "information at IOA " +
                                  std::to_string(informationObjectAddress));
    std::lock_guard<std::mutex> const lock(info_mutex);
    // only if the received information is still installed: a Point.info
    // assigned meanwhile (e.g. by the handler) is kept
    if (info == incoming) {
      info.swap(prev);
      if (magic) {
        timestamped.store(previousTimed);
      }
    }
  }

  return res;
}

void DataPoint::setOnBeforeReadCallback(py::object &callable) {
  if (!is_server) {
    throw std::invalid_argument("Cannot set callback as client");
  }
  py_onBeforeRead.reset(callable);
}

void DataPoint::onBeforeRead() {
  if (py_onBeforeRead.is_set()) {
    DEBUG_PRINT(Debug::Point, "CALLBACK on_before_read at IOA " +
                                  std::to_string(informationObjectAddress));
    Module::ScopedGilAcquire scoped("Point.on_before_read");
    py_onBeforeRead.call(shared_from_this());
  }
}

void DataPoint::setOnBeforeAutoTransmitCallback(py::object &callable) {
  if (!is_server) {
    throw std::invalid_argument("Cannot set callback as client");
  }
  py_onBeforeAutoTransmit.reset(callable);
}

void DataPoint::onBeforeAutoTransmit() {
  if (py_onBeforeAutoTransmit.is_set()) {
    DEBUG_PRINT(Debug::Point, "CALLBACK on_before_auto_transmit at IOA " +
                                  std::to_string(informationObjectAddress));
    Module::ScopedGilAcquire scoped("Point.on_before_auto_transmit");
    py_onBeforeAutoTransmit.call(shared_from_this());
  }
}

std::optional<std::chrono::steady_clock::time_point>
DataPoint::nextReportAt() const {
  // a deactivated periodic transmission sends nothing (E3)
  if (reportInterval_ms > 0 && periodicTransmission.load()) {
    return lastSentAt.load() + std::chrono::milliseconds(reportInterval_ms);
  }
  return std::nullopt;
}

std::optional<std::chrono::steady_clock::time_point>
DataPoint::nextTimerAt() const {
  if (timerInterval_ms > 0 && py_onTimer.is_set()) {
    return timerNext;
  }
  return std::nullopt;
}

void DataPoint::setOnTimerCallback(py::object &callable,
                                   const std::uint_fast16_t interval_ms) {
  if (interval_ms < tickRate_ms || interval_ms % tickRate_ms != 0)
    throw std::range_error("interval_ms must be a positive integer multiple of "
                           "server/client tickRate_ms");
  timerInterval_ms.store(callable.is_none() ? 0 : interval_ms);
  py_onTimer.reset(callable);
}

void DataPoint::onTimer() {
  if (py_onTimer.is_set()) {
    timerNext = std::chrono::steady_clock::now() +
                std::chrono::milliseconds(timerInterval_ms);
    DEBUG_PRINT(Debug::Point, "CALLBACK on_timer at IOA " +
                                  std::to_string(informationObjectAddress));
    Module::ScopedGilAcquire scoped("Point.on_timer");
    py_onTimer.call(shared_from_this());
  }
}

bool DataPoint::read() {
  auto _station = getStation();
  if (!_station) {
    throw std::invalid_argument("Station reference deleted");
  }

  // as server
  if (_station->isLocal()) {
    throw std::invalid_argument("Cannot send read commands as server");
  }

  // as client
  auto _connection = _station->getConnection();
  if (!_connection) {
    throw std::invalid_argument("Connection reference deleted");
  }

  return _connection->read(shared_from_this());
}

bool DataPoint::transmit(const CS101_CauseOfTransmission cause,
                         const uint_fast8_t originator,
                         const std::optional<bool> timestamp, const bool strict,
                         const bool test) {
  if (!hasInfo()) {
    throw std::invalid_argument(
        "A magic point without information cannot be transmitted, assign "
        "Point.info first");
  }
  DEBUG_PRINT(Debug::Point,
              "transmit_ex] " + std::string(TypeID_toString(getType())) +
                  " at IOA " + std::to_string(informationObjectAddress));
  // a time tag is checked here, for cause 1, 2, 20..36 never sent
  const auto resolved = Transformer::resolveTimeTag(cause, timestamp);
  if (strict) {
    const auto pointInfo = getInfo();
    const auto type =
        Transformer::asType(*pointInfo, resolved.value_or(isTimestamped()));
    bool allowed = Transformer::causeAllowed(type, cause);
    if (allowed && pointInfo->getCategory() == InfoCategory::PARAMETER) {
      // a client loads a parameter, a server confirms or reports it
      allowed = is_server ? cause != CS101_COT_ACTIVATION
                          : cause == CS101_COT_ACTIVATION;
    }
    if (allowed && pointInfo->getCategory() == InfoCategory::COMMAND) {
      const bool negativeReply =
          cause >= CS101_COT_UNKNOWN_TYPE_ID && cause <= CS101_COT_UNKNOWN_IOA;
      allowed = is_server ? (cause == CS101_COT_ACTIVATION_CON ||
                             cause == CS101_COT_DEACTIVATION_CON ||
                             cause == CS101_COT_ACTIVATION_TERMINATION ||
                             negativeReply)
                          : (cause == CS101_COT_ACTIVATION ||
                             cause == CS101_COT_DEACTIVATION);
    }
    if (!allowed) {
      throw std::invalid_argument(
          "Cause of transmission " +
          std::string(CS101_CauseOfTransmission_toString(cause)) +
          " is not allowed for " + std::string(TypeID_toString(type)) +
          " (IEC 60870-5-104 clause 9), use strict=False to send it anyway");
    }
  }

  auto _station = getStation();
  if (!_station) {
    throw std::invalid_argument("Station reference deleted");
  }

  // as server
  if (_station->isLocal()) {
    auto server = _station->getServer();
    if (!server) {
      throw std::invalid_argument("Server reference deleted");
    }
    return server->transmit(shared_from_this(), cause, originator, nullptr,
                            std::nullopt, resolved, test);
  }

  // as client
  auto connection = _station->getConnection();
  if (!connection) {
    throw std::invalid_argument("Client connection reference deleted");
  }
  if (test) {
    // a server refuses commands with the test bit (V3 plan section 5)
    throw std::invalid_argument("The test bit is available for server-sided "
                                "points only");
  }
  // an originator other than 0 replaces that of the connection for this
  // command (V3 plan I8)
  return connection->transmit(shared_from_this(), cause, resolved, originator);
}

void DataPoint::detach() {
  std::lock_guard<std::mutex> const lock(station_mutex);
  station.reset();
}
