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
 * @file test_server_file.cpp
 * @brief frame-level tests of the server file transfer (V3 plan F1)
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

#include <chrono>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "Server.h"
#include "object/Station.h"

#include <cs104_connection.h>

namespace py = pybind11;

namespace {

struct Frame {
  int type;
  int cot;
  bool negative;
  bool sequence;
  int elements;
  std::vector<uint8_t> payload;

  [[nodiscard]] int u16(const std::size_t at) const {
    return payload.at(at) | (payload.at(at + 1) << 8);
  }
  [[nodiscard]] int u24(const std::size_t at) const {
    return payload.at(at) | (payload.at(at + 1) << 8) |
           (payload.at(at + 2) << 16);
  }
};

struct Peer {
  std::mutex mutex;
  std::vector<Frame> frames;
  CS104_Connection con = nullptr;

  static bool handler(void *parameter, int, CS101_ASDU asdu) {
    auto *self = static_cast<Peer *>(parameter);
    const uint8_t *payload = CS101_ASDU_getPayload(asdu);
    Frame frame{static_cast<int>(CS101_ASDU_getTypeID(asdu)),
                static_cast<int>(CS101_ASDU_getCOT(asdu)),
                CS101_ASDU_isNegative(asdu),
                CS101_ASDU_isSequence(asdu),
                CS101_ASDU_getNumberOfElements(asdu),
                std::vector<uint8_t>(
                    payload, payload + CS101_ASDU_getPayloadSize(asdu))};
    std::lock_guard<std::mutex> const lock(self->mutex);
    self->frames.push_back(std::move(frame));
    return true;
  }

  void connect(const uint_fast16_t port) {
    con = CS104_Connection_create("127.0.0.1", port);
    CS104_Connection_setASDUReceivedHandler(con, &Peer::handler, this);
    bool connected = false;
    {
      py::gil_scoped_release const release;
      connected = CS104_Connection_connect(con);
    }
    REQUIRE(connected);
    CS104_Connection_sendStartDT(con);
  }

  ~Peer() {
    if (con) {
      py::gil_scoped_release const release;
      CS104_Connection_destroy(con);
    }
  }

