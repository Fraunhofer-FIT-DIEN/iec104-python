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
 * @file ServerFile.cpp
 * @brief file transfer of the server (IEC 60870-5-101 7.4.11, 104 7.11,
 * V3 plan F1, DEC-16)
 *
 * @details One transfer per connection, in either direction. Frames of a
 * transfer are accepted only from the connection that owns it; a transfer
 * ends when its connection closes or a step exceeds the supervision time.
 * Received data is bounded while it arrives (announced section length,
 * announced file length, Server.max_file_size, Server.max_file_sections).
 * Python callbacks run on the server's run thread with a notification token,
 * never on a lib60870 thread and never while file_mutex is held. Replies go
 * through the paced reply queue of the connection (E1), so a large file never
 * overflows the high-priority queue.
 *
 * @package iec104-python
 * @namespace
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "Server.h"
#include "module/ScopedGilAcquire.h"
#include "module/ScopedGilRelease.h"
#include "object/DateTimeCaster.h"

#include "object/Station.h"
#include <pybind11/stl.h>

namespace {

// select and call qualifier, low nibble (101 7.2.6.30)
constexpr std::uint8_t SCQ_SELECT_FILE = 1;
constexpr std::uint8_t SCQ_REQUEST_FILE = 2;
constexpr std::uint8_t SCQ_DEACTIVATE_FILE = 3;
constexpr std::uint8_t SCQ_DELETE_FILE = 4;
constexpr std::uint8_t SCQ_REQUEST_SECTION = 6;
constexpr std::uint8_t SCQ_DEACTIVATE_SECTION = 7;
// last section or segment qualifier (101 7.2.6.31)
constexpr std::uint8_t LSQ_FILE = 1;
constexpr std::uint8_t LSQ_FILE_DEACTIVATED = 2;
constexpr std::uint8_t LSQ_SECTION = 3;
constexpr std::uint8_t LSQ_SECTION_DEACTIVATED = 4;
// acknowledge file or section qualifier (101 7.2.6.32)
constexpr std::uint8_t AFQ_FILE_POSITIVE = 1;
constexpr std::uint8_t AFQ_FILE_NEGATIVE = 2;
constexpr std::uint8_t AFQ_SECTION_POSITIVE = 3;
constexpr std::uint8_t AFQ_SECTION_NEGATIVE = 4;
// error code, high nibble of SCQ and AFQ
constexpr std::uint8_t ERROR_CHECKSUM = 2 << 4;
// status of file (101 7.2.6.38)
constexpr std::uint8_t SOF_LFD = 0x20;
constexpr std::uint8_t SOF_FOR = 0x40;
constexpr std::uint8_t SOF_FA = 0x80;

std::uint8_t checksum(const std::string &data) {
  std::uint8_t sum = 0;
  for (const auto c : data) {
    sum = static_cast<std::uint8_t>(sum + static_cast<std::uint8_t>(c));
  }
  return sum;
}

struct IoGuard {
  InformationObject io;
  ~IoGuard() {
    if (io) {
      InformationObject_destroy(io);
    }
  }
};

} // namespace

// ---------------------------------------------------------------- options

bool Server::isFileTransferEnabled() const {
  return fileTransferEnabled.load();
}

void Server::setFileTransferEnabled(const bool value) {
  fileTransferEnabled.store(value);
}

std::uint_fast32_t Server::getMaxFileSize() const { return maxFileSize.load(); }

void Server::setMaxFileSize(const std::uint_fast32_t value) {
  if (value < 1 || value > Object::FileInfo::MAX_LENGTH) {
    throw std::invalid_argument("max_file_size must be 1..16777215");
  }
  maxFileSize.store(value);
}

std::uint_fast16_t Server::getMaxFileSections() const {
  return maxFileSections.load();
}

void Server::setMaxFileSections(const std::uint_fast16_t value) {
  if (value < 1 || value > 255) {
    throw std::invalid_argument("max_file_sections must be 1..255");
  }
  maxFileSections.store(value);
}

std::uint_fast32_t Server::getFileTransferTimeout_ms() const {
  return fileTransferTimeout_ms.load();
}

void Server::setFileTransferTimeout_ms(const std::uint_fast32_t value) {
  if (value == 0) {
    throw std::invalid_argument("file_transfer_timeout_ms must be positive");
  }
  fileTransferTimeout_ms.store(value);
}

void Server::setOnFileDirectoryCallback(py::object &callable) {
  py_onFileDirectory.reset(callable);
}
void Server::setOnFileRequestCallback(py::object &callable) {
  py_onFileRequest.reset(callable);
}
void Server::setOnFileAnnouncedCallback(py::object &callable) {
  py_onFileAnnounced.reset(callable);
}
void Server::setOnFileReceivedCallback(py::object &callable) {
  py_onFileReceived.reset(callable);
}
void Server::setOnFileDeleteCallback(py::object &callable) {
  py_onFileDelete.reset(callable);
}
void Server::setOnFileQueryCallback(py::object &callable) {
  py_onFileQuery.reset(callable);
}

