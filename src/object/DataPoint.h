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
 * @file DataPoint.h
 * @brief abstract data point
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#ifndef C104_OBJECT_DATAPOINT_H
#define C104_OBJECT_DATAPOINT_H

#include <mutex>

#include "module/Callback.h"
#include "module/ScopedGilAcquire.h"
#include "object/Information.h"
#include "types.h"

namespace Object {
/**
 * @brief Disallow copying of the DataPoint instance.
 */
class DataPoint : public std::enable_shared_from_this<DataPoint> {
public:
  // noncopyable
  DataPoint(const DataPoint &) = delete;
  DataPoint &operator=(const DataPoint &) = delete;

  /**
   * @brief create a new DataPoint instance from an information
   * @param dp_ioa information object address
   * @param dp_info initial information, the point stores a private copy; its
   * class defines the point (V3 plan DEC-6)
   * @param dp_timestamped send with time tag by default, std::nullopt: True
   * if dp_info has recorded_at set or its class exists with time tag only
   * (DEC-7)
   * @param dp_station station object reference
   * @param dp_report_ms auto reporting interval
   * @param dp_related_ioa related information object address, if any
   * @param dp_related_auto_return auto transmit related point on command
   * @param dp_cmd_mode command transmission mode (direct or select-and-execute)
   * @param tick_rate_ms outer tick rate of the owning server/client, must be
   * non-zero (Station::addPoint guarantees >= 50)
   * @throws std::invalid_argument if the information or an option is invalid
   */
  [[nodiscard]] static std::shared_ptr<DataPoint>
  create(std::uint_fast32_t dp_ioa, std::shared_ptr<Information> dp_info,
         std::optional<bool> dp_timestamped,
         std::shared_ptr<Station> dp_station, std::uint_fast16_t dp_report_ms,
         std::optional<std::uint_fast32_t> dp_related_ioa,
         bool dp_related_auto_return, CommandTransmissionMode dp_cmd_mode,
         std::uint_fast16_t tick_rate_ms) {
    Module::ScopedGilAcquire scoped("DataPoint.create");

    // Not using std::make_shared because the constructor is private.
    return std::shared_ptr<DataPoint>(
        new DataPoint(dp_ioa, std::move(dp_info), dp_timestamped,
                      std::move(dp_station), dp_report_ms, dp_related_ioa,
                      dp_related_auto_return, dp_cmd_mode, tick_rate_ms));
  }

  /**
   * @brief create a new DataPoint instance from a type identification
   * @details equals create() with Transformer::fromType(dp_type) and
   * timestamped = whether dp_type carries a time tag
   * @throws std::invalid_argument if type is invalid
   */
  [[nodiscard]] static std::shared_ptr<DataPoint>
  create(std::uint_fast32_t dp_ioa, IEC60870_5_TypeID dp_type,
         std::shared_ptr<Station> dp_station, std::uint_fast16_t dp_report_ms,
         std::optional<std::uint_fast32_t> dp_related_ioa,
         bool dp_related_auto_return, CommandTransmissionMode dp_cmd_mode,
         std::uint_fast16_t tick_rate_ms);

  /**
   * @brief create a magic point: a point at a fixed address whose information
   * class, and with it its type, is not fixed (V3 plan phase I)
   * @details the point starts without information; setInfo() accepts every
   * class that can define a point. It takes no part in interrogation,
   * periodic transmission, background scan and batches.
   * @throws std::invalid_argument if the address is invalid
   */
  [[nodiscard]] static std::shared_ptr<DataPoint>
  createMagic(std::uint_fast32_t dp_ioa, std::shared_ptr<Station> dp_station,
              std::uint_fast16_t tick_rate_ms) {
    Module::ScopedGilAcquire scoped("DataPoint.createMagic");

    return std::shared_ptr<DataPoint>(
        new DataPoint(dp_ioa, std::move(dp_station), tick_rate_ms));
  }