  /// wait for at least n frames (or the time), then take all of them
  std::vector<Frame> take(const std::size_t n, const int ms = 3000) {
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
    while (std::chrono::steady_clock::now() < deadline) {
      {
        std::lock_guard<std::mutex> const lock(mutex);
        if (frames.size() >= n) {
          break;
        }
      }
      py::gil_scoped_release const release;
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    {
      // a short settle: nothing more may follow
      py::gil_scoped_release const release;
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    std::lock_guard<std::mutex> const lock(mutex);
    auto out = frames;
    frames.clear();
    return out;
  }

  void send(const CS101_CauseOfTransmission cot, const int ca,
            InformationObject io, const bool negative = false) {
    auto *params = CS104_Connection_getAppLayerParameters(con);
    CS101_ASDU asdu =
        CS101_ASDU_create(params, false, cot, 0, ca, false, negative);
    CS101_ASDU_addInformationObject(asdu, io);
    CS104_Connection_sendASDU(con, asdu);
    InformationObject_destroy(io);
    CS101_ASDU_destroy(asdu);
  }
};

InformationObject select(const int ioa, const int nof, const int nos,
                         const int scq) {
  return reinterpret_cast<InformationObject>(
      FileCallOrSelect_create(nullptr, ioa, nof, nos, scq));
}
InformationObject ack(const int ioa, const int nof, const int nos,
                      const int afq) {
  return reinterpret_cast<InformationObject>(
      FileACK_create(nullptr, ioa, nof, nos, afq));
}

uint8_t sum(const std::string &data) {
  uint8_t s = 0;
  for (const auto c : data) {
    s = static_cast<uint8_t>(s + static_cast<uint8_t>(c));
  }
  return s;
}

void definePythonCallbacks() {
  py::exec(R"(
import c104
_file_log = []
_file_sections = [bytes(range(256)) * 2 + bytes(88), b"0123456789"]
_file_raise = False

def _file_request(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int) -> list[bytes] | None:
    _file_log.append(("request", io_address, name_of_file))
    if _file_raise:
        raise RuntimeError("boom")
    if name_of_file == 9:
        return None
    if name_of_file == 2:
        return []
    return _file_sections

def _file_announced(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int, length: int) -> bool:
    _file_log.append(("announced", io_address, name_of_file, length))
    return name_of_file != 9

def _file_received(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int, sections: list[bytes]) -> c104.ResponseState:
    _file_log.append(("received", io_address, name_of_file, sections))
    return c104.ResponseState.SUCCESS

def _file_directory(server: c104.Server, station: c104.Station, io_address: int) -> list[c104.FileInfo]:
    return [c104.FileInfo(100, 1, 610), c104.FileInfo(101, 2, 0, is_directory=True), c104.FileInfo(200, 3, 5, status=7)]

def _file_delete(server: c104.Server, station: c104.Station, io_address: int, name_of_file: int) -> bool:
    _file_log.append(("delete", io_address, name_of_file))
    return name_of_file == 1
)");
}

std::shared_ptr<Server> fileServer(const uint_fast16_t port) {
  definePythonCallbacks();
  auto server = Server::create("127.0.0.1", port, 50, 10000, 8);
  server->setAutoEndOfInitialization(false); // raw peer: no M_EI_NA_1 (D8)
  server->addStation(5);
  server->setFileTransferEnabled(true);
  py::module_ main = py::module_::import("__main__");
  for (const auto &[name, set] :
       std::vector<std::pair<const char *, std::function<void(py::object &)>>>{
           {"_file_request",
            [&](py::object &cb) { server->setOnFileRequestCallback(cb); }},
           {"_file_announced",
            [&](py::object &cb) { server->setOnFileAnnouncedCallback(cb); }},
           {"_file_received",
            [&](py::object &cb) { server->setOnFileReceivedCallback(cb); }},
           {"_file_directory",
            [&](py::object &cb) { server->setOnFileDirectoryCallback(cb); }},
           {"_file_delete",
            [&](py::object &cb) { server->setOnFileDeleteCallback(cb); }}}) {
    py::object cb = main.attr(name);
    set(cb);
  }
  REQUIRE_NOTHROW(server->start());
  return server;
}

py::list fileLog() { return py::module_::import("__main__").attr("_file_log"); }

} // namespace

TEST_CASE("F1: file transfer disabled by default",
          "[server][file][conformance]") {
  const uint_fast16_t port = 26230;
  auto server = Server::create("127.0.0.1", port, 50, 10000, 8);
  server->setAutoEndOfInitialization(false);
  server->addStation(5);
  REQUIRE_FALSE(server->isFileTransferEnabled());
  REQUIRE(server->getMaxFileSize() == 1048576);
  REQUIRE(server->getMaxFileSections() == 255);
  REQUIRE(server->getFileTransferTimeout_ms() == 3000);
  REQUIRE_THROWS_AS(server->setMaxFileSize(16777216), std::invalid_argument);
  REQUIRE_THROWS_AS(server->setMaxFileSections(0), std::invalid_argument);
  REQUIRE_NOTHROW(server->start());
  Peer peer;
  peer.connect(port);
  {
    py::gil_scoped_release const release;
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
  }
  peer.send(CS101_COT_FILE_TRANSFER, 5, select(100, 1, 0, 1));
  auto f = peer.take(1);
  REQUIRE(f.size() == 1);
  REQUIRE(f[0].type == F_SC_NA_1);
  REQUIRE(f[0].cot == CS101_COT_UNKNOWN_TYPE_ID);
  REQUIRE(f[0].negative);
  server->stop();
}

TEST_CASE("F1: file download in monitor direction",
          "[server][file][conformance]") {
  const uint_fast16_t port = 26231;
  auto server = fileServer(port);
  Peer peer;
  peer.connect(port);
  {
    py::gil_scoped_release const release;
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
  }
  py::list sections = py::module_::import("__main__").attr("_file_sections");
  const auto first = sections[0].cast<std::string>();
  const auto second = sections[1].cast<std::string>();

  // select: file ready with the length of the file
  peer.send(CS101_COT_FILE_TRANSFER, 5, select(100, 1, 0, 1));
  auto f = peer.take(1);
  REQUIRE(f.size() == 1);
  REQUIRE(f[0].type == F_FR_NA_1);
  REQUIRE(f[0].cot == CS101_COT_FILE_TRANSFER);
  REQUIRE(f[0].u24(0) == 100);
  REQUIRE(f[0].u16(3) == 1);
  REQUIRE(f[0].u24(5) == static_cast<int>(first.size() + second.size()));
  REQUIRE((f[0].payload[8] & 0x80) == 0); // positive

  // a foreign connection cannot advance the transfer
  {
    Peer foreign;
    foreign.connect(port);
    {
      py::gil_scoped_release const release;
      std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    foreign.send(CS101_COT_FILE_TRANSFER, 5, select(100, 1, 0, 2));
    auto g = foreign.take(1);
    REQUIRE(g.size() == 1);
    REQUIRE(g[0].type == F_SC_NA_1);
    REQUIRE(g[0].negative);
  }
  REQUIRE(peer.take(0, 0).empty());

  // call file: section 1 ready
  peer.send(CS101_COT_FILE_TRANSFER, 5, select(100, 1, 0, 2));
  f = peer.take(1);
  REQUIRE(f.size() == 1);
  REQUIRE(f[0].type == F_SR_NA_1);
  REQUIRE(f[0].payload[5] == 1);
  REQUIRE(f[0].u24(6) == static_cast<int>(first.size()));

  // a wrong section call is refused
  peer.send(CS101_COT_FILE_TRANSFER, 5, select(100, 1, 2, 6));
  f = peer.take(1);
  REQUIRE(f.size() == 1);
  REQUIRE(f[0].negative);

  // call section 1: segments, then last segment with the section checksum
  const auto receiveSection = [&](const int nos, const std::string &expected) {
    peer.send(CS101_COT_FILE_TRANSFER, 5, select(100, 1, nos, 6));
    const int maxSegment = FileSegment_GetMaxDataSize(
        CS104_Connection_getAppLayerParameters(peer.con));
    const std::size_t segments =
        (expected.size() + static_cast<std::size_t>(maxSegment) - 1) /
        static_cast<std::size_t>(maxSegment);
    auto frames = peer.take(segments + 1);
    REQUIRE(frames.size() == segments + 1);
    std::string data;
    for (std::size_t i = 0; i < segments; ++i) {
      REQUIRE(frames[i].type == F_SG_NA_1);
      REQUIRE(frames[i].payload[5] == nos);
      const int length = frames[i].payload[6];
      REQUIRE(length <= maxSegment);
      data.append(frames[i].payload.begin() + 7,
                  frames[i].payload.begin() + 7 + length);
    }
    REQUIRE(data == expected);
    REQUIRE(frames.back().type == F_LS_NA_1);
    REQUIRE(frames.back().payload[6] == 3); // LSQ section
    REQUIRE(frames.back().payload[7] == sum(expected));
  };
  receiveSection(1, first);

  // a negative section ack: the same section is offered again
  peer.send(CS101_COT_FILE_TRANSFER, 5, ack(100, 1, 1, 4));
  f = peer.take(1);
  REQUIRE(f.size() == 1);
  REQUIRE(f[0].type == F_SR_NA_1);
  REQUIRE(f[0].payload[5] == 1);
  receiveSection(1, first);

  // positive: section 2
  peer.send(CS101_COT_FILE_TRANSFER, 5, ack(100, 1, 1, 3));
  f = peer.take(1);
  REQUIRE(f.size() == 1);
  REQUIRE(f[0].type == F_SR_NA_1);
  REQUIRE(f[0].payload[5] == 2);
  receiveSection(2, second);

  // last section with the file checksum
  peer.send(CS101_COT_FILE_TRANSFER, 5, ack(100, 1, 2, 3));
  f = peer.take(1);
  REQUIRE(f.size() == 1);
  REQUIRE(f[0].type == F_LS_NA_1);
  REQUIRE(f[0].payload[6] == 1);
  REQUIRE(f[0].payload[7] == sum(first + second));
  peer.send(CS101_COT_FILE_TRANSFER, 5, ack(100, 1, 0, 1));
  REQUIRE(peer.take(1, 300).empty());

  // an empty file: no section, the last section right away
  peer.send(CS101_COT_FILE_TRANSFER, 5, select(100, 2, 0, 1));
  f = peer.take(1);
  REQUIRE(f.size() == 1);
  REQUIRE(f[0].type == F_FR_NA_1);
  REQUIRE(f[0].u24(5) == 0);
  peer.send(CS101_COT_FILE_TRANSFER, 5, select(100, 2, 0, 2));
  f = peer.take(1);
  REQUIRE(f.size() == 1);
  REQUIRE(f[0].type == F_LS_NA_1);
  REQUIRE(f[0].payload[6] == 1);
  REQUIRE(f[0].payload[7] == 0);
  peer.send(CS101_COT_FILE_TRANSFER, 5, ack(100, 2, 0, 1));
  REQUIRE(peer.take(1, 300).empty());

  // refused by the callback (None) and by a raising callback
  peer.send(CS101_COT_FILE_TRANSFER, 5, select(100, 9, 0, 1));
  f = peer.take(1);
  REQUIRE(f.size() == 1);
  REQUIRE(f[0].type == F_FR_NA_1);
  REQUIRE((f[0].payload[8] & 0x80) != 0);
  py::module_::import("__main__").attr("_file_raise") = true;
  peer.send(CS101_COT_FILE_TRANSFER, 5, select(100, 1, 0, 1));
  f = peer.take(1);
  REQUIRE(f.size() == 1);
  REQUIRE((f[0].payload[8] & 0x80) != 0);
  py::module_::import("__main__").attr("_file_raise") = false;

  // delete: positive or negative file ready
  peer.send(CS101_COT_FILE_TRANSFER, 5, select(100, 1, 0, 4));
  f = peer.take(1);
  REQUIRE(f.size() == 1);
  REQUIRE((f[0].payload[8] & 0x80) == 0);
  peer.send(CS101_COT_FILE_TRANSFER, 5, select(100, 3, 0, 4));
  f = peer.take(1);
  REQUIRE(f.size() == 1);
  REQUIRE((f[0].payload[8] & 0x80) != 0);

  // unknown station
  peer.send(CS101_COT_FILE_TRANSFER, 9, select(100, 1, 0, 1));
  f = peer.take(1);
  REQUIRE(f.size() == 1);
  REQUIRE(f[0].cot == CS101_COT_UNKNOWN_CA);

  server->stop();
}

TEST_CASE("F1: file upload in control direction",
          "[server][file][conformance]") {
  const uint_fast16_t port = 26232;
  auto server = fileServer(port);
  Peer peer;
  peer.connect(port);
  {
    py::gil_scoped_release const release;
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
  }
  fileLog().attr("clear")();
  const std::string first(300, 'a');
  const std::string second = "tail";
  const auto announce = [&](const int nof, const int length) {
    peer.send(CS101_COT_FILE_TRANSFER, 5,
              reinterpret_cast<InformationObject>(
                  FileReady_create(nullptr, 100, nof, length, true)));
  };
  const auto sectionReady = [&](const int nof, const int nos,
                                const int length) {
    peer.send(CS101_COT_FILE_TRANSFER, 5,
              reinterpret_cast<InformationObject>(
                  SectionReady_create(nullptr, 100, nof, nos, length, false)));
  };
  const auto segments = [&](const int nof, const int nos,
                            const std::string &data) {
    std::size_t offset = 0;
    while (offset < data.size()) {
      const auto size = std::min<std::size_t>(200, data.size() - offset);
      std::string part = data.substr(offset, size);
      peer.send(CS101_COT_FILE_TRANSFER, 5,
                reinterpret_cast<InformationObject>(
                    FileSegment_create(nullptr, 100, nof, nos,
                                       reinterpret_cast<uint8_t *>(part.data()),
                                       static_cast<uint8_t>(size))));
      offset += size;
    }
  };
  const auto last = [&](const int nof, const int nos, const int lsq,
                        const int chs) {
    peer.send(
        CS101_COT_FILE_TRANSFER, 5,
        reinterpret_cast<InformationObject>(
            FileLastSegmentOrSection_create(nullptr, 100, nof, nos, lsq, chs)));
  };

  announce(1, static_cast<int>(first.size() + second.size()));
  auto f = peer.take(1);
  REQUIRE(f.size() == 1);
  REQUIRE(f[0].type == F_SC_NA_1);
  REQUIRE(f[0].payload[6] == 2); // call file

  sectionReady(1, 1, static_cast<int>(first.size()));
  f = peer.take(1);
  REQUIRE(f.size() == 1);
  REQUIRE(f[0].type == F_SC_NA_1);
  REQUIRE(f[0].payload[5] == 1);
  REQUIRE(f[0].payload[6] == 6); // call section

  // a wrong section checksum: negative ack, the section may come again
  segments(1, 1, first);
  last(1, 1, 3, sum(first) + 1);
  f = peer.take(1);
  REQUIRE(f.size() == 1);
  REQUIRE(f[0].type == F_AF_NA_1);
  REQUIRE((f[0].payload[6] & 0x0F) == 4);
  REQUIRE((f[0].payload[6] >> 4) == 2);
  sectionReady(1, 1, static_cast<int>(first.size()));
  REQUIRE(peer.take(1).size() == 1);
  segments(1, 1, first);
  last(1, 1, 3, sum(first));
  f = peer.take(1);
  REQUIRE(f.size() == 1);
  REQUIRE(f[0].payload[6] == 3); // positive section ack

  sectionReady(1, 2, static_cast<int>(second.size()));
  REQUIRE(peer.take(1).size() == 1);
  segments(1, 2, second);
  last(1, 2, 3, sum(second));
  f = peer.take(1);
  REQUIRE(f.size() == 1);
  REQUIRE(f[0].payload[6] == 3);

  last(1, 0, 1, sum(first + second));
  f = peer.take(1);
  REQUIRE(f.size() == 1);
  REQUIRE(f[0].type == F_AF_NA_1);
  REQUIRE(f[0].payload[6] == 1); // positive file ack
  py::list log = fileLog();
  REQUIRE(py::len(log) == 2);
  py::tuple received = log[1];
  REQUIRE(received[0].cast<std::string>() == "received");
  py::list parts = received[3];
  REQUIRE(py::len(parts) == 2);
  REQUIRE(parts[0].cast<std::string>() == first);
  REQUIRE(parts[1].cast<std::string>() == second);

  // refused by the callback, above max_file_size without asking
  announce(9, 10);
  f = peer.take(1);
  REQUIRE(f.size() == 1);
  REQUIRE(f[0].type == F_FR_NA_1);
  REQUIRE((f[0].payload[8] & 0x80) != 0);
  server->setMaxFileSize(100);
  fileLog().attr("clear")();
  announce(1, 101);
  f = peer.take(1);
  REQUIRE(f.size() == 1);
  REQUIRE((f[0].payload[8] & 0x80) != 0);
  REQUIRE(py::len(fileLog()) == 0);

  // more data than the section announced: abort with SCQ 3
  announce(1, 50);
  REQUIRE(peer.take(1).size() == 1);
  sectionReady(1, 1, 50);
  REQUIRE(peer.take(1).size() == 1);
  segments(1, 1, std::string(60, 'x'));
  f = peer.take(1);
  REQUIRE(f.size() == 1);
  REQUIRE(f[0].type == F_SC_NA_1);
  REQUIRE(f[0].payload[6] == 3);

  // a section beyond the announced file: abort
  announce(1, 50);
  REQUIRE(peer.take(1).size() == 1);
  sectionReady(1, 1, 51);
  f = peer.take(1);
  REQUIRE(f.size() == 1);
  REQUIRE(f[0].payload[6] == 3);

  server->stop();
}

TEST_CASE("F1: directory, supervision time, closed connection",
          "[server][file][conformance]") {
  const uint_fast16_t port = 26233;
  auto server = fileServer(port);
  server->setFileTransferTimeout_ms(300);
  Peer peer;
  peer.connect(port);
  {
    py::gil_scoped_release const release;
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
  }

  // directory: one ASDU per run of consecutive addresses, LFD on the last
  peer.send(CS101_COT_REQUEST, 5, select(0, 0, 0, 0));
  auto f = peer.take(2);
  REQUIRE(f.size() == 2);
  REQUIRE(f[0].type == F_DR_TA_1);
  REQUIRE(f[0].cot == CS101_COT_REQUEST);
  REQUIRE(f[0].sequence);
  REQUIRE(f[0].elements == 2);
  REQUIRE(f[0].u24(0) == 100);
  REQUIRE(f[0].u16(3) == 1);
  REQUIRE(f[0].u24(5) == 610);
  REQUIRE(f[0].payload[8] == 0); // SOF: no LFD
  REQUIRE(f[0].u16(16) == 2);
  REQUIRE(f[0].payload[21] == 0x40); // FOR
  REQUIRE(f[1].elements == 1);
  REQUIRE(f[1].u24(0) == 200);
  REQUIRE(f[1].payload[8] == (0x20 | 7)); // LFD + status

  // spontaneous directory
  std::vector<std::shared_ptr<Object::FileInfo>> entries{
      std::make_shared<Object::FileInfo>(300, 1, 1)};
  server->transmitFileDirectory(5, entries);
  f = peer.take(1);
  REQUIRE(f.size() == 1);
  REQUIRE(f[0].cot == CS101_COT_SPONTANEOUS);
  REQUIRE(f[0].payload[8] == 0x20);

  // supervision time: the server aborts its download with LSQ 2
  peer.send(CS101_COT_FILE_TRANSFER, 5, select(100, 1, 0, 1));
  REQUIRE(peer.take(1).size() == 1);
  f = peer.take(1, 1500);
  REQUIRE(f.size() == 1);
  REQUIRE(f[0].type == F_LS_NA_1);
  REQUIRE(f[0].payload[6] == 2);
  // and the file can be selected again
  peer.send(CS101_COT_FILE_TRANSFER, 5, select(100, 1, 0, 1));
  f = peer.take(1);
  REQUIRE(f.size() == 1);
  REQUIRE((f[0].payload[8] & 0x80) == 0);

  // a closed connection drops its transfer silently
  {
    py::gil_scoped_release const release;
    CS104_Connection_destroy(peer.con);
    peer.con = nullptr;
    std::this_thread::sleep_for(std::chrono::milliseconds(600));
  }
  server->stop();
}

TEST_CASE("F1: file frames outside a transfer are refused",
          "[server][file][conformance]") {
  const uint_fast16_t port = 26330;
  auto server = fileServer(port);
  Peer peer;
  peer.connect(port);
  {
    py::gil_scoped_release const release;
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
  }
  // one frame, one negative mirror with the expected cause
  const auto refused = [&](const int type, const int cot) {
    const auto f = peer.take(1);
    REQUIRE(f.size() == 1);
    REQUIRE(f[0].type == type);
    REQUIRE(f[0].cot == cot);
    REQUIRE(f[0].negative);
  };
  uint8_t octets[4] = {1, 2, 3, 4};

  SECTION("no transfer is running") {
    peer.send(CS101_COT_FILE_TRANSFER, 5, select(100, 1, 0, 2)); // call file
    refused(F_SC_NA_1, CS101_COT_FILE_TRANSFER);
    peer.send(CS101_COT_FILE_TRANSFER, 5, ack(100, 1, 0, 1));
    refused(F_AF_NA_1, CS101_COT_FILE_TRANSFER);
    peer.send(CS101_COT_FILE_TRANSFER, 5,
              reinterpret_cast<InformationObject>(
                  SectionReady_create(nullptr, 100, 1, 1, 4, false)));
    refused(F_SR_NA_1, CS101_COT_FILE_TRANSFER);
    peer.send(CS101_COT_FILE_TRANSFER, 5,
              reinterpret_cast<InformationObject>(
                  FileSegment_create(nullptr, 100, 1, 1, octets, 4)));
    refused(F_SG_NA_1, CS101_COT_FILE_TRANSFER);
    peer.send(CS101_COT_FILE_TRANSFER, 5,
              reinterpret_cast<InformationObject>(
                  FileLastSegmentOrSection_create(nullptr, 100, 1, 1, 3, 10)));
    refused(F_LS_NA_1, CS101_COT_FILE_TRANSFER);
    // a file announced as not ready
    peer.send(CS101_COT_FILE_TRANSFER, 5,
              reinterpret_cast<InformationObject>(
                  FileReady_create(nullptr, 100, 1, 4, false)));
    refused(F_FR_NA_1, CS101_COT_FILE_TRANSFER);
  }

  SECTION("frames a master must not send") {
    // negative frame
    peer.send(CS101_COT_FILE_TRANSFER, 5, select(100, 1, 0, 1), true);
    refused(F_SC_NA_1, CS101_COT_UNKNOWN_COT);
    // cause of a command
    peer.send(CS101_COT_ACTIVATION, 5, select(100, 1, 0, 1));
    refused(F_SC_NA_1, CS101_COT_UNKNOWN_COT);
    // station the server does not have
    peer.send(CS101_COT_FILE_TRANSFER, 9, select(100, 1, 0, 1));
    refused(F_SC_NA_1, CS101_COT_UNKNOWN_CA);
    // a directory is monitor direction only
    sCP56Time2a time{};
    peer.send(CS101_COT_FILE_TRANSFER, 5,
              reinterpret_cast<InformationObject>(
                  FileDirectory_create(nullptr, 100, 1, 4, 0, &time)));
    refused(F_DR_TA_1, CS101_COT_UNKNOWN_TYPE_ID);
    // log query without on_file_query
    peer.send(CS101_COT_FILE_TRANSFER, 5,
              reinterpret_cast<InformationObject>(
                  QueryLog_create(nullptr, 100, 1, &time, &time)));
    refused(F_SC_NB_1, CS101_COT_UNKNOWN_TYPE_ID);
    auto *params = CS104_Connection_getAppLayerParameters(peer.con);
    // test frame
    CS101_ASDU asdu = CS101_ASDU_create(params, false, CS101_COT_FILE_TRANSFER,
                                        0, 5, true, false);
    auto io = select(100, 1, 0, 1);
    CS101_ASDU_addInformationObject(asdu, io);
    InformationObject_destroy(io);
    CS104_Connection_sendASDU(peer.con, asdu);
    CS101_ASDU_destroy(asdu);
    refused(F_SC_NA_1, CS101_COT_UNKNOWN_COT);
  }

  SECTION("upload out of order") {
    const auto announce = [&]() {
      peer.send(CS101_COT_FILE_TRANSFER, 5,
                reinterpret_cast<InformationObject>(
                    FileReady_create(nullptr, 100, 1, 4, true)));
      const auto f = peer.take(1);
      REQUIRE(f.size() == 1);
      REQUIRE(f[0].type == F_SC_NA_1);
      REQUIRE_FALSE(f[0].negative);
    };
    announce();
    // a second announcement, a select and frames of another file
    peer.send(CS101_COT_FILE_TRANSFER, 5,
              reinterpret_cast<InformationObject>(
                  FileReady_create(nullptr, 100, 1, 4, true)));
    refused(F_FR_NA_1, CS101_COT_FILE_TRANSFER);
    peer.send(CS101_COT_FILE_TRANSFER, 5, select(100, 2, 0, 1));
    refused(F_SC_NA_1, CS101_COT_FILE_TRANSFER);
    peer.send(CS101_COT_FILE_TRANSFER, 5,
              reinterpret_cast<InformationObject>(
                  FileLastSegmentOrSection_create(nullptr, 100, 2, 1, 3, 10)));
    refused(F_LS_NA_1, CS101_COT_FILE_TRANSFER);
    // a segment before its section was called
    peer.send(CS101_COT_FILE_TRANSFER, 5,
              reinterpret_cast<InformationObject>(
                  FileSegment_create(nullptr, 100, 1, 1, octets, 4)));
    refused(F_SG_NA_1, CS101_COT_FILE_TRANSFER);
    // a section that is not ready yet: the server keeps waiting
    peer.send(CS101_COT_FILE_TRANSFER, 5,
              reinterpret_cast<InformationObject>(
                  SectionReady_create(nullptr, 100, 1, 1, 4, true)));
    REQUIRE(peer.take(1, 300).empty());
    // the master gives up, then the file can be announced again
    peer.send(CS101_COT_FILE_TRANSFER, 5,
              reinterpret_cast<InformationObject>(
                  FileLastSegmentOrSection_create(nullptr, 100, 1, 0, 2, 0)));
    REQUIRE(peer.take(1, 300).empty());
    announce();
  }
  server->stop();
}

TEST_CASE("Commands with a cause or an address the server refuses",
          "[server][conformance]") {
  const uint_fast16_t port = 26334;
  auto server = fileServer(port);
  Peer peer;
  peer.connect(port);
  {
    py::gil_scoped_release const release;
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
  }
  // one frame, one negative mirror with the expected cause
  const auto refused = [&](const int type, const int cot) {
    const auto f = peer.take(1);
    REQUIRE(f.size() == 1);
    REQUIRE(f[0].type == type);
    REQUIRE(f[0].cot == cot);
    REQUIRE(f[0].negative);
  };
  sCP56Time2a time{};
  CP56Time2a_setFromMsTimestamp(&time, 1767225600000ULL);
  const auto clock = [&]() {
    return reinterpret_cast<InformationObject>(
        ClockSynchronizationCommand_create(nullptr, 0, &time));
  };
  const auto parameter = [](const int ioa) {
    return reinterpret_cast<InformationObject>(
        ParameterNormalizedValue_create(nullptr, ioa, 0.5f, 1));
  };
  const auto activation = [](const int ioa) {
    return reinterpret_cast<InformationObject>(
        ParameterActivation_create(nullptr, ioa, 3));
  };

  // only an activation synchronizes the clock, resets a process, loads a
  // parameter or switches the periodic transmission
  peer.send(CS101_COT_DEACTIVATION, 5, clock());
  refused(C_CS_NA_1, CS101_COT_UNKNOWN_COT);
  peer.send(CS101_COT_DEACTIVATION, 5,
            reinterpret_cast<InformationObject>(
                ResetProcessCommand_create(nullptr, 0, 1)));
  refused(C_RP_NA_1, CS101_COT_UNKNOWN_COT);
  peer.send(CS101_COT_DEACTIVATION, 5, parameter(100));
  refused(P_ME_NA_1, CS101_COT_UNKNOWN_COT);
  peer.send(CS101_COT_SPONTANEOUS, 5, activation(100));
  refused(P_AC_NA_1, CS101_COT_UNKNOWN_COT);
  // objects and stations the server does not have
  peer.send(CS101_COT_ACTIVATION, 5, parameter(100));
  refused(P_ME_NA_1, CS101_COT_UNKNOWN_IOA);
  peer.send(CS101_COT_ACTIVATION, 9, parameter(100));
  refused(P_ME_NA_1, CS101_COT_UNKNOWN_CA);
  peer.send(CS101_COT_ACTIVATION, 5, activation(100));
  refused(P_AC_NA_1, CS101_COT_UNKNOWN_IOA);
  peer.send(CS101_COT_ACTIVATION, 9, activation(100));
  refused(P_AC_NA_1, CS101_COT_UNKNOWN_CA);
  // a counter interrogation cannot be deactivated
  peer.send(CS101_COT_DEACTIVATION, 5,
            reinterpret_cast<InformationObject>(
                CounterInterrogationCommand_create(nullptr, 0, 5)));
  refused(C_CI_NA_1, CS101_COT_UNKNOWN_COT);
  server->stop();
}