// ---------------------------------------------------------------- helpers

bool Server::scheduleFileTask(const char *what,
                              std::function<void(Server &)> task) {
  auto token = acquireNotificationToken(what);
  if (!token) {
    return false;
  }
  std::weak_ptr<Server> weakSelf = shared_from_this();
  try {
    scheduleTask([weakSelf, task = std::move(task), token]() {
      if (auto self = weakSelf.lock()) {
        task(*self);
      }
    });
  } catch (const std::exception &e) {
    DEBUG_PRINT(Debug::Server,
                "file] Cannot schedule " + std::string(what) + ": " + e.what());
    return false;
  }
  return true;
}

Server::OwnedAsdu Server::fileFrame(const std::uint16_t ca,
                                    const std::uint8_t oa,
                                    const CS101_CauseOfTransmission cot,
                                    const bool negative,
                                    InformationObject io) const {
  IoGuard const guard{io};
  OwnedAsdu asdu(CS101_ASDU_create(appLayerParameters, false, cot, oa, ca,
                                   false, negative));
  if (asdu && io) {
    CS101_ASDU_addInformationObject(asdu.get(), io);
  }
  return asdu;
}

void Server::appendSection(std::vector<OwnedAsdu> &frames,
                           const FileTransfer &transfer) const {
  const auto &data = transfer.sections.at(transfer.section);
  const auto nos = static_cast<std::uint8_t>(transfer.section + 1);
  const int maxSegment = FileSegment_GetMaxDataSize(appLayerParameters);
  std::size_t offset = 0;
  while (offset < data.size()) {
    const auto size = std::min<std::size_t>(
        static_cast<std::size_t>(maxSegment), data.size() - offset);
    frames.push_back(fileFrame(
        transfer.ca, transfer.oa, CS101_COT_FILE_TRANSFER, false,
        reinterpret_cast<InformationObject>(FileSegment_create(
            nullptr, static_cast<int>(transfer.ioa), transfer.nof, nos,
            reinterpret_cast<uint8_t *>(const_cast<char *>(data.data())) +
                offset,
            static_cast<uint8_t>(size)))));
    offset += size;
  }
  frames.push_back(fileFrame(
      transfer.ca, transfer.oa, CS101_COT_FILE_TRANSFER, false,
      reinterpret_cast<InformationObject>(FileLastSegmentOrSection_create(
          nullptr, static_cast<int>(transfer.ioa), transfer.nof, nos,
          LSQ_SECTION, checksum(data)))));
}

std::vector<Server::OwnedAsdu> Server::encodeFileDirectory(
    const std::uint_fast16_t commonAddress, const std::uint8_t oa,
    const CS101_CauseOfTransmission cot,
    const std::vector<std::shared_ptr<Object::FileInfo>> &entries) const {
  std::vector<OwnedAsdu> frames;
  const auto station = getStation(commonAddress);
  const auto stationTime =
      station ? station->getTimeSettings() : Object::StationTime{};

  // files in transfer are flagged active (FA)
  std::set<std::pair<std::uint32_t, std::uint16_t>> active;
  {
    std::lock_guard<std::mutex> const lock(file_mutex);
    for (const auto &[connection, transfer] : fileTransfers) {
      if (transfer.state != FileState::IDLE && transfer.ca == commonAddress) {
        active.emplace(transfer.ioa, transfer.nof);
      }
    }
  }

  // SQ = 1: entry j belongs to address A + j - 1 (101 7.3.6.7), so every run
  // of consecutive addresses starts a new ASDU
  OwnedAsdu asdu;
  std::optional<std::uint32_t> previous;
  for (std::size_t i = 0; i < entries.size(); ++i) {
    const auto &entry = entries[i];
    if (!entry) {
      continue;
    }
    std::uint8_t sof = entry->getStatus();
    if (i + 1 == entries.size()) {
      sof |= SOF_LFD;
    }
    if (entry->isDirectory()) {
      sof |= SOF_FOR;
    }
    if (active.count({entry->getIOA(), entry->getNameOfFile()}) > 0) {
      sof |= SOF_FA;
    }
    sCP56Time2a time{};
    stationTime.encode(entry->getCreatedAt().value_or(Object::DateTime::now()),
                       time, !entry->getCreatedAt().has_value());
    IoGuard const io{reinterpret_cast<InformationObject>(FileDirectory_create(
        nullptr, static_cast<int>(entry->getIOA()), entry->getNameOfFile(),
        entry->getLength(), sof, &time))};

    const bool consecutive =
        previous.has_value() && entry->getIOA() == *previous + 1;
    if (!asdu || !consecutive ||
        !CS101_ASDU_addInformationObject(asdu.get(), io.io)) {
      if (asdu) {
        frames.push_back(std::move(asdu));
      }
      asdu = OwnedAsdu(CS101_ASDU_create(appLayerParameters, true, cot, oa,
                                         static_cast<int>(commonAddress), false,
                                         false));
      CS101_ASDU_addInformationObject(asdu.get(), io.io);
    }
    previous = entry->getIOA();
  }
  if (asdu) {
    frames.push_back(std::move(asdu));
  }
  return frames;
}