  /**
   * @brief Remove DataPoint and owned references
   */
  ~DataPoint();

private:
  /**
   * @brief create a new DataPoint instance
   * @param dp_ioa information object address
   * @param dp_info initial information (copied)
   * @param dp_timestamped default time tag, std::nullopt: derived from dp_info
   * @param dp_station station object reference
   * @param dp_report_ms auto reporting interval
   * @param dp_related_ioa related information object address
   * @param dp_related_auto_return auto transmit related point on command
   * @param dp_cmd_mode command transmission mode (direct or select-and-execute)
   * @param tick_rate_ms outer tick rate
   * @throws std::invalid_argument if arguments provided are not compatible
   */
  DataPoint(std::uint_fast32_t dp_ioa, std::shared_ptr<Information> dp_info,
            std::optional<bool> dp_timestamped,
            std::shared_ptr<Station> dp_station,
            std::uint_fast16_t dp_report_ms,
            std::optional<std::uint_fast32_t> dp_related_ioa,
            bool dp_related_auto_return, CommandTransmissionMode dp_cmd_mode,
            std::uint_fast16_t tick_rate_ms);

  /// @brief create a magic point, see createMagic()
  DataPoint(std::uint_fast32_t dp_ioa, std::shared_ptr<Station> dp_station,
            std::uint_fast16_t tick_rate_ms);

  /// @throws std::invalid_argument naming the option, if this is a magic point
  void refuseMagic(const char *option) const;

  bool is_server{false};

  /// @brief the information class is not fixed (V3 plan phase I)
  const bool magic{false};

  /// @brief IEC60870-5 remote address of this DataPoint
  const std::uint_fast32_t informationObjectAddress;

  /// @brief send with time tag unless a transmission says otherwise (DEC-7)
  std::atomic_bool timestamped{false};

  /// @brief part of interrogation responses (DEC-8)
  std::atomic_bool interrogationEnabled{true};

  /// @brief send the frozen reading spontaneously after a freeze (D4)
  std::atomic_bool transmitOnFreeze{false};

  /// @brief periodic transmission activated (P_AC_NA_1 QPA 3, E3)
  std::atomic_bool periodicTransmission{true};

  /// @brief changes are sent spontaneously (E4)
  std::atomic_bool spontaneousOnChange{false};

  /// @brief spontaneous transmissions without and with time tag (E4)
  std::atomic_bool doubleTransmission{false};

  /// @brief value of the last change-driven transmission of a measured value,
  /// guarded by change_mutex
  std::optional<double> changeBaseline{};
  mutable std::mutex change_mutex;

  /**
   * @brief send a spontaneous report if the value or quality changed (E4)
   * @param before value before the assignment
   * @param qualityBefore quality before the assignment
   */
  void reportChange(const InfoValue &before, const InfoQuality &qualityBefore);

  /**
   * @brief add or drop recorded_at according to the time tag setting
   * @details a timestamped point always has a recorded_at (now if missing),
   * other points have none
   */
  static void normalizeTimeTag(Information &target, bool timestamped);

  /// @brief parent Station object (not owning pointer)
  std::weak_ptr<Station> station;

  /// @brief guards station, which is reset by detach() while other threads
  /// read it
  mutable std::mutex station_mutex;

  /// @brief IEC60870-5 remote address of a related measurement DataPoint,
  /// UNDEFINED_INFORMATION_OBJECT_ADDRESS if no related point is configured
  std::atomic_uint_fast32_t relatedInformationObjectAddress{
      UNDEFINED_INFORMATION_OBJECT_ADDRESS};

  /// @brief configure if related point should be auto transmitted if this point
  /// is a command point that was updated via client
  std::atomic_bool relatedInformationObjectAutoReturn{false};

  /// @brief command transmission mode (direct or select-and-execute)
  std::atomic<CommandTransmissionMode> commandMode{DIRECT_COMMAND};

  /// @brief abstract representation of information
  std::shared_ptr<Information> info{nullptr};

  /// @brief guards the info pointer, which is replaced by the receive thread
  /// while other threads read it
  mutable std::mutex info_mutex;

