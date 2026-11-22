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
 * @file types.h
 * @brief collection of framework widely used data structures
 *
 * @package iec104-python
 * @namespace
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#ifndef C104_TYPES_H
#define C104_TYPES_H

#include <algorithm>
#include <atomic>
#include <bitset>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <functional>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <numeric>
#include <pybind11/pybind11.h>
#include <queue>
#include <regex>
#include <sstream>
#include <string>
#include <thread>
#include <variant>
#include <vector>

#include "constants.h"
#include "debug.h"
#include "enums.h"
#include "numbers.h"

/**
 * @brief Validate and convert an ip address from string to in_addr struct
 * @param s ipv4 address in string representation
 * @return ipv4 address in in_addr struct format
 * @throws std::invalid_argument if conversion failed
 */
void Assert_IPv4(const std::string &s);

/**
 * @brief Validate a port number
 * @throws std::invalid_argument if port is < 1 or > 65535
 */
void Assert_Port(int_fast64_t port);

/**
 * @brief Convert a boolean value to its string representation.
 * @param val The boolean value to be converted.
 * @return A string representation of the boolean value ("True" or "False").
 */
std::string bool_toString(const bool &val);

/**
 * @brief Converts a Byte32 object to its binary string representation.
 * @param byte A reference to a Byte32 object to be converted.
 * @return A string containing the 32-bit binary representation of the Byte32
 * object prefixed with "0b".
 */
std::string Byte32_toString(const Byte32 &byte);

/**
 * @brief Converts a system_clock::time_point to a human-readable string format.
 * @param time A time_point object representing a point in time.
 * @return A string representation of the time in ISO 8601 format with
 * milliseconds and timezone offset.
 */
std::string
TimePoint_toString(const std::chrono::system_clock::time_point &time);

/**
 * @brief Converts an optional system_clock::time_point to a human-readable
 * string format.
 * @param time An optional time_point object representing a point in time.
 * @return A string representation of the time in ISO 8601 format with
 * milliseconds and timezone offset if the value is present, or "None" if the
 * optional is empty.
 */
std::string TimePoint_toString(
    const std::optional<std::chrono::system_clock::time_point> &time);

/**
 * @brief Thread-safe replacement for std::localtime()/localtime().
 *
 * std::localtime() (and std::localtime on some platforms) is not thread-safe:
 * it returns a pointer to a process-shared static buffer, so concurrent calls
 * can race and yield corrupted time fields. This helper returns the broken-down
 * time in a caller-provided buffer using the thread-safe platform variant
 * (localtime_r on POSIX, localtime_s on Windows).
 * @param timep pointer to the time_t value to convert
 * @param result caller-provided std::tm buffer that receives the result
 * @return true on success, false if the conversion failed
 */
bool localtime_safe(const std::time_t *timep, std::tm *result);

/**
 * @brief Switch the console output code page to UTF-8 on Windows (no-op on
 * other platforms or if the process has no console).
 *
 * Calls SetConsoleOutputCP directly instead of spawning `chcp` through
 * `system()`, which would resolve `%COMSPEC%` and `chcp` from the current
 * directory and flash a console window in GUI applications. The input code
 * page is left untouched.
 */
void enableUtf8ConsoleOutput();

/**
 * @brief Converts a CP56Time2a timestamp to a
 * std::chrono::system_clock::time_point.
 * @param time The CP56Time2a timestamp to be converted.
 * @return A std::chrono::system_clock::time_point representing the given
 * CP56Time2a timestamp.
 */
std::chrono::system_clock::time_point to_time_point(CP56Time2a time);

/**
 * @brief Converts a system clock time point to a CP56Time2a timestamp.
 * @param time A pointer to the CP56Time2a structure where the converted time
 * will be stored.
 * @param time_point The std::chrono::system_clock::time_point representing the
 * input system time.
 */
void from_time_point(CP56Time2a time,
                     std::chrono::system_clock::time_point time_point);

/**
 * @brief Validates that a time point can be encoded as CP56Time2a.
 * @param time_point time to test
 * @throws std::invalid_argument if the time is before 2000-01-01 or not before
 * 2100-01-01 (UTC), the two digit year of CP56Time2a cannot represent it
 */
void Assert_CP56Time2a(std::chrono::system_clock::time_point time_point);

/**
 * @brief Represents a task with a name, description, and completion status.
 *
 * Provides functionality to manage and query the task's state, including
 * marking it as complete.
 */
struct Task {
  std::function<void()> function;
  std::chrono::steady_clock::time_point schedule_time;
  bool operator<(const Task &rhs) const {
    return schedule_time > rhs.schedule_time;
  }
};

/**
 * @brief Defines the threshold duration for task delay warnings.
 * @details This constant is used to compare against the actual delay of a
 * scheduled task execution. If the delay exceeds this threshold,
 * a warning message will be logged indicating that the task execution
 * was delayed beyond the acceptable duration.
 */
constexpr auto TASK_DELAY_THRESHOLD = std::chrono::milliseconds(100);

// use primitives at the end, to avoid pybind11 down-casts (i .e. int);
// int32_t before float: pybind11 loads a Python int as float even without
// conversion, so an integer counter value would otherwise arrive as float
typedef std::variant<std::monostate, DoublePointValue, LimitedInt7,
                     StepCommandValue, Byte32, NormalizedFloat, LimitedInt16,
                     EventState, StartEvents, OutputCircuits, FieldSet16, bool,
                     int32_t, float>
    InfoValue;
typedef std::variant<std::monostate, Quality, BinaryCounterQuality> InfoQuality;

/**
 * @brief Converts an InfoValue object to its string representation.
 * @param value The InfoValue object to be converted.
 * @return A string representation of the provided InfoValue object.
 */
std::string InfoValue_toString(const InfoValue &value);

/**
 * @brief Converts an InfoQuality object to its string representation.
 * @param value The InfoQuality object to be converted.
 * @return A string representation of the given InfoQuality object.
 */
std::string InfoQuality_toString(const InfoQuality &value);

// forward declaration to avoid .h loop inclusion
namespace Object {
class DateTime;
class DataPoint;
class Information;

class Station;
} // namespace Object

namespace Remote {
namespace Message {
class IncomingMessage;
class OutgoingMessage;
class Batch;
} // namespace Message
class Connection;
class TransportSecurity;
} // namespace Remote

class Server;

class Client;

namespace py = pybind11;

#endif // C104_TYPES_H
