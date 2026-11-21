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
 * @file debug.h
 * @brief debug output switches and helpers
 *
 * @package iec104-python
 * @namespace
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#ifndef C104_DEBUG_H
#define C104_DEBUG_H

#include <atomic>
#include <chrono>
#include <string>

#include "enums.h"

#define DEBUG_PRINT_CONDITION(X, Y, Z)                                         \
  ((X) ? printDebugMessage((Y), (Z)) : (void)0)
#define DEBUG_PRINT(mode, Y)                                                   \
  (::test(GLOBAL_DEBUG_MODE.load(), mode) ? printDebugMessage(mode, (Y))       \
                                          : (void)0)
#define DEBUG_TEST(mode) ::test(GLOBAL_DEBUG_MODE.load(), mode)
#define DEBUG_ANY(mode) ::any_of(GLOBAL_DEBUG_MODE.load(), mode)

#define MICRO_SEC_STR u8" \xc2\xb5s"
#define DIFF_MS(begin, end)                                                    \
  std::chrono::duration_cast<std::chrono::microseconds>((end) - (begin)).count()
#define TICTOC(begin, end)                                                     \
  (std::to_string(DIFF_MS(begin, end)) +                                       \
   std::string(reinterpret_cast<const char *>(MICRO_SEC_STR)))
#define TICTOCNOW(begin) TICTOC(begin, std::chrono::steady_clock::now())

/**
 * @brief Global atomic variable storing the current debug mode configuration.
 *
 * This variable is used to manage and track the enabled debug settings across
 * the system. It is represented as a value from the Debug enum, supporting
 * bitwise operations for managing multiple debug modes simultaneously.
 *
 * The initial value is set to Debug::None, indicating that no debug mode
 * is enabled. This value can be modified using helper functions such as
 * setDebug, enableDebug, and disableDebug.
 *
 * Thread-safe operations on this variable ensure consistent behavior in
 * concurrent environments.
 */
extern std::atomic<Debug> GLOBAL_DEBUG_MODE;

/**
 * @brief Sets the global debug mode configuration.
 * @param mode The debug mode to be set, represented as a value of the Debug
 * enum.
 */
void setDebug(Debug mode);

/**
 * @brief Retrieves the current global debug mode configuration.
 * @return The current debug mode as a value of the Debug enum.
 */
Debug getDebug();

/**
 * @brief Enables the specified debug mode in the global debug configuration.
 * @param mode Debug mode to be enabled.
 */
void enableDebug(Debug mode);

/**
 * @brief Disables the specified debug mode in the global debug configuration.
 * @param mode Debug mode to be disabled.
 */
void disableDebug(Debug mode);

/**
 * @brief Prints a debug message if the specified debug mode is enabled.
 * @param mode Debug mode to check against the global debug mode.
 * @param message The message to be printed if the debug mode is enabled.
 */
void printDebugMessage(Debug mode, const std::string &message);

#endif // C104_DEBUG_H