  /// @brief serializes onReceive() per point: swap, callback and restore of
  /// one incoming message must not interleave with another one, otherwise a
  /// rejected command could restore over (or install) another master's value.
  /// Lock order: receive_mutex, then GIL, then info_mutex.
  Module::GilAwareMutex receive_mutex{"DataPoint::receive_mutex"};

  /// @brief steady clock to calculate nextReportAt
  std::atomic<std::chrono::steady_clock::time_point> lastSentAt;

  const std::uint_fast16_t tickRate_ms;

  /// @brief interval (in milliseconds) between periodic transmissions, 0 => no
  /// periodic transmission
  std::atomic<std::uint_fast16_t> reportInterval_ms;

  /// @brief interval (in milliseconds) between timer execution, 0 => no timer
  std::atomic<std::uint_fast16_t> timerInterval_ms{0};

  std::atomic<std::chrono::steady_clock::time_point> timerNext{};

  /// @brief python callback function pointer
  Module::Callback<CommandResponseState> py_onReceive{
      "Point.on_receive",
      "(point: c104.Point, previous_info: c104.Information, message: "
      "c104.IncomingMessage) -> c104.ResponseState"};

  /// @brief python callback function pointer
  Module::Callback<void> py_onBeforeRead{"Point.on_before_read",
                                         "(point: c104.Point) -> None"};

  /// @brief python callback function pointer
  Module::Callback<void> py_onBeforeAutoTransmit{
      "Point.on_before_auto_transmit", "(point: c104.Point) -> None"};

  /// @brief python callback function pointer
  Module::Callback<void> py_onTimer{"Point.on_timer",
                                    "(point: c104.Point) -> None"};

public:
  /**
   * @brief Get the NetworkStation that owns this DataPoint
   * @return Pointer to NetworkStation or nullptr
   */
  std::shared_ptr<Station> getStation();

  /**
   * @brief Get the information object address
   * @return IOA
   */
  std::uint_fast32_t getInformationObjectAddress() const;

  /**
   * @brief Get the information object address of a related monitoring point
   * @return IOA
   */
  std::optional<std::uint_fast32_t> getRelatedInformationObjectAddress() const;

  /**
   * @brief Set the information object address of a related monitoring point
   * @throws std::invalid_argument if not a server-sided control point or
   * invalid IOA
   */
  void setRelatedInformationObjectAddress(
      std::optional<std::uint_fast32_t> related_io_address);

  /**
   * @brief Test if a related monitoring point should be auto-transmitted on
   * incoming update of this control point
   * @return if auto-transmit of related point is enabled
   */
  bool getRelatedInformationObjectAutoReturn() const;

  /**
   * @brief Configure if the related monitoring point should be auto-transmitted
   * on incoming update of this control point
   * @throws std::invalid_argument if not a server-sided control point or
   * invalid IOA
   */
  void setRelatedInformationObjectAutoReturn(bool auto_return);

  /**
   * @brief Get command transmission mode
   * @return direct or select-and-execute
   */
  CommandTransmissionMode getCommandMode() const;

  /**
   * @brief Configure command transmission mode to direct or select-and-execute
   */
  void setCommandMode(CommandTransmissionMode mode);

  /**
   * @brief Get select-and-execute lock originator address
   * @return client originator address or zero if no active selection lock
   * exists
   */
  std::optional<std::uint_fast8_t> getSelectedByOriginatorAddress();

  /**
   * @brief Get the IEC60870-5-104 information type of the DataPoint.
   * @details the type of the information class in the form selected by
   * isTimestamped() (V3 plan DEC-7, same result as v2 for points created by
   * type)
   * @return The IEC60870_5_TypeID associated with this DataPoint
   * @throws std::invalid_argument for a magic point without information
   */
  IEC60870_5_TypeID getType() const;

  /**
   * @brief test if the information class of this point can change
   */
  bool isMagic() const { return magic; }

