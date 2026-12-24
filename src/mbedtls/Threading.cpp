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
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with iec104-python. If not, see <https://www.gnu.org/licenses/>.
 *
 * See LICENSE file for the complete license text.
 *
 *
 * @file Threading.cpp
 * @brief mutex functions for mbedtls (MBEDTLS_THREADING_ALT)
 *
 * @package iec104-python
 * @namespace
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include <mbedtls/threading.h>

#include <mutex>
#include <new>

namespace {

void mutexInit(mbedtls_threading_mutex_t *mutex) {
  if (mutex != nullptr) {
    // nullptr on failure: lock and unlock then report an error
    mutex->handle = new (std::nothrow) std::mutex();
  }
}

void mutexFree(mbedtls_threading_mutex_t *mutex) {
  if (mutex != nullptr) {
    delete static_cast<std::mutex *>(mutex->handle);
    mutex->handle = nullptr;
  }
}

int mutexLock(mbedtls_threading_mutex_t *mutex) {
  if (mutex == nullptr || mutex->handle == nullptr) {
    return MBEDTLS_ERR_THREADING_MUTEX_ERROR;
  }
  try {
    static_cast<std::mutex *>(mutex->handle)->lock();
  } catch (...) {
    return MBEDTLS_ERR_THREADING_MUTEX_ERROR;
  }
  return 0;
}

int mutexUnlock(mbedtls_threading_mutex_t *mutex) {
  if (mutex == nullptr || mutex->handle == nullptr) {
    return MBEDTLS_ERR_THREADING_MUTEX_ERROR;
  }
  static_cast<std::mutex *>(mutex->handle)->unlock();
  return 0;
}

/**
 * mbedtls wants the functions before its first other call, from one thread:
 * a static object is set up while the module (or the test binary) loads,
 * before any server or client can exist. The global mutexes of mbedtls are
 * not freed again: detached threads may still use them while the process
 * ends.
 */
struct ThreadingSetup {
  ThreadingSetup() {
    mbedtls_threading_set_alt(mutexInit, mutexFree, mutexLock, mutexUnlock);
  }
};

const ThreadingSetup threadingSetup;

} // namespace