void Server::transmitFileDirectory(
    const std::uint_fast16_t commonAddress,
    const std::vector<std::shared_ptr<Object::FileInfo>> &entries) {
  if (!enabled.load() || !hasActiveConnections()) {
    return;
  }
  Module::ScopedGilRelease const scoped("Server.transmitFileDirectory");
  for (const auto &frame :
       encodeFileDirectory(commonAddress, 0, CS101_COT_SPONTANEOUS, entries)) {
    CS104_Slave_enqueueASDU(slave, frame.get());
  }
}

void Server::dropFileTransfer(IMasterConnection connection) {
  std::lock_guard<std::mutex> const lock(file_mutex);
  fileTransfers.erase(connection);
}

void Server::checkFileTransferTimeouts() {
  struct Abort {
    IMasterConnection connection;
    std::uint64_t connectionId;
    OwnedAsdu frame;
  };
  std::vector<Abort> aborts;
  const auto now = std::chrono::steady_clock::now();
  const auto timeout = std::chrono::milliseconds(fileTransferTimeout_ms.load());
  {
    std::lock_guard<std::mutex> const lock(file_mutex);
    for (auto &[connection, t] : fileTransfers) {
      if (t.state == FileState::IDLE || t.state == FileState::PENDING ||
          now - t.lastActivity <= timeout) {
        continue;
      }
      // the sender aborts with LSQ 2, the receiver with SCQ 3 (7.4.11.2.7)
      const bool download = t.state == FileState::DOWNLOAD_SELECTED ||
                            t.state == FileState::DOWNLOAD_SECTION_CALL ||
                            t.state == FileState::DOWNLOAD_SECTION_ACK ||
                            t.state == FileState::DOWNLOAD_FILE_ACK;
      const auto nos = static_cast<std::uint8_t>(
          download ? std::min<std::size_t>(t.section + 1, 255)
                   : std::min<std::size_t>(t.sections.size() + 1, 255));
      InformationObject io =
          download
              ? reinterpret_cast<InformationObject>(
                    FileLastSegmentOrSection_create(
                        nullptr, static_cast<int>(t.ioa), t.nof, nos,
                        LSQ_FILE_DEACTIVATED, 0))
              : reinterpret_cast<InformationObject>(
                    FileCallOrSelect_create(nullptr, static_cast<int>(t.ioa),
                                            t.nof, 0, SCQ_DEACTIVATE_FILE));
      aborts.push_back(
          {connection, t.connectionId,
           fileFrame(t.ca, t.oa, CS101_COT_FILE_TRANSFER, false, io)});
      DEBUG_PRINT(Debug::Server, "file] Supervision time elapsed, abort");
      t = FileTransfer{};
    }
  }
  for (auto &abort : aborts) {
    std::vector<OwnedAsdu> frames;
    frames.push_back(std::move(abort.frame));
    queueReply(abort.connection, std::move(frames), abort.connectionId);
  }
}

// ---------------------------------------------------------------- handler

