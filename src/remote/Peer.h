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
 * @file Peer.h
 * @brief one connection of a master to a server
 *
 * @package iec104-python
 * @namespace Remote
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#ifndef C104_REMOTE_PEER_H
#define C104_REMOTE_PEER_H

#include <atomic>
#include <cstdint>
#include <string>

#include "types.h"

namespace Remote {

/**
 * @brief Handle of one open connection of a master to a server.
 * @details The server creates it when the connection opens and marks it
 * closed when the connection ends. The lib60870 connection object is reused
 * for the next master, the id is not: a handle never addresses another
 * connection than its own.
 */
class Peer {
public:
  /**
   * @param connection lib60870 connection object
   * @param id identity of this connection at its server
   * @param address peer address as lib60870 prints it ("ip:port")
   */
  Peer(IMasterConnection connection, const std::uint64_t id,
       const std::string &address)
      : connection(connection), id(id) {
    const auto split = address.rfind(':');
    if (split == std::string::npos) {
      ip = address;
    } else {
      ip = address.substr(0, split);
      try {
        const auto number = std::stoul(address.substr(split + 1));
        port = number <= 65535 ? static_cast<std::uint_fast16_t>(number) : 0;
      } catch (const std::exception &) {
        port = 0;
      }
    }
    // IPv6 is printed in brackets
    if (ip.size() > 1 && ip.front() == '[' && ip.back() == ']') {
      ip = ip.substr(1, ip.size() - 2);
    }
  }

  IMasterConnection getConnection() const { return connection; }

  std::uint64_t getId() const { return id; }

  const std::string &getIp() const { return ip; }

  std::uint_fast16_t getPort() const { return port; }

  /// @brief the connection is still open
  bool isOpen() const { return open.load(); }

  /// @brief the connection ended, called by the server only
  void markClosed() { open.store(false); }

  std::string toString() const {
    return "<104.Peer ip=" + ip + ", port=" + std::to_string(port) +
           ", is_open=" + (isOpen() ? "True" : "False") + ">";
  }

private:
  IMasterConnection const connection;
  std::uint64_t const id;
  std::string ip;
  std::uint_fast16_t port{0};
  std::atomic_bool open{true};
};

} // namespace Remote

#endif // C104_REMOTE_PEER_H
