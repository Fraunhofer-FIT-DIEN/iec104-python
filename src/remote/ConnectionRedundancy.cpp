/**
 * Copyright 2024-2026 Fraunhofer Institute for Applied Information Technology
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
 * @file ConnectionRedundancy.cpp
 * @brief redundancy groups of a client, IEC 60870-5-104 clause 10 (V3 plan
 * G2)
 *
 * Exactly one member of a group is started; the others are open and stopped
 * and supervised with TESTFR by lib60870 (rules 1, 2). When the started
 * member closes - connection loss, or t1 expired, which lib60870 reports as
 * a closed connection - the next open member is started and runs the
 * initialization of its Init setting (rules 6, 7). activate() performs the
 * manual switch-over of rule 5. There is no automatic switch-back.
 *
 * @package iec104-python
 * @namespace Remote
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "Client.h"
#include "module/ScopedGilRelease.h"
#include "remote/Connection.h"

#include <chrono>
#include <functional>
#include <thread>

using namespace Remote;

namespace {

/// poll until the predicate holds or the time is up, without the GIL
bool waitUntil(const std::function<bool()> &predicate,
               const std::uint_fast32_t timeout_ms) {
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
  while (!predicate()) {
    if (std::chrono::steady_clock::now() >= deadline) {
      return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  return true;
}

} // namespace

void Connection::setRedundancyGroup(std::shared_ptr<RedundancyGroup> group) {
  std::lock_guard<std::mutex> const lock(group_mutex);
  redundancyGroup = std::move(group);
}

std::shared_ptr<RedundancyGroup> Connection::getRedundancyGroup() const {
  std::lock_guard<std::mutex> const lock(group_mutex);
  return redundancyGroup;
}

std::vector<std::shared_ptr<Connection>>
Connection::getRedundancyMembers() const {
  std::vector<std::shared_ptr<Connection>> members;
  if (auto group = getRedundancyGroup()) {
    for (const auto &weak : group->members) {
      if (auto member = weak.lock()) {
        members.push_back(std::move(member));
      }
    }
  }
  return members;
}

bool Connection::claimStart() {
  auto group = getRedundancyGroup();
  if (!group) {
    return true;
  }
  std::lock_guard<std::mutex> const lock(group->mutex);
  auto current = group->started.lock();
  if (current && current.get() != this && current->isOpen()) {
    DEBUG_PRINT(Debug::Connection, "redundancy] Stay stopped, " +
                                       current->getConnectionString() +
                                       " is started: " + getConnectionString());
    return false;
  }
  group->started = shared_from_this();
  return true;
}

void Connection::markStarted() {
  if (auto group = getRedundancyGroup()) {
    std::lock_guard<std::mutex> const lock(group->mutex);
    group->started = shared_from_this();
  }
}

void Connection::failOver() {
  auto group = getRedundancyGroup();
  if (!group) {
    return;
  }
  // the group's client: a member removed by remove_connection() has none
  auto c = group->client.lock();
  if (!c || !c->isRunning()) {
    return; // the client stops: every member closes anyway
  }

  std::shared_ptr<Connection> next;
  {
    std::lock_guard<std::mutex> const lock(group->mutex);
    auto current = group->started.lock();
    if (current && current.get() != this) {
      return; // a stopped member closed, or a switch-over chose another one
    }
    group->started.reset();

    // the next open member after this one, in the order of the group
    const auto count = group->members.size();
    std::size_t self = 0;
    for (std::size_t i = 0; i < count; ++i) {
      if (group->members[i].lock().get() == this) {
        self = i;
        break;
      }
    }
    for (std::size_t step = 1; step < count && !next; ++step) {
      auto member = group->members[(self + step) % count].lock();
      if (member && member.get() != this && member->getClient() &&
          member->isOpen()) {
        next = std::move(member);
      }
    }
    if (next) {
      group->started = next;
    }
  }

  if (!next) {
    DEBUG_PRINT(Debug::Connection, "redundancy] No open member left after " +
                                       getConnectionString() +
                                       ", the next one to open starts");
    return;
  }

  DEBUG_PRINT(Debug::Connection, "redundancy] Switch-over from " +
                                     getConnectionString() + " to " +
                                     next->getConnectionString());
  // STARTDT on the run thread (never on this receive thread); its
  // STARTDT_CON runs the initialization of the member (rule 7)
  std::weak_ptr<Connection> weakNext = next;
  try {
    c->scheduleTask(
        [weakNext]() {
          if (auto member = weakNext.lock()) {
            member->unmute();
          }
        },
        -1);
  } catch (const std::exception &e) {
    std::cerr << "[c104.Connection] redundancy] Cannot schedule switch-over "
                 "to "
              << next->getConnectionString() << ": " << e.what() << std::endl;
  }
}

bool Connection::activate(const std::uint_fast32_t timeout_ms) {
  auto group = getRedundancyGroup();
  if (!group) {
    throw std::invalid_argument(
        "Connection " + getConnectionString() +
        " is not a member of a redundancy group, use unmute() instead");
  }

  refuseWaitInCallback("activate", true);

  Module::ScopedGilRelease const scoped("Connection.activate");
  if (!isOpen()) {
    return false;
  }
  if (isStarted()) {
    markStarted();
    return true;
  }

  // claim the group first: a close of the old member must not fail over
  std::shared_ptr<Connection> previous;
  {
    std::lock_guard<std::mutex> const lock(group->mutex);
    previous = group->started.lock();
    group->started = shared_from_this();
  }

  // rule 5: STOPDT on the started connection, then STARTDT on the new one
  if (previous && previous.get() != this && previous->isOpen()) {
    DEBUG_PRINT(Debug::Connection,
                "activate] Stop " + previous->getConnectionString() +
                    " before starting " + getConnectionString());
    const auto before = previous->stopConfirmations.load();
    if (previous->mute()) {
      // the server closes a connection that is not stopped when another
      // one starts (104 10.7), so a missing STOPDT_CON is no reason to wait
      // longer
      waitUntil(
          [&previous, before]() {
            return previous->stopConfirmations.load() != before ||
                   !previous->isOpen();
          },
          timeout_ms);
    }
  }

  if (!unmute()) {
    return false;
  }
  return waitUntil([this]() { return isStarted() || !isOpen(); }, timeout_ms) &&
         isStarted();
}