void Server::handleFileAsdu(IMasterConnection connection, CS101_ASDU asdu) {
  const auto type = CS101_ASDU_getTypeID(asdu);
  const auto cot = CS101_ASDU_getCOT(asdu);

  if (!fileTransferEnabled.load() || type == F_DR_TA_1) {
    // not offered (default), or a directory sent by a master
    sendNegativeMirror(connection, asdu, CS101_COT_UNKNOWN_TYPE_ID);
    return;
  }
  if (CS101_ASDU_isTest(asdu) || CS101_ASDU_isNegative(asdu)) {
    // a negative or test frame never starts or advances a transfer; a master
    // refusing a section or file uses F_AF, not the P/N bit
    sendNegativeMirror(connection, asdu, CS101_COT_UNKNOWN_COT);
    return;
  }
  const auto ca = static_cast<std::uint16_t>(CS101_ASDU_getCA(asdu));
  const auto station = getStation(ca);
  if (!station) {
    sendNegativeMirror(connection, asdu, CS101_COT_UNKNOWN_CA);
    return;
  }
  if (CS101_ASDU_getNumberOfElements(asdu) != 1) {
    sendNegativeMirror(connection, asdu, CS101_COT_UNKNOWN_TYPE_ID);
    return;
  }
  IoGuard const element{CS101_ASDU_getElement(asdu, 0)};
  if (!element.io) {
    return; // malformed, lib60870 could not decode it
  }
  const auto connectionId = getConnectionId(connection);
  if (!connectionId.has_value()) {
    return;
  }
  const auto ioa = static_cast<std::uint32_t>(
      InformationObject_getObjectAddress(element.io));
  const auto oa = static_cast<std::uint8_t>(CS101_ASDU_getOA(asdu));
  const auto id = connectionId.value();

  // call of the directory (COT 5)
  if (type == F_SC_NA_1 && cot == CS101_COT_REQUEST) {
    const bool scheduled =
        py_onFileDirectory.is_set() &&
        scheduleFileTask("on_file_directory", [connection, id, ca, oa, ioa,
                                               station](Server &self) {
          std::vector<std::shared_ptr<Object::FileInfo>> entries;
          bool ok = false;
          {
            Module::ScopedGilAcquire const scoped("Server.on_file_directory");
            if (auto result = self.py_onFileDirectory.call(
                    self.shared_from_this(), station, ioa)) {
              try {
                entries = result->cast<
                    std::vector<std::shared_ptr<Object::FileInfo>>>();
                ok = true;
              } catch (const std::exception &e) {
                PyErr_Clear();
                std::cerr << "[c104.Server] on_file_directory] invalid "
                             "return value, refused: "
                          << e.what() << std::endl;
              }
            }
          }
          std::vector<OwnedAsdu> frames;
          if (ok && !entries.empty()) {
            frames =
                self.encodeFileDirectory(ca, oa, CS101_COT_REQUEST, entries);
          } else {
            // refused or empty: a negative call reply
            frames.push_back(self.fileFrame(
                ca, oa, CS101_COT_REQUEST, true,
                reinterpret_cast<InformationObject>(FileCallOrSelect_create(
                    nullptr, static_cast<int>(ioa), 0, 0, 0))));
          }
          self.queueReply(connection, std::move(frames), id);
        });
    if (!scheduled) {
      sendNegativeMirror(connection, asdu, CS101_COT_REQUEST);
    }
    return;
  }

  if (cot != CS101_COT_FILE_TRANSFER) {
    sendNegativeMirror(connection, asdu, CS101_COT_UNKNOWN_COT);
    return;
  }

  std::vector<OwnedAsdu> frames;
  const auto now = std::chrono::steady_clock::now();
  // reply to an unexpected frame: the request mirrored negatively
  const auto unexpected = [&]() {
    sendNegativeMirror(connection, asdu, CS101_COT_FILE_TRANSFER);
  };

  std::unique_lock<std::mutex> lock(file_mutex);
  auto &t = fileTransfers[connection];
  if (t.connectionId != id) {
    // a new peer on a recycled connection object starts from scratch
    t = FileTransfer{};
    t.connectionId = id;
  }
  // frames of a running transfer must address its file
  const auto sameFile = [&](const std::uint16_t nof) {
    return t.ca == ca && t.ioa == ioa && t.nof == nof;
  };

  switch (type) {
  case F_SC_NB_1:   // QueryLog: selects the content of the following file
  case F_SC_NA_1: { // select, call, deactivate, delete
    std::uint16_t nof = 0;
    std::uint8_t scq = SCQ_SELECT_FILE;
    std::uint8_t nos = 0;
    std::optional<Object::DateTime> start, stop;
    if (type == F_SC_NB_1) {
      auto query = reinterpret_cast<QueryLog>(element.io);
      nof = QueryLog_getNOF(query);
      const auto stationTime = station->getTimeSettings();
      // an empty time tag (all octets 0) means no limit (104 8.9)
      const auto decode =
          [&](CP56Time2a time) -> std::optional<Object::DateTime> {
        const auto *raw = reinterpret_cast<const uint8_t *>(time);
        for (int i = 0; i < 7; ++i) {
          if (raw[i] != 0) {
            return stationTime.decode(*time);
          }
        }
        return std::nullopt;
      };
      start = decode(QueryLog_getRangeStartTime(query));
      stop = decode(QueryLog_getRangeStopTime(query));
      if (!py_onFileQuery.is_set()) {
        lock.unlock();
        sendNegativeMirror(connection, asdu, CS101_COT_UNKNOWN_TYPE_ID);
        return;
      }
    } else {
      auto sc = reinterpret_cast<FileCallOrSelect>(element.io);
      nof = FileCallOrSelect_getNOF(sc);
      scq = FileCallOrSelect_getSCQ(sc) & 0x0F;
      nos = FileCallOrSelect_getNameOfSection(sc);
    }

    if (scq == SCQ_SELECT_FILE || scq == SCQ_DELETE_FILE) {
      if (t.state != FileState::IDLE) {
        lock.unlock();
        unexpected();
        return;
      }
      const bool del = scq == SCQ_DELETE_FILE;
      const bool query = type == F_SC_NB_1;
      const bool hasCallback =
          query ? py_onFileQuery.is_set()
                : (del ? py_onFileDelete.is_set() : py_onFileRequest.is_set());
      t.state = FileState::PENDING;
      t.generation = ++fileGeneration;
      t.ca = ca;
      t.ioa = ioa;
      t.nof = nof;
      t.oa = oa;
      t.lastActivity = now;
      const auto generation = t.generation;
      lock.unlock();

      // refuse: negative F_FR (101 7.2.6.28: selection, call, deactivation
      // or deletion), the transfer returns to idle
      const auto refuse = [connection, id, ca, oa, ioa, nof,
                           generation](Server &self) {
        {
          std::lock_guard<std::mutex> const relock(self.file_mutex);
          auto it = self.fileTransfers.find(connection);
          if (it == self.fileTransfers.end() ||
              it->second.generation != generation) {
            return;
          }
          it->second.state = FileState::IDLE;
        }
        std::vector<OwnedAsdu> reply;
        reply.push_back(self.fileFrame(
            ca, oa, CS101_COT_FILE_TRANSFER, false,
            reinterpret_cast<InformationObject>(FileReady_create(
                nullptr, static_cast<int>(ioa), nof, 0, false))));
        self.queueReply(connection, std::move(reply), id);
      };

      if (!hasCallback ||
          !scheduleFileTask(
              query ? "on_file_query"
                    : (del ? "on_file_delete" : "on_file_request"),
              [=](Server &self) {
                // QueryLog and delete are confirmed by F_FR without a
                // transfer (101 7.2.6.28: query, deletion); the master selects
                // the queried file afterwards as usual
                if (query || del) {
                  bool ok = false;
                  {
                    Module::ScopedGilAcquire const scoped(
                        query ? "Server.on_file_query"
                              : "Server.on_file_delete");
                    ok = query ? self.py_onFileQuery
                                     .call(self.shared_from_this(), station,
                                           ioa, nof, start, stop)
                                     .value_or(false)
                               : self.py_onFileDelete
                                     .call(self.shared_from_this(), station,
                                           ioa, nof)
                                     .value_or(false);
                  }
                  {
                    std::lock_guard<std::mutex> const relock(self.file_mutex);
                    auto it = self.fileTransfers.find(connection);
                    if (it == self.fileTransfers.end() ||
                        it->second.generation != generation) {
                      return;
                    }
                    it->second.state = FileState::IDLE;
                  }
                  std::vector<OwnedAsdu> reply;
                  reply.push_back(self.fileFrame(
                      ca, oa, CS101_COT_FILE_TRANSFER, false,
                      reinterpret_cast<InformationObject>(FileReady_create(
                          nullptr, static_cast<int>(ioa), nof, 0, ok))));
                  self.queueReply(connection, std::move(reply), id);
                  return;
                }
                // select: the application hands over the file as sections
                std::optional<std::vector<std::string>> sections;
                {
                  Module::ScopedGilAcquire const scoped(
                      "Server.on_file_request");
                  if (auto result = self.py_onFileRequest.call(
                          self.shared_from_this(), station, ioa, nof)) {
                    if (!result->is_none()) {
                      try {
                        sections = result->cast<std::vector<std::string>>();
                      } catch (const std::exception &e) {
                        PyErr_Clear();
                        std::cerr << "[c104.Server] on_file_request] invalid "
                                     "return value, refused: "
                                  << e.what() << std::endl;
                      }
                    }
                  }
                }
                std::size_t total = 0;
                bool valid = sections.has_value() &&
                             sections->size() <= self.maxFileSections.load();
                if (valid) {
                  for (const auto &s : *sections) {
                    total += s.size();
                    valid = valid && !s.empty();
                  }
                  valid = valid && total <= self.maxFileSize.load();
                }
                if (!valid) {
                  refuse(self);
                  return;
                }
                {
                  std::lock_guard<std::mutex> const relock(self.file_mutex);
                  auto it = self.fileTransfers.find(connection);
                  if (it == self.fileTransfers.end() ||
                      it->second.generation != generation) {
                    return;
                  }
                  it->second.sections = std::move(*sections);
                  it->second.section = 0;
                  it->second.state = FileState::DOWNLOAD_SELECTED;
                  it->second.lastActivity = std::chrono::steady_clock::now();
                }
                std::vector<OwnedAsdu> reply;
                reply.push_back(self.fileFrame(
                    ca, oa, CS101_COT_FILE_TRANSFER, false,
                    reinterpret_cast<InformationObject>(
                        FileReady_create(nullptr, static_cast<int>(ioa), nof,
                                         static_cast<uint32_t>(total), true))));
                self.queueReply(connection, std::move(reply), id);
              })) {
        refuse(*this);
      }
      return;
    }

    if (!sameFile(nof)) {
      lock.unlock();
      unexpected();
      return;
    }
    if (scq == SCQ_DEACTIVATE_FILE) {
      t.state = FileState::IDLE; // ends without a reply
      return;
    }
    if (scq == SCQ_DEACTIVATE_SECTION &&
        (t.state == FileState::DOWNLOAD_SECTION_ACK ||
         t.state == FileState::DOWNLOAD_SECTION_CALL)) {
      t.state = FileState::DOWNLOAD_SECTION_CALL;
      t.lastActivity = now;
      return;
    }
    if (scq == SCQ_REQUEST_FILE && t.state == FileState::DOWNLOAD_SELECTED) {
      t.lastActivity = now;
      if (t.sections.empty()) {
        // an empty file: no section, the last section right away
        frames.push_back(fileFrame(
            ca, oa, CS101_COT_FILE_TRANSFER, false,
            reinterpret_cast<InformationObject>(FileLastSegmentOrSection_create(
                nullptr, static_cast<int>(ioa), nof, 0, LSQ_FILE, 0))));
        t.state = FileState::DOWNLOAD_FILE_ACK;
      } else {
        t.section = 0;
        frames.push_back(fileFrame(
            ca, oa, CS101_COT_FILE_TRANSFER, false,
            reinterpret_cast<InformationObject>(SectionReady_create(
                nullptr, static_cast<int>(ioa), nof, 1,
                static_cast<uint32_t>(t.sections[0].size()), false))));
        t.state = FileState::DOWNLOAD_SECTION_CALL;
      }
      break;
    }
    if (scq == SCQ_REQUEST_SECTION &&
        t.state == FileState::DOWNLOAD_SECTION_CALL && nos == t.section + 1) {
      t.lastActivity = now;
      appendSection(frames, t);
      t.state = FileState::DOWNLOAD_SECTION_ACK;
      break;
    }
    lock.unlock();
    unexpected();
    return;
  }

  case F_AF_NA_1: { // acknowledge of a section or the file
    auto ack = reinterpret_cast<FileACK>(element.io);
    const auto nof = FileACK_getNOF(ack);
    const auto afq = FileACK_getAFQ(ack) & 0x0F;
    const auto nos = FileACK_getNameOfSection(ack);
    if (!sameFile(nof)) {
      lock.unlock();
      unexpected();
      return;
    }
    if ((afq == AFQ_FILE_POSITIVE || afq == AFQ_FILE_NEGATIVE) &&
        t.state == FileState::DOWNLOAD_FILE_ACK) {
      t.state = FileState::IDLE; // done, the master decided
      return;
    }
    if (t.state == FileState::DOWNLOAD_SECTION_ACK && nos == t.section + 1 &&
        (afq == AFQ_SECTION_POSITIVE || afq == AFQ_SECTION_NEGATIVE)) {
      t.lastActivity = now;
      if (afq == AFQ_SECTION_POSITIVE) {
        ++t.section;
      }
      if (t.section >= t.sections.size()) {
        std::string all;
        for (const auto &s : t.sections) {
          all += s;
        }
        frames.push_back(fileFrame(
            ca, oa, CS101_COT_FILE_TRANSFER, false,
            reinterpret_cast<InformationObject>(FileLastSegmentOrSection_create(
                nullptr, static_cast<int>(ioa), nof,
                static_cast<uint8_t>(t.sections.size()), LSQ_FILE,
                checksum(all)))));
        t.state = FileState::DOWNLOAD_FILE_ACK;
      } else {
        // the next section, or the same one again after a negative ack
        frames.push_back(fileFrame(
            ca, oa, CS101_COT_FILE_TRANSFER, false,
            reinterpret_cast<InformationObject>(SectionReady_create(
                nullptr, static_cast<int>(ioa), nof,
                static_cast<uint8_t>(t.section + 1),
                static_cast<uint32_t>(t.sections[t.section].size()), false))));
        t.state = FileState::DOWNLOAD_SECTION_CALL;
      }
      break;
    }
    lock.unlock();
    unexpected();
    return;
  }

  case F_FR_NA_1: { // the master announces a file (control direction)
    auto ready = reinterpret_cast<FileReady>(element.io);
    const auto nof = FileReady_getNOF(ready);
    const auto length = FileReady_getLengthOfFile(ready);
    // FRQ bit 8 = 1: negative; lib60870's FileReady_isPositive() reports the
    // bit inverted, so the bit is read directly
    const bool positive = (FileReady_getFRQ(ready) & 0x80) == 0;
    if (t.state != FileState::IDLE || !positive) {
      lock.unlock();
      unexpected();
      return;
    }
    t.state = FileState::PENDING;
    t.generation = ++fileGeneration;
    t.ca = ca;
    t.ioa = ioa;
    t.nof = nof;
    t.oa = oa;
    t.lastActivity = now;
    const auto generation = t.generation;
    lock.unlock();

    const auto decide = [connection, id, ca, oa, ioa, nof, length,
                         generation](Server &self, const bool accepted) {
      {
        std::lock_guard<std::mutex> const relock(self.file_mutex);
        auto it = self.fileTransfers.find(connection);
        if (it == self.fileTransfers.end() ||
            it->second.generation != generation) {
          return;
        }
        auto &u = it->second;
        u.state = accepted ? FileState::UPLOAD_SECTION_READY : FileState::IDLE;
        u.announced = length;
        u.received = 0;
        u.sections.clear();
        u.buffer.clear();
        u.lastActivity = std::chrono::steady_clock::now();
      }
      std::vector<OwnedAsdu> reply;
      reply.push_back(
          accepted
              ? self.fileFrame(
                    ca, oa, CS101_COT_FILE_TRANSFER, false,
                    reinterpret_cast<InformationObject>(
                        FileCallOrSelect_create(nullptr, static_cast<int>(ioa),
                                                nof, 0, SCQ_REQUEST_FILE)))
              : self.fileFrame(
                    ca, oa, CS101_COT_FILE_TRANSFER, false,
                    reinterpret_cast<InformationObject>(FileReady_create(
                        nullptr, static_cast<int>(ioa), nof, length, false))));
      self.queueReply(connection, std::move(reply), id);
    };

    // an announced file above the limit is refused without asking
    if (length > maxFileSize.load() || !py_onFileAnnounced.is_set() ||
        !scheduleFileTask("on_file_announced", [=](Server &self) {
          bool accepted = false;
          {
            Module::ScopedGilAcquire const scoped("Server.on_file_announced");
            accepted =
                self.py_onFileAnnounced
                    .call(self.shared_from_this(), station, ioa, nof, length)
                    .value_or(false);
          }
          decide(self, accepted);
        })) {
      decide(*this, false);
    }
    return;
  }

  case F_SR_NA_1: { // the master announces a section
    auto ready = reinterpret_cast<SectionReady>(element.io);
    const auto nof = SectionReady_getNOF(ready);
    const auto nos = SectionReady_getNameOfSection(ready);
    const auto length = SectionReady_getLengthOfSection(ready);
    if (!sameFile(nof) || t.state != FileState::UPLOAD_SECTION_READY) {
      lock.unlock();
      unexpected();
      return;
    }
    t.lastActivity = now;
    if (SectionReady_isNotReady(ready)) {
      break; // the master is not ready yet, keep waiting
    }
    const bool valid =
        nos == t.sections.size() + 1 &&
        t.sections.size() < maxFileSections.load() && length > 0 &&
        static_cast<std::uint64_t>(t.received) + length <= t.announced &&
        static_cast<std::uint64_t>(t.received) + length <= maxFileSize.load();
    if (!valid) {
      // a section beyond the announced file or the limits: abort
      frames.push_back(fileFrame(
          ca, oa, CS101_COT_FILE_TRANSFER, false,
          reinterpret_cast<InformationObject>(FileCallOrSelect_create(
              nullptr, static_cast<int>(ioa), nof, 0, SCQ_DEACTIVATE_FILE))));
      t = FileTransfer{};
      t.connectionId = id;
      break;
    }
    t.sectionLength = length;
    t.buffer.clear();
    t.state = FileState::UPLOAD_SEGMENTS;
    frames.push_back(fileFrame(
        ca, oa, CS101_COT_FILE_TRANSFER, false,
        reinterpret_cast<InformationObject>(FileCallOrSelect_create(
            nullptr, static_cast<int>(ioa), nof, nos, SCQ_REQUEST_SECTION))));
    break;
  }

  case F_SG_NA_1: { // a segment of the called section
    auto segment = reinterpret_cast<FileSegment>(element.io);
    const auto nof = FileSegment_getNOF(segment);
    const auto nos = FileSegment_getNameOfSection(segment);
    if (!sameFile(nof) || t.state != FileState::UPLOAD_SEGMENTS ||
        nos != t.sections.size() + 1) {
      lock.unlock();
      unexpected();
      return;
    }
    t.lastActivity = now;
    const auto size = FileSegment_getLengthOfSegment(segment);
    // bounded while receiving: never more than the announced section
    if (t.buffer.size() + size > t.sectionLength) {
      frames.push_back(fileFrame(
          ca, oa, CS101_COT_FILE_TRANSFER, false,
          reinterpret_cast<InformationObject>(FileCallOrSelect_create(
              nullptr, static_cast<int>(ioa), nof, 0, SCQ_DEACTIVATE_FILE))));
      t = FileTransfer{};
      t.connectionId = id;
      break;
    }
    t.buffer.append(
        reinterpret_cast<const char *>(FileSegment_getSegmentData(segment)),
        size);
    return; // segments are not acknowledged
  }

  case F_LS_NA_1: { // the last segment of a section or the last section
    auto last = reinterpret_cast<FileLastSegmentOrSection>(element.io);
    const auto nof = FileLastSegmentOrSection_getNOF(last);
    const auto nos = FileLastSegmentOrSection_getNameOfSection(last);
    const auto lsq = FileLastSegmentOrSection_getLSQ(last);
    const auto chs = FileLastSegmentOrSection_getCHS(last);
    if (!sameFile(nof)) {
      lock.unlock();
      unexpected();
      return;
    }
    if (lsq == LSQ_FILE_DEACTIVATED || lsq == LSQ_SECTION_DEACTIVATED) {
      t.state = FileState::IDLE; // the master aborted
      return;
    }
    if (lsq == LSQ_SECTION && t.state == FileState::UPLOAD_SEGMENTS &&
        nos == t.sections.size() + 1) {
      t.lastActivity = now;
      const bool ok =
          t.buffer.size() == t.sectionLength && checksum(t.buffer) == chs;
      if (ok) {
        t.received += static_cast<std::uint32_t>(t.buffer.size());
        t.sections.push_back(std::move(t.buffer));
      }
      t.buffer.clear();
      t.state = FileState::UPLOAD_SECTION_READY;
      frames.push_back(
          fileFrame(ca, oa, CS101_COT_FILE_TRANSFER, false,
                    reinterpret_cast<InformationObject>(FileACK_create(
                        nullptr, static_cast<int>(ioa), nof, nos,
                        ok ? AFQ_SECTION_POSITIVE
                           : static_cast<uint8_t>(AFQ_SECTION_NEGATIVE |
                                                  ERROR_CHECKSUM)))));
      break;
    }
    if (lsq == LSQ_FILE && t.state == FileState::UPLOAD_SECTION_READY) {
      std::string all;
      for (const auto &s : t.sections) {
        all += s;
      }
      if (t.received != t.announced || checksum(all) != chs ||
          !py_onFileReceived.is_set()) {
        frames.push_back(
            fileFrame(ca, oa, CS101_COT_FILE_TRANSFER, false,
                      reinterpret_cast<InformationObject>(FileACK_create(
                          nullptr, static_cast<int>(ioa), nof, 0,
                          static_cast<uint8_t>(
                              AFQ_FILE_NEGATIVE |
                              (t.received == t.announced && checksum(all) == chs
                                   ? 0
                                   : ERROR_CHECKSUM))))));
        t.state = FileState::IDLE;
        break;
      }
      t.state = FileState::PENDING;
      t.lastActivity = now;
      const auto generation = t.generation;
      auto sections = t.sections;
      lock.unlock();

      const auto acknowledge = [connection, id, ca, oa, ioa, nof,
                                generation](Server &self, const bool ok) {
        {
          std::lock_guard<std::mutex> const relock(self.file_mutex);
          auto it = self.fileTransfers.find(connection);
          if (it == self.fileTransfers.end() ||
              it->second.generation != generation) {
            return;
          }
          it->second.state = FileState::IDLE;
          it->second.sections.clear();
        }
        std::vector<OwnedAsdu> reply;
        reply.push_back(
            self.fileFrame(ca, oa, CS101_COT_FILE_TRANSFER, false,
                           reinterpret_cast<InformationObject>(FileACK_create(
                               nullptr, static_cast<int>(ioa), nof, 0,
                               ok ? AFQ_FILE_POSITIVE : AFQ_FILE_NEGATIVE))));
        self.queueReply(connection, std::move(reply), id);
      };
      if (!scheduleFileTask("on_file_received", [=, sections =
                                                        std::move(sections)](
                                                    Server &self) {
            CommandResponseState state = RESPONSE_STATE_FAILURE;
            {
              Module::ScopedGilAcquire const scoped("Server.on_file_received");
              py::list list;
              for (const auto &s : sections) {
                list.append(py::bytes(s));
              }
              state =
                  self.py_onFileReceived
                      .call(self.shared_from_this(), station, ioa, nof, list)
                      .value_or(RESPONSE_STATE_FAILURE);
            }
            acknowledge(self, state == RESPONSE_STATE_SUCCESS);
          })) {
        acknowledge(*this, false);
      }
      return;
    }
    lock.unlock();
    unexpected();
    return;
  }

  default:
    lock.unlock();
    sendNegativeMirror(connection, asdu, CS101_COT_UNKNOWN_TYPE_ID);
    return;
  }

  lock.unlock();
  if (!frames.empty()) {
    queueReply(connection, std::move(frames), id);
  }
}
