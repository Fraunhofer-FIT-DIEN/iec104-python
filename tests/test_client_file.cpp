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
 * @file test_client_file.cpp
 * @brief file download of a client connection against a peer that breaks the
 * sequence of IEC 60870-5-104 7.11, and monitor frames a client refuses
 *
 * @package iec104-python
 * @namespace tests
 *
 */

#include <catch2/catch_test_macros.hpp>

#include <pybind11/embed.h>
#include <pybind11/pybind11.h>

#include <atomic>
#include <chrono>
#include <functional>
#include <thread>

#include <cs104_slave.h>

#include "Client.h"
#include "object/DataPoint.h"
#include "object/Station.h"
#include "remote/Connection.h"
#include "remote/FileTransferError.h"

namespace py = pybind11;

namespace {

bool waitFor(const std::function<bool()> &predicate, const int ms = 8000) {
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

/// a lib60870 server that answers a file selection with a broken sequence,
/// chosen by the name of the file
struct RogueServer {
  CS104_Slave slave = nullptr;
  std::atomic_int deactivations{0};
  std::atomic_int aborts{0};

  static void reply(IMasterConnection connection, CS101_ASDU request,
                    InformationObject io) {
    auto *params = IMasterConnection_getApplicationLayerParameters(connection);
    CS101_ASDU asdu =
        CS101_ASDU_create(params, false, CS101_COT_FILE_TRANSFER, 0,
                          CS101_ASDU_getCA(request), false, false);
    CS101_ASDU_addInformationObject(asdu, io);
    IMasterConnection_sendASDU(connection, asdu);
    InformationObject_destroy(io);
    CS101_ASDU_destroy(asdu);
  }

  static void section(IMasterConnection connection, CS101_ASDU request,
                      const int ioa, const uint16_t nof) {
    uint8_t octets[4] = {'a', 'b', 'c', 'd'};
    reply(connection, request,
          reinterpret_cast<InformationObject>(
              FileSegment_create(nullptr, ioa, nof, 1, octets, 4)));
    // wrong checksum
    reply(connection, request,
          reinterpret_cast<InformationObject>(
              FileLastSegmentOrSection_create(nullptr, ioa, nof, 1, 3, 1)));
  }

  static bool handler(void *parameter, IMasterConnection connection,
                      CS101_ASDU asdu) {
    auto *self = static_cast<RogueServer *>(parameter);
    const auto type = CS101_ASDU_getTypeID(asdu);
    auto *io = CS101_ASDU_getElement(asdu, 0);
    if (!io) {
      return true;
    }
    const int ioa = InformationObject_getObjectAddress(io);
    if (type == F_FR_NA_1) {
      // the client announces a file (upload)
      const auto nof = FileReady_getNOF(reinterpret_cast<FileReady>(io));
      if (nof == 12) {
        reply(connection, asdu,
              reinterpret_cast<InformationObject>(
                  FileCallOrSelect_create(nullptr, ioa, nof, 0, 3)));
      } else if (nof > 12) {
        reply(connection, asdu,
              reinterpret_cast<InformationObject>(
                  FileCallOrSelect_create(nullptr, ioa, nof, 0, 2)));
      }
    } else if (type == F_SR_NA_1) {
      // nof 13: the wrong section is called
      const auto nof = SectionReady_getNOF(reinterpret_cast<SectionReady>(io));
      reply(connection, asdu,
            reinterpret_cast<InformationObject>(FileCallOrSelect_create(
                nullptr, ioa, nof, nof == 13 ? 9 : 1, 6)));
    } else if (type == F_LS_NA_1) {
      auto *last = reinterpret_cast<FileLastSegmentOrSection>(io);
      if (FileLastSegmentOrSection_getLSQ(last) == 2) {
        ++self->aborts;
      } else {
        // every section is refused
        reply(connection, asdu,
              reinterpret_cast<InformationObject>(FileACK_create(
                  nullptr, ioa, FileLastSegmentOrSection_getNOF(last), 1, 4)));
      }
    } else if (type == F_AF_NA_1) {
      auto *ack = reinterpret_cast<FileACK>(io);
      const auto nof = FileACK_getNOF(ack);
      if ((FileACK_getAFQ(ack) & 0x0F) == 4) {
        // section refused: the same broken section again
        section(connection, asdu, ioa, nof);
      }
    } else if (type == F_SC_NA_1) {
      auto *sc = reinterpret_cast<FileCallOrSelect>(io);
      const auto nof = FileCallOrSelect_getNOF(sc);
      uint8_t octets[4] = {'a', 'b', 'c', 'd'};
      switch (FileCallOrSelect_getSCQ(sc) & 0x0F) {
      case 1: // select: a file of four octets is ready
        reply(connection, asdu,
              reinterpret_cast<InformationObject>(
                  FileReady_create(nullptr, ioa, nof, 4, true)));
        break;
      case 2: // call file
        switch (nof) {
        case 1: // not ready, then a section out of order
          reply(connection, asdu,
                reinterpret_cast<InformationObject>(
                    SectionReady_create(nullptr, ioa, nof, 1, 4, true)));
          reply(connection, asdu,
                reinterpret_cast<InformationObject>(
                    SectionReady_create(nullptr, ioa, nof, 2, 4, false)));
          break;
        case 2: // a segment without a called section
          reply(connection, asdu,
                reinterpret_cast<InformationObject>(
                    FileSegment_create(nullptr, ioa, nof, 1, octets, 4)));
          break;
        case 3: // the server gives up
          reply(
              connection, asdu,
              reinterpret_cast<InformationObject>(
                  FileLastSegmentOrSection_create(nullptr, ioa, nof, 0, 2, 0)));
          break;
        case 4: // a section whose checksum never fits
          reply(connection, asdu,
                reinterpret_cast<InformationObject>(
                    SectionReady_create(nullptr, ioa, nof, 1, 4, false)));
          break;
        case 5: // last section although nothing was transferred
          reply(
              connection, asdu,
              reinterpret_cast<InformationObject>(
                  FileLastSegmentOrSection_create(nullptr, ioa, nof, 0, 1, 0)));
          break;
        default: // last segment without a section
          reply(
              connection, asdu,
              reinterpret_cast<InformationObject>(
                  FileLastSegmentOrSection_create(nullptr, ioa, nof, 1, 3, 0)));
          break;
        }
        break;
      case 3:
        ++self->deactivations;
        break;
      case 6:
        section(connection, asdu, ioa, nof);
        break;
      default:
        break;
      }
    }
    InformationObject_destroy(io);
    return true;
  }

  explicit RogueServer(const int port) {
    slave = CS104_Slave_create(10, 10);
    CS104_Slave_setLocalAddress(slave, "127.0.0.1");
    CS104_Slave_setLocalPort(slave, port);
    CS104_Slave_setASDUHandler(slave, &RogueServer::handler, this);
    CS104_Slave_start(slave);
    REQUIRE(CS104_Slave_isRunning(slave));
  }

  /// a monitor frame of station 5
  void send(const CS101_CauseOfTransmission cot, InformationObject io) const {
    auto *params = CS104_Slave_getAppLayerParameters(slave);
    CS101_ASDU asdu = CS101_ASDU_create(params, false, cot, 0, 5, false, false);
    CS101_ASDU_addInformationObject(asdu, io);
    CS104_Slave_enqueueASDU(slave, asdu);
    InformationObject_destroy(io);
    CS101_ASDU_destroy(asdu);
  }

  ~RogueServer() {
    py::gil_scoped_release const release;
    CS104_Slave_stop(slave);
    CS104_Slave_destroy(slave);
  }
};

} // namespace

TEST_CASE("F2: a download ends when the server breaks the sequence",
          "[client][file]") {
  const int port = 26331;
  RogueServer server(port);
  auto client = Client::create(50, 10000);
  auto connection = client->addConnection("127.0.0.1", port, INIT_NONE);
  connection->addStation(5);
  REQUIRE_NOTHROW(client->start());
  REQUIRE(waitFor([&connection]() { return connection->isStarted(); }));

  for (const int nof : {1, 2, 3, 4, 5, 6}) {
    INFO("file " << nof);
    REQUIRE_THROWS_AS(connection->readFile(5, 100, nof, 2000),
                      Remote::FileTransferError);
  }
  // unexpected section, segment, twice the checksum, last segment: the client
  // deactivates the file
  REQUIRE(waitFor([&server]() { return server.deactivations.load() >= 4; }));
  REQUIRE(connection->isStarted());
  client->stop();
}

TEST_CASE("F2: an upload ends when the server refuses or breaks the sequence",
          "[client][file]") {
  const int port = 26333;
  RogueServer server(port);
  auto client = Client::create(50, 10000);
  auto connection = client->addConnection("127.0.0.1", port, INIT_NONE);
  connection->addStation(5);
  REQUIRE_NOTHROW(client->start());
  REQUIRE(waitFor([&connection]() { return connection->isStarted(); }));

  const std::vector<std::string> sections{"abcd"};
  // no answer within the supervision time
  REQUIRE_FALSE(connection->writeFile(5, 100, 11, sections, 300));
  // the server deactivates the file
  REQUIRE_FALSE(connection->writeFile(5, 100, 12, sections, 2000));
  REQUIRE(server.aborts.load() == 0);
  // the server calls a section that was not announced
  REQUIRE_FALSE(connection->writeFile(5, 100, 13, sections, 2000));
  REQUIRE(waitFor([&server]() { return server.aborts.load() == 1; }));
  // the server refuses the section twice
  REQUIRE_FALSE(connection->writeFile(5, 100, 14, sections, 2000));
  REQUIRE(waitFor([&server]() { return server.aborts.load() == 2; }));
  // delete and log query without an answer
  REQUIRE_FALSE(connection->deleteFile(5, 100, 1, 300));
  REQUIRE_FALSE(
      connection->queryLog(5, 100, 1, std::nullopt, std::nullopt, 300));
  REQUIRE(connection->isStarted());
  client->stop();
}

TEST_CASE("Monitor frames a client does not accept", "[client][connection]") {
  const int port = 26332;
  RogueServer server(port);
  auto client = Client::create(50, 10000);
  auto connection = client->addConnection("127.0.0.1", port, INIT_NONE);
  auto station = connection->addStation(5);
  auto point = station->addPoint(11, IEC60870_5_TypeID::M_SP_NA_1);
  REQUIRE_NOTHROW(client->start());
  REQUIRE(waitFor([&connection]() { return connection->isStarted(); }));

  const auto parameter = [](const int ioa) {
    return reinterpret_cast<InformationObject>(
        ParameterNormalizedValue_create(nullptr, ioa, 0.5f, 1));
  };
  // a parameter confirmation for an unknown object and for an object of
  // another type: dropped, no point appears
  server.send(CS101_COT_ACTIVATION_CON, parameter(77));
  server.send(CS101_COT_ACTIVATION_CON, parameter(11));
  // a single point with a cause of control direction is still accepted
  server.send(CS101_COT_ACTIVATION,
              reinterpret_cast<InformationObject>(SinglePointInformation_create(
                  nullptr, 11, true, IEC60870_QUALITY_GOOD)));
  REQUIRE(waitFor([&point]() { return std::get<bool>(point->getValue()); }));
  REQUIRE(station->getPoint(77) == nullptr);
  // an interrogated parameter for an unknown object creates the point, as
  // the default on_new_point does for monitored information
  server.send(CS101_COT_INTERROGATED_BY_STATION, parameter(78));
  REQUIRE(waitFor([&station]() { return station->getPoint(78) != nullptr; }));
  REQUIRE(station->getPoint(78)->getType() == IEC60870_5_TypeID::P_ME_NA_1);
  REQUIRE(point->getType() == IEC60870_5_TypeID::M_SP_NA_1);
  REQUIRE(connection->isStarted());
  client->stop();
}