  /**
   * @brief test if the point has an information: false for a magic point
   * that was never assigned one, true for every other point
   */
  bool hasInfo() const;

  /**
   * @brief test if a received type belongs to this point
   * @param type received type identification
   * @param ignoreTimeTag compare the forms without time tag
   * @return false for a magic point without information, never throws
   */
  bool matchesType(IEC60870_5_TypeID type, bool ignoreTimeTag) const;

  /**
   * @brief test if the point is transmitted with time tag by default
   */
  bool isTimestamped() const;

  /**
   * @brief test if the point is part of interrogation responses (DEC-8)
   */
  bool isInterrogationEnabled() const;

  /**
   * @brief include or exclude the point from every interrogation response
   * @details 101 7.4.5: objects that are only transmitted cyclically need
   * not be part of the response
   */
  void setInterrogationEnabled(bool value);

  /**
   * @brief group memberships (interrogation groups 1..16 or counter
   * interrogation groups 1..4), ascending
   * @throws std::invalid_argument if the station reference is gone
   */
  std::vector<std::uint8_t> getGroups();

  /**
   * @brief replace the group memberships, see Station::setPointGroups
   * @throws std::invalid_argument if the station reference is gone or the
   * groups are invalid for this point
   */
  void setGroups(const std::vector<int> &groups);

  /**
   * @brief freeze a counter point (DEC-9): copy the running value to the
   * frozen reading, optionally reset the running value afterwards
   * @throws std::invalid_argument if the point is no counter
   */
  void freezeCounter(bool reset);

  /**
   * @brief reset the running value of a counter point to 0 (FRZ 3)
   * @throws std::invalid_argument if the point is no counter
   */
  void resetCounter();

  /**
   * @brief local freeze of a server-sided counter point (101 7.4.8 modes A
   * and B), transmits the frozen reading with COT SPONTANEOUS if
   * transmitOnFreeze is set
   * @throws std::invalid_argument if the point is no server-sided counter
   */
  void freeze(bool reset);

  /**
   * @brief cancel the selection of this client command point (D7)
   * @return true if the server confirmed the cancel positively
   * @throws std::invalid_argument for server-sided points, points other than
   * select-and-execute command points or a deleted connection
   */
  bool cancelSelection();

  /**
   * @brief test if the periodic transmission (report_ms) of this
   * server-sided point is activated (101 7.4.9, P_AC_NA_1 QPA 3, E3)
   * @throws std::invalid_argument for client-sided points
   */
  bool isPeriodicTransmission() const;

  /**
   * @brief activate or deactivate the periodic transmission of this point
   * @details server-sided: switches it locally for all masters; client-sided:
   * sends P_AC_NA_1 with QPA 3 and cause ACTIVATION or DEACTIVATION
   * @param enabled activate (true) or deactivate (false)
   * @param wait_for_response client only: wait for ACT_CON or DEACT_CON
   * @return true if switched (server) or confirmed positively (client)
   * @throws std::invalid_argument for points other than states, measured
   * values and counters
   */
  bool setPeriodicTransmission(bool enabled, bool wait_for_response = true);

  /// @brief test if a changed value or quality is sent spontaneously (E4)
  bool isSpontaneousOnChange() const;

  /// @throws std::invalid_argument if no server-sided state or measured value
  void setSpontaneousOnChange(bool value);

  /// @brief test if spontaneous transmissions are sent twice (E4)
  bool isDoubleTransmission() const;

  /// @throws std::invalid_argument for types without both forms (104 9.6)
  void setDoubleTransmission(bool value);

  /// @brief test if a freeze transmits the frozen reading (D4)
  bool isTransmitOnFreeze() const;

  /**
   * @brief transmit the frozen reading spontaneously after every freeze,
   * local or by command (101 7.4.8 modes A and D)
   * @throws std::invalid_argument if the point is no server-sided counter
   */
  void setTransmitOnFreeze(bool value);

