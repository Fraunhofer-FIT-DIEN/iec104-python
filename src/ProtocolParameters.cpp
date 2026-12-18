/**
 * Copyright 2026-2026 Fraunhofer Institute for Applied Information Technology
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
 * @file ProtocolParameters.cpp
 * @brief validated view onto the lib60870 APCI parameter block (k, w, t0..t3)
 *
 * @package iec104-python
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "ProtocolParameters.h"
#include "module/ScopedGilRelease.h"

#include <atomic>
#include <cstdint>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {

// The parameter block belongs to lib60870 (plain ints). Writes are serialized
// by the owner mutex in guardedWrite(), but getters run without it (taking the
// owner mutex there could deadlock a callback against stop()): access every
// field atomically so a read never races a write inside c104. lib60870's own
// threads still read the block without synchronization (documented residual).
int loadField(int &field) {
  return std::atomic_ref<int>(field).load(std::memory_order_relaxed);
}

void storeField(int &field, const int value) {
  std::atomic_ref<int>(field).store(value, std::memory_order_relaxed);
}

} // namespace

ProtocolParameters::ProtocolParameters(
    CS104_APCIParameters parameters, std::shared_ptr<const void> owner,
    std::function<bool()> ownerBusy, std::string busyMessage,
    std::mutex *writeMutex, std::function<bool()> sendWindowLocked,
    std::function<bool()> ownerCallbackThread)
    : parameters(parameters), owner(std::move(owner)),
      ownerBusy(std::move(ownerBusy)), busyMessage(std::move(busyMessage)),
      writeMutex(writeMutex), sendWindowLocked(std::move(sendWindowLocked)),
      ownerCallbackThread(std::move(ownerCallbackThread)) {
  if (!this->parameters) {
    throw std::invalid_argument("ProtocolParameters: parameter block is null");
  }
  if (!this->ownerBusy) {
    throw std::invalid_argument("ProtocolParameters: busy predicate is empty");
  }
}

void ProtocolParameters::assertWritable(const char *name) const {
  if (ownerBusy()) {
    throw std::runtime_error(std::string("Cannot modify protocol parameter ") +
                             name + " " + busyMessage);
  }
}

void ProtocolParameters::guardedWrite(
    const char *name, const std::function<void()> &write) const {
  // the owner may hold writeMutex while joining threads that need the GIL
  // (stop), so never wait for it with the GIL; the critical section itself
  // needs no python
  Module::ScopedGilRelease const scoped("ProtocolParameters.write");
  std::unique_lock<std::mutex> lock;
  if (writeMutex) {
    if (ownerCallbackThread && ownerCallbackThread()) {
      // the owner may hold writeMutex while it waits for this thread
      lock = std::unique_lock<std::mutex>(*writeMutex, std::try_to_lock);
      if (!lock.owns_lock()) {
        throw std::runtime_error(
            std::string("Cannot modify protocol parameter ") + name +
            " in a callback while its owner is being started or stopped");
      }
    } else {
      lock = std::unique_lock<std::mutex>(*writeMutex);
    }
  }
  assertWritable(name);
  write();
}

void ProtocolParameters::assertRange(const char *name, const int value,
                                     const int min, const int max) {
  if (value < min || value > max) {
    throw std::invalid_argument(std::string("Protocol parameter ") + name +
                                " must be in range [" + std::to_string(min) +
                                ", " + std::to_string(max) + "], got " +
                                std::to_string(value));
  }
}

int ProtocolParameters::getSendWindowSize() const {
  return loadField(parameters->k);
}

void ProtocolParameters::setSendWindowSize(const int value) const {
  assertRange("send_window_size", value, K_MIN, K_MAX);
  guardedWrite("send_window_size", [&]() {
    if (sendWindowLocked && sendWindowLocked() &&
        value != loadField(parameters->k)) {
      throw std::runtime_error(
          "Cannot modify protocol parameter send_window_size after the "
          "connection was connected once: lib60870 sizes its send buffer at "
          "the first connect, create a new connection instead");
    }
    if (value < loadField(parameters->w)) {
      throw std::invalid_argument(
          "Protocol parameter send_window_size (k) must not be smaller than "
          "receive_window_size (w=" +
          std::to_string(parameters->w) + "), got " + std::to_string(value));
    }
    storeField(parameters->k, value);
  });
}

int ProtocolParameters::getReceiveWindowSize() const {
  return loadField(parameters->w);
}

void ProtocolParameters::setReceiveWindowSize(const int value) const {
  assertRange("receive_window_size", value, W_MIN, W_MAX);
  guardedWrite("receive_window_size", [&]() {
    if (value > loadField(parameters->k)) {
      throw std::invalid_argument(
          "Protocol parameter receive_window_size (w) must not exceed "
          "send_window_size (k=" +
          std::to_string(parameters->k) + "), got " + std::to_string(value));
    }
    storeField(parameters->w, value);
  });
}

int ProtocolParameters::getConnectionTimeout() const {
  return loadField(parameters->t0);
}

void ProtocolParameters::setConnectionTimeout(const int value) const {
  assertRange("connection_timeout", value, T_MIN, T_MAX);
  guardedWrite("connection_timeout",
               [&]() { storeField(parameters->t0, value); });
}

int ProtocolParameters::getMessageTimeout() const {
  return loadField(parameters->t1);
}

void ProtocolParameters::setMessageTimeout(const int value) const {
  assertRange("message_timeout", value, T_MIN, T_MAX);
  guardedWrite("message_timeout", [&]() {
    // IEC 60870-5-104 9.6: t2 < t1, otherwise the peer's t1 expires before
    // our acknowledgement is due and it closes the connection
    if (value <= loadField(parameters->t2)) {
      throw std::invalid_argument(
          "Protocol parameter message_timeout (t1) must be larger than "
          "confirm_interval (t2=" +
          std::to_string(loadField(parameters->t2)) + "), got " +
          std::to_string(value));
    }
    storeField(parameters->t1, value);
  });
}

int ProtocolParameters::getConfirmInterval() const {
  return loadField(parameters->t2);
}

void ProtocolParameters::setConfirmInterval(const int value) const {
  assertRange("confirm_interval", value, T_MIN, T_MAX);
  guardedWrite("confirm_interval", [&]() {
    // IEC 60870-5-104 9.6: t2 < t1
    if (value >= loadField(parameters->t1)) {
      throw std::invalid_argument(
          "Protocol parameter confirm_interval (t2) must be smaller than "
          "message_timeout (t1=" +
          std::to_string(loadField(parameters->t1)) + "), got " +
          std::to_string(value));
    }
    storeField(parameters->t2, value);
  });
}

int ProtocolParameters::getKeepAliveInterval() const {
  return loadField(parameters->t3);
}

void ProtocolParameters::setKeepAliveInterval(const int value) const {
  assertRange("keep_alive_interval", value, T_MIN, T3_MAX);
  guardedWrite("keep_alive_interval",
               [&]() { storeField(parameters->t3, value); });
}

std::string ProtocolParameters::toString() const {
  std::ostringstream oss;
  oss << "<104.ProtocolParameters send_window_size=" << loadField(parameters->k)
      << ", receive_window_size=" << loadField(parameters->w)
      << ", connection_timeout=" << loadField(parameters->t0)
      << ", message_timeout=" << loadField(parameters->t1)
      << ", confirm_interval=" << loadField(parameters->t2)
      << ", keep_alive_interval=" << loadField(parameters->t3) << ">";
  return oss.str();
}

std::string ProtocolParameters::toRepr() const {
  std::ostringstream oss;
  oss << "<104.ProtocolParameters send_window_size=" << loadField(parameters->k)
      << ", receive_window_size=" << loadField(parameters->w)
      << ", connection_timeout=" << loadField(parameters->t0)
      << ", message_timeout=" << loadField(parameters->t1)
      << ", confirm_interval=" << loadField(parameters->t2)
      << ", keep_alive_interval=" << loadField(parameters->t3) << " at "
      << std::hex << std::showbase
      << reinterpret_cast<std::uintptr_t>(parameters) << ">";
  return oss.str();
}
