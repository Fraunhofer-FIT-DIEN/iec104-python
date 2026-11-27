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
 * @file test_api_gaps.cpp
 * @brief local address of a client connection, queued message count,
 * transmit buffer and IPv6 literals (V3 plan G3)
 *
 * @package iec104-python
 * @namespace
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include <catch2/catch_test_macros.hpp>

#include <pybind11/embed.h>
#include <pybind11/pybind11.h>

#include <atomic>
#include <chrono>
#include <functional>
#include <string>
#include <thread>

#include "Client.h"
#include "Server.h"
#include "object/DataPoint.h"
#include "object/Station.h"
#include "remote/Connection.h"

#include <hal_socket.h>

namespace py = pybind11;

namespace {

bool waitFor(const std::function<bool()> &predicate, const int ms = 5000) {
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
  while (std::chrono::steady_clock::now() < deadline) {
    if (predicate()) {
      return true;
    }
    py::gil_scoped_release const release;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return predicate();
}

/// a peer that confirms STARTDT and never acknowledges an I frame
class SilentServer {
public:
  explicit SilentServer(const int port) {
    socket = TcpServerSocket_create("127.0.0.1", port);
    REQUIRE(socket != nullptr);
    ServerSocket_listen(socket);
    worker = std::thread([this]() { run(); });
  }

  ~SilentServer() {
    stop = true;
    worker.join();
    if (peer) {
      Socket_destroy(peer);
    }
    ServerSocket_destroy(socket);
  }

  std::atomic_int iFrames{0};

private:
  void run() {
    uint8_t buffer[260];
    std::size_t filled = 0;
    while (!stop) {
      if (!peer) {
        peer = ServerSocket_accept(socket);
      } else {
        const int read = Socket_read(peer, buffer + filled,
                                     static_cast<int>(sizeof(buffer) - filled));
        if (read > 0) {
          filled += read;
        }
        // complete APDUs: 0x68, length, control field...
        while (filled >= 2 && filled >= std::size_t(buffer[1]) + 2) {
          const std::size_t size = std::size_t(buffer[1]) + 2;
          if ((buffer[2] & 0x01) == 0) {
            ++iFrames;
          } else if (buffer[2] == 0x07) {
            uint8_t con[] = {0x68, 0x04, 0x0b, 0x00, 0x00, 0x00};
            Socket_write(peer, con, sizeof(con));
          }
          std::memmove(buffer, buffer + size, filled - size);
          filled -= size;
        }
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
  }

  ServerSocket socket = nullptr;
  Socket peer = nullptr;
  std::atomic_bool stop{false};
  std::thread worker;
};

} // namespace

TEST_CASE("G3: IPv6 literals are refused", "[api][g3]") {
  // lib60870 opens IPv4 TCP sockets only (AF_INET)
  REQUIRE_THROWS_AS(Server::create("::1", 26320), std::invalid_argument);
  REQUIRE_THROWS_AS(Server::create("::", 26320), std::invalid_argument);
  auto client = Client::create(50, 10000);
  REQUIRE_THROWS_AS(client->addConnection("::1", 26320), std::invalid_argument);
  REQUIRE_THROWS_AS(client->addConnection("[::1]", 26320),
                    std::invalid_argument);
  REQUIRE_THROWS_AS(
      client->addConnection("127.0.0.1", 26320, INIT_NONE, "::1", 0),
      std::invalid_argument);
}

TEST_CASE("G3: local address of a client connection", "[api][g3]") {
  const uint_fast16_t port = 26321;
  py::exec(R"(
import c104
_g3_peers = []
def _g3_on_connect(server: c104.Server, ip: str) -> bool:
    _g3_peers.append(ip)
    return True
)");
  auto server = Server::create("0.0.0.0", port, 50);
  py::object cb = py::module_::import("__main__").attr("_g3_on_connect");
  server->setOnConnectCallback(cb);
  REQUIRE_NOTHROW(server->start());

  auto client = Client::create(50, 10000);
  REQUIRE_THROWS_AS(
      client->addConnection("127.0.0.1", port, INIT_NONE, "localhost", 0),
      std::invalid_argument);
  REQUIRE_THROWS_AS(
      client->addConnection("127.0.0.1", port, INIT_NONE, "300.0.0.1", 0),
      std::invalid_argument);
  auto plain = client->addConnection("127.0.0.3", port, INIT_NONE);
  REQUIRE(plain->getLocalIP().empty());
  REQUIRE(plain->getLocalPort() == 0);
  auto bound =
      client->addConnection("127.0.0.1", port, INIT_NONE, "127.0.0.2", 0);
  REQUIRE(bound != nullptr);
  REQUIRE(bound->getLocalIP() == "127.0.0.2");
  REQUIRE_FALSE(bound->isTransmitBufferFull()); // closed

  REQUIRE_NOTHROW(client->start());
  REQUIRE(waitFor([&]() { return bound->isOpen() && plain->isOpen(); }));
  // the server accepts after the client saw the TCP connection open
  REQUIRE(waitFor([]() {
    return py::len(py::module_::import("__main__").attr("_g3_peers")) == 2;
  }));
  {
    py::list peers = py::module_::import("__main__").attr("_g3_peers");
    std::vector<std::string> ips;
    for (const auto &peer : peers) {
      ips.push_back(peer.cast<std::string>());
      UNSCOPED_INFO("peer " << ips.back());
    }
    // the server sees the bound address; the unbound connection gets the
    // source address the system chooses for the loopback (127.0.0.1)
    REQUIRE(std::find(ips.begin(), ips.end(), "127.0.0.2") != ips.end());
    REQUIRE(std::find(ips.begin(), ips.end(), "127.0.0.1") != ips.end());
  }
  // only before the first connect
  REQUIRE_THROWS_AS(bound->setLocalAddress("127.0.0.4", 0), std::runtime_error);
  client->stop();
  server->stop();
}

TEST_CASE("G3: transmit buffer full after k unacknowledged I frames",
          "[api][g3]") {
  const uint_fast16_t port = 26322;
  SilentServer peer(port);
  auto client = Client::create(50, 10000);
  auto connection = client->addConnection("127.0.0.1", port, INIT_NONE);
  connection->getParameters()->setReceiveWindowSize(1);
  connection->getParameters()->setSendWindowSize(2);
  REQUIRE_NOTHROW(client->start());
  REQUIRE(waitFor([&]() { return connection->isStarted(); }));
  REQUIRE_FALSE(connection->isTransmitBufferFull());
  connection->interrogation(1, CS101_COT_ACTIVATION, QOI_STATION, false);
  connection->interrogation(1, CS101_COT_ACTIVATION, QOI_STATION, false);
  REQUIRE(waitFor([&]() { return peer.iFrames.load() == 2; }));
  REQUIRE(connection->isTransmitBufferFull());
  client->stop();
  REQUIRE_FALSE(connection->isTransmitBufferFull());
}

TEST_CASE("G3: queued message count of the group event buffers",
          "[api][g3][redundancy]") {
  {
    auto server = Server::create("127.0.0.1", 26323, 50, 10000, 0, nullptr,
                                 CS104_MODE_SINGLE_REDUNDANCY_GROUP);
    auto point =
        server->addStation(5)->addPoint(11, IEC60870_5_TypeID::M_SP_NA_1);
    REQUIRE(server->getQueuedMessageCount() == 0); // before start
    server->setAutoEndOfInitialization(false);
    REQUIRE_NOTHROW(server->start());
    REQUIRE(server->transmit(point, CS101_COT_SPONTANEOUS));
    REQUIRE(server->transmit(point, CS101_COT_SPONTANEOUS));
    REQUIRE(server->transmit(point, CS101_COT_SPONTANEOUS));
    REQUIRE(server->getQueuedMessageCount() == 3);
    server->stop();
  }
  {
    auto server = Server::create("127.0.0.1", 26324, 50, 10000, 0, nullptr,
                                 CS104_MODE_MULTIPLE_REDUNDANCY_GROUPS);
    server->addRedundancyGroup("a", {"127.0.0.2"});
    server->addRedundancyGroup("b", {"127.0.0.3"});
    auto point =
        server->addStation(5)->addPoint(11, IEC60870_5_TypeID::M_SP_NA_1);
    server->setAutoEndOfInitialization(false);
    REQUIRE_NOTHROW(server->start());
    REQUIRE(server->transmit(point, CS101_COT_SPONTANEOUS));
    // one copy per group
    REQUIRE(server->getQueuedMessageCount() == 2);
    server->stop();
  }
  {
    auto server = Server::create("127.0.0.1", 26325);
    REQUIRE_NOTHROW(server->start());
    REQUIRE(server->getQueuedMessageCount() == 0);
    server->stop();
  }
}