  /**
   * @brief select if the point is transmitted with time tag by default
   * @details switching on keeps recorded_at (processed_at is used as time tag
   * while none is set), switching off drops recorded_at
   * @throws std::invalid_argument if the information class has no such form
   */
  void setTimestamped(bool value);

  /**
   * @brief test if an information may be sent as return information (COT
   * 11/12): single, double and step position information only
   */
  static bool isReturnInformation(const Information &target);

  /**
   * @brief Get automatic report transmission interval of this point
   * @return interval in milliseconds, 0 if disabled
   */
  std::uint_fast16_t getReportInterval_ms() const;

  /**
   * @brief Configure automatic report transmission interval of this monitoring
   * point
   * @throws std::invalid_argument if not a server-sided monitoring point
   */
  void setReportInterval_ms(std::uint_fast16_t interval_ms);

  /**
   * @brief Get automatic timer interval of this point
   * @return interval in milliseconds, 0 if disabled
   */
  std::uint_fast16_t getTimerInterval_ms() const;

  /**
   * @brief Retrieve the associated Information instance for the DataPoint
   * @return shared pointer to the Information instance associated with the
   * DataPoint
   */
  std::shared_ptr<Information> getInfo() const;

  /**
   * @brief replace a read-only parameter (as received) by a writable copy,
   * test and exchange under one lock: an information another thread assigns
   * meanwhile is not overwritten by a copy of the previous one
   */
  void makeParameterWritable();

  /**
   * @brief Sets a new information object for the DataPoint.
   * @param new_info A shared pointer to the new Information object.
   * @throws std::invalid_argument if the type of the DataPoint is unsupported
   * or does not match the provided information object.
   */
  void setInfo(std::shared_ptr<Information> new_info);

  /**
   * @brief Retrieve the value associated with the DataPoint object
   *
   * The value is just the primary value property of the related Information
   * object
   *
   * @return InfoValue containing the current value of the DataPoint, using a
   * variant type that can represent various data models
   */
  InfoValue getValue();

  /**
   * @brief Sets a new value for the DataPoint instance
   * @param new_value The new value to be assigned to the Information object
   * related to this DataPoint
   */
  void setValue(InfoValue new_value);

  /**
   * @brief Retrieves the quality information associated with the DataPoint.
   *
   * The value is just the primary quality property of the related Information
   * object
   *
   * @return The quality information as an instance of InfoQuality.
   */
  InfoQuality getQuality();

  /**
   * @brief Sets the quality of the DataPoint instance.
   *
   * This method updates the quality of the associated information object.
   * Depending on the DataPoint type, a timestamp may also be injected.
   *
   * @param new_quality The new quality value to be set for the DataPoint.
   */
  void setQuality(InfoQuality new_quality);

  /**
   * @brief get timestamp bundled with value
   * @return milliseconds since unix-epoch
   */
  std::optional<std::chrono::system_clock::time_point> getRecordedAt() const;

  /**
   * @brief get timestamp of last local processing operation (receiving/sending)
   * @return milliseconds since unix-epoch
   */
  std::chrono::system_clock::time_point getProcessedAt() const;

  /**
   * @brief set timestamp of last local processing operation (receiving/sending)
   * @param val datetime of processing
   */
  void setProcessedAt(std::chrono::system_clock::time_point val);

  /**
   * @brief get next timer event point
   * @return seconds since unix-epoch
   */
  std::optional<std::chrono::steady_clock::time_point> nextReportAt() const;

  /**
   * @brief get next timer event point
   * @return seconds since unix-epoch
   */
  std::optional<std::chrono::steady_clock::time_point> nextTimerAt() const;

  /**
   * @brief handle remote point update, execute python callback
   * @param message incoming message information
   * @return response handling information (success, failure or none)
   */
  /**
   * @param store false: the point keeps its information, the callback still
   * sees the message (test frames, V3 plan E5)
   */
  CommandResponseState
  onReceive(std::shared_ptr<Remote::Message::IncomingMessage> message,
            bool store = true);

