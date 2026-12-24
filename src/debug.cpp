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
 * @file debug.cpp
 * @brief debug output switches and helpers
 *
 * @package iec104-python
 * @namespace
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "debug.h"

#include <iostream>
#include <sstream>

std::atomic<Debug> GLOBAL_DEBUG_MODE{Debug::None};

void setDebug(Debug mode) { GLOBAL_DEBUG_MODE.store(mode); }

Debug getDebug() { return GLOBAL_DEBUG_MODE.load(); }

void enableDebug(Debug mode) {
  // compare and exchange: a concurrent enable or disable must not get lost
  Debug current = GLOBAL_DEBUG_MODE.load();
  while (!GLOBAL_DEBUG_MODE.compare_exchange_weak(current, current | mode)) {
  }
}

void disableDebug(Debug mode) {
  Debug current = GLOBAL_DEBUG_MODE.load();
  while (!GLOBAL_DEBUG_MODE.compare_exchange_weak(current, current & ~mode)) {
  }
}

void printDebugMessage(const Debug mode, const std::string &message) {
  if (test(GLOBAL_DEBUG_MODE.load(), mode)) {
    std::ostringstream oss;
    oss << "[c104." << Debug_toFlagString(mode) << "] " << message << std::endl;
    std::cout << oss.str();
    std::cout.flush();
  }
}