  /**
   * @brief set python callback that will be executed on every incoming message
   * @throws std::invalid_argument if callable signature does not match
   */
  void setOnReceiveCallback(py::object &callable);

  /**
   * @brief handle point value request before automatic read-command response,
   * execute python callback
   */
  void onBeforeRead();

  /**
   * @brief set python callback that will be called on incoming interrogation or
   * read commands to support polling
   * @throws std::invalid_argument if callable signature does not match, parent
   * station reference is invalid or function is called from client context
   */
  void setOnBeforeReadCallback(py::object &callable);

  /**
   * @brief handle point value request before automatic transmission, execute
   * python callback
   */
  void onBeforeAutoTransmit();

  /**
   * @brief set python callback that will be called before server reports a
   * measured value interval-based
   * @throws std::invalid_argument if callable signature does not match, parent
   * station reference is invalid or function is called from client context
   */
  void setOnBeforeAutoTransmitCallback(py::object &callable);

  /**
   * @brief handle timer event, execute python callback
   */
  void onTimer();

  /**
   * @brief set python callback that will be called at a fixed interval
   * @throws std::invalid_argument if callable signature does not match
   */
  void setOnTimerCallback(py::object &callable,
                          std::uint_fast16_t interval_ms = 0);

  /**
   * @brief send read command to update the points value
   * @throws std::invalid_argument if parent station or connection reference is
   * invalid or function is called from server context
   */
  bool read();

  /**
   * @brief transmit point
   * @param cause cause of transmission
   * @param originator address of originator (only as server)
   * @param timestamp send with (true) or without (false) time tag,
   * std::nullopt follows isTimestamped(); causes 1, 2 and 20..36 never carry
   * a time tag
   * @param strict reject a cause the type does not allow (104 clause 9):
   * monitoring types as listed in the type/cause table, commands of a client
   * only ACTIVATION and DEACTIVATION, commands of a server only
   * confirmations, terminations and the negative replies 44..47
   * @return success information
   * @throws std::invalid_argument if parent station or connection reference is
   * invalid, a time tag is requested for a cause that forbids it, or strict
   * and the cause is not allowed
   */
  bool transmit(CS101_CauseOfTransmission cause = CS101_COT_UNKNOWN_COT,
                uint_fast8_t originator = 0,
                std::optional<bool> timestamp = std::nullopt,
                bool strict = true, bool test = false);

  /**
   * @brief Remove reference to station, do not call this method, this is called
   * by Station::removePoint
   */
  void detach();

  /**
   * @brief Converts the current DataPoint object to a string representation,
   * including its various properties.
   *
   * @return A string representation of the DataPoint object containing detailed
   * information such as its IO address, type, report interval, related IO
   * address, and additional attributes.
   */
  std::string toString() const {
    std::ostringstream oss;
    oss << "<c104.Point io_address=" << std::to_string(informationObjectAddress)
        << ", type=" << (hasInfo() ? TypeID_toString(getType()) : "None")
        << ", magic=" << bool_toString(magic)
        << ", timestamped=" << bool_toString(timestamped.load())
        << ", info=" << (hasInfo() ? getInfo()->name() : "None")
        << ", report_ms=" << std::to_string(reportInterval_ms.load())
        << ", related_io_address=";

    if (relatedInformationObjectAddress < MAX_INFORMATION_OBJECT_ADDRESS)
      oss << std::to_string(relatedInformationObjectAddress.load());
    else
      oss << "None";

    oss << ", related_io_autoreturn="
        << bool_toString(relatedInformationObjectAutoReturn.load())
        << ", command_mode=" << CommandTransmissionMode_toString(commandMode)
        << " at " << std::hex << std::showbase
        << reinterpret_cast<std::uintptr_t>(this) << ">";
    return oss.str();
  };
};

/**
 * @brief vector definition of DataPoint objects
 */
typedef std::vector<std::shared_ptr<DataPoint>> DataPointVector;
} // namespace Object

#endif // C104_OBJECT_DATAPOINT_H
