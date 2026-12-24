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
 * @file ConnectionFile.cpp
 * @brief file transfer of the client (IEC 60870-5-101 7.4.11, 104 7.11,
 * V3 plan F2, DEC-16)
 *
 * @details lib60870 has no master-side file service. The receive thread only
 * decodes file frames into an inbox; the calling Python thread (GIL released)
 * drives the procedure step by step and waits for the next frame with the
 * supervision time of the call. One transfer per connection; received data
 * is bounded by Connection.max_file_size and the announced lengths while it
 * arrives; every section and the file are checked against their checksums.
 *
 * @package iec104-python
 * @namespace Remote
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "Client.h"
#include "module/ScopedGilAcquire.h"
#include "module/ScopedGilRelease.h"
#include "remote/Connection.h"
#include "remote/FileTransferError.h"

#include <pybind11/stl.h>

using namespace Remote;

namespace {

constexpr std::uint8_t SCQ_SELECT_FILE = 1;
constexpr std::uint8_t SCQ_REQUEST_FILE = 2;
constexpr std::uint8_t SCQ_DEACTIVATE_FILE = 3;
constexpr std::uint8_t SCQ_DELETE_FILE = 4;
constexpr std::uint8_t SCQ_REQUEST_SECTION = 6;
constexpr std::uint8_t LSQ_FILE = 1;
constexpr std::uint8_t LSQ_FILE_DEACTIVATED = 2;
constexpr std::uint8_t LSQ_SECTION = 3;
constexpr std::uint8_t LSQ_SECTION_DEACTIVATED = 4;
constexpr std::uint8_t AFQ_FILE_POSITIVE = 1;
constexpr std::uint8_t AFQ_FILE_NEGATIVE = 2;
constexpr std::uint8_t AFQ_SECTION_POSITIVE = 3;
constexpr std::uint8_t AFQ_SECTION_NEGATIVE = 4;
constexpr std::uint8_t ERROR_CHECKSUM = 2;
/// frames that may wait for the caller; far above one section of segments in
/// flight, a peer flooding beyond it aborts the transfer
constexpr std::size_t MAX_INBOX = 4096;
// entries of a spontaneous directory collected before they are reported
constexpr std::size_t MAX_DIRECTORY_ENTRIES = 4096;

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

/// ends the collection of frames on every exit path
struct TransferGuard {
  Connection *connection;
  std::function<void()> end;
  ~TransferGuard() { end(); }
};

} // namespace

// ---------------------------------------------------------------- options

std::uint_fast32_t Connection::getMaxFileSize() const {
  return maxFileSize.load();
}

void Connection::setMaxFileSize(const std::uint_fast32_t value) {
  if (value < 1 || value > Object::FileInfo::MAX_LENGTH) {
    throw std::invalid_argument("max_file_size must be 1..16777215");
  }
  maxFileSize.store(value);
}

void Connection::setOnFileDirectoryCallback(py::object &callable) {
  py_onFileDirectory.reset(callable);
}

// ---------------------------------------------------------------- receive

void Connection::handleFileAsdu(CS101_ASDU asdu) {
  const auto type = CS101_ASDU_getTypeID(asdu);
  const auto cot = CS101_ASDU_getCOT(asdu);
  const auto ca = static_cast<std::uint16_t>(CS101_ASDU_getCA(asdu));
  const auto station = getStation(ca);
  const auto stationTime =
      station ? station->getTimeSettings() : Object::StationTime{};

  FileFrame frame;
  frame.type = type;
  frame.cot = cot;
  frame.negative = CS101_ASDU_isNegative(asdu);
  frame.ca = ca;

  const int count = CS101_ASDU_getNumberOfElements(asdu);
  for (int i = 0; i < count; ++i) {
    IoGuard const element{CS101_ASDU_getElement(asdu, i)};
    if (!element.io) {
      return; // malformed, lib60870 could not decode it
    }
    const auto ioa = static_cast<std::uint32_t>(
        InformationObject_getObjectAddress(element.io));
    if (i == 0) {
      frame.ioa = ioa;
    }
    switch (type) {
    case F_FR_NA_1: {
      auto o = reinterpret_cast<FileReady>(element.io);
      frame.nof = FileReady_getNOF(o);
      frame.length = FileReady_getLengthOfFile(o);
      frame.qualifier = FileReady_getFRQ(o);
    } break;
    case F_SR_NA_1: {
      auto o = reinterpret_cast<SectionReady>(element.io);
      frame.nof = SectionReady_getNOF(o);
      frame.nos = SectionReady_getNameOfSection(o);
      frame.length = SectionReady_getLengthOfSection(o);
      frame.qualifier = SectionReady_getSRQ(o);
    } break;
    case F_SC_NA_1: {
      auto o = reinterpret_cast<FileCallOrSelect>(element.io);
      frame.nof = FileCallOrSelect_getNOF(o);
      frame.nos = FileCallOrSelect_getNameOfSection(o);
      frame.qualifier = FileCallOrSelect_getSCQ(o);
    } break;
    case F_LS_NA_1: {
      auto o = reinterpret_cast<FileLastSegmentOrSection>(element.io);
      frame.nof = FileLastSegmentOrSection_getNOF(o);
      frame.nos = FileLastSegmentOrSection_getNameOfSection(o);
      frame.qualifier = FileLastSegmentOrSection_getLSQ(o);
      frame.chs = FileLastSegmentOrSection_getCHS(o);
    } break;
    case F_AF_NA_1: {
      auto o = reinterpret_cast<FileACK>(element.io);
      frame.nof = FileACK_getNOF(o);
      frame.nos = FileACK_getNameOfSection(o);
      frame.qualifier = FileACK_getAFQ(o);
    } break;
    case F_SG_NA_1: {
      auto o = reinterpret_cast<FileSegment>(element.io);
      frame.nof = FileSegment_getNOF(o);
      frame.nos = FileSegment_getNameOfSection(o);
      frame.data.assign(
          reinterpret_cast<const char *>(FileSegment_getSegmentData(o)),
          FileSegment_getLengthOfSegment(o));
    } break;
    case F_DR_TA_1: {
      auto o = reinterpret_cast<FileDirectory>(element.io);
      const auto sof = FileDirectory_getSOF(o);
      std::optional<Object::DateTime> created;
      if (auto time = FileDirectory_getCreationTime(o)) {
        created = stationTime.decode(*time);
      }
      try {
        frame.entries.push_back(std::make_shared<Object::FileInfo>(
            ioa, FileDirectory_getNOF(o),
            std::min<std::uint32_t>(FileDirectory_getLengthOfFile(o),
                                    Object::FileInfo::MAX_LENGTH),
            created, (sof & 0x40) != 0, static_cast<std::uint8_t>(sof & 0x1F)));
      } catch (const std::exception &) {
        // name of file 0 from a peer: not a valid entry, skipped
      }
      frame.lastEntry = frame.lastEntry || (sof & 0x20) != 0;
    } break;
    default:
      break;
    }
  }

  // a spontaneous directory is reported, no transfer is involved
  if (type == F_DR_TA_1 && cot == CS101_COT_SPONTANEOUS) {
    if (!station || !py_onFileDirectory.is_set()) {
      clearSpontaneousDirectory();
      return;
    }
    // a directory may span several ASDUs (101 7.3.6.7: only runs of
    // consecutive addresses share one); it is reported as a whole, when the
    // entry with the LFD bit arrived
    {
      std::lock_guard<std::mutex> const lock(file_inbox_mutex);
      auto &collected = spontaneousDirectory[ca];
      for (auto &entry : frame.entries) {
        collected.push_back(std::move(entry));
      }
      // a peer that never sets LFD must not grow the list without end: the
      // entries collected so far are reported then
      if (!frame.lastEntry && collected.size() < MAX_DIRECTORY_ENTRIES) {
        return;
      }
      frame.entries = std::move(collected);
      spontaneousDirectory.erase(ca);
    }
    if (auto c = getClient()) {
      auto token = c->acquireNotificationToken("on_file_directory");
      if (!token) {
        return;
      }
      std::weak_ptr<Connection> weakSelf = shared_from_this();
      c->scheduleTask([weakSelf, station, entries = std::move(frame.entries),
                       token]() {
        auto self = weakSelf.lock();
        if (!self) {
          return;
        }
        Module::ScopedGilAcquire const scoped("Connection.on_file_directory");
        py::tuple tuple(entries.size());
        for (std::size_t i = 0; i < entries.size(); ++i) {
          tuple[i] = py::cast(entries[i]);
        }
        self->py_onFileDirectory.call(self, station, tuple);
      });
    }
    return;
  }

  {
    std::lock_guard<std::mutex> const lock(file_inbox_mutex);
    if (!fileTransferActive) {
      DEBUG_PRINT(Debug::Connection, "file] Drop frame without transfer");
      return;
    }
    if (fileInbox.size() >= MAX_INBOX) {
      fileInboxOverflow = true;
    } else {
      fileInbox.push_back(std::move(frame));
    }
  }
  file_cv.notify_all();
}

void Connection::clearSpontaneousDirectory() {
  std::lock_guard<std::mutex> const lock(file_inbox_mutex);
  spontaneousDirectory.clear();
}

void Connection::beginFileTransfer() {
  if (isOwnThread() || Module::CallbackScope::active()) {
    throw std::runtime_error(
        "A file transfer cannot run in a callback: the callback blocks the "
        "thread that called it until the transfer ended. Call it from "
        "another thread");
  }
  std::lock_guard<std::mutex> const lock(file_inbox_mutex);
  fileInbox.clear();
  fileInboxOverflow = false;
  fileTransferActive = true;
}

void Connection::endFileTransfer() {
  std::lock_guard<std::mutex> const lock(file_inbox_mutex);
  fileInbox.clear();
  fileTransferActive = false;
}

std::optional<Connection::FileFrame> Connection::awaitFileFrame(
    const std::chrono::steady_clock::time_point deadline) {
  std::unique_lock<std::mutex> lock(file_inbox_mutex);
  while (true) {
    if (fileInboxOverflow) {
      throw FileTransferError("File transfer aborted: too many frames");
    }
    if (!fileInbox.empty()) {
      auto frame = std::move(fileInbox.front());
      fileInbox.pop_front();
      return frame;
    }
    const auto now = std::chrono::steady_clock::now();
    if (now >= deadline || !isOpen()) {
      return std::nullopt;
    }
    // re-check the connection state now and then: closing does not notify
    file_cv.wait_until(
        lock, std::min(deadline, now + std::chrono::milliseconds(100)));
  }
}

bool Connection::sendFileObject(const CS101_CauseOfTransmission cot,
                                const std::uint16_t ca, InformationObject io) {
  IoGuard const guard{io};
  if (!io) {
    return false;
  }
  auto *params = CS104_Connection_getAppLayerParameters(connection);
  CS101_ASDU asdu = CS101_ASDU_create(
      params, false, cot, originatorAddress.load(), ca, false, false);
  if (!asdu) {
    return false;
  }
  CS101_ASDU_addInformationObject(asdu, io);
  // a file is many frames: wait while the transmit window (k) is full
  bool sent = false;
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(5000);
  while (isOpen() && std::chrono::steady_clock::now() < deadline) {
    {
      std::lock_guard<Module::GilAwareMutex> const lock(connection_mutex);
      if (!CS104_Connection_isTransmitBufferFull(connection)) {
        sent = CS104_Connection_sendASDU(connection, asdu);
        break;
      }
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  CS101_ASDU_destroy(asdu);
  return sent;
}

// ---------------------------------------------------------------- procedures

std::vector<std::shared_ptr<Object::FileInfo>>
Connection::readDirectory(const std::uint_fast16_t commonAddress,
                          const std::uint_fast32_t ioa,
                          const std::uint_fast32_t timeout_ms) {
  Module::ScopedGilRelease const scoped("Connection.read_directory");
  std::unique_lock<std::mutex> call(file_call_mutex, std::try_to_lock);
  if (!call.owns_lock()) {
    throw FileTransferError("Another file transfer of this connection runs");
  }
  if (!isStarted()) {
    throw FileTransferError("Connection not started");
  }
  const auto ca = static_cast<std::uint16_t>(commonAddress);
  beginFileTransfer();
  TransferGuard const guard{this, [this]() { endFileTransfer(); }};

  if (!sendFileObject(
          CS101_COT_REQUEST, ca,
          reinterpret_cast<InformationObject>(FileCallOrSelect_create(
              nullptr, static_cast<int>(ioa), 0, 0, 0)))) {
    throw FileTransferError("Cannot send the directory call");
  }
  std::vector<std::shared_ptr<Object::FileInfo>> entries;
  while (true) {
    auto frame = awaitFileFrame(std::chrono::steady_clock::now() +
                                std::chrono::milliseconds(timeout_ms));
    if (!frame) {
      throw FileTransferError("No directory within the supervision time");
    }
    if (frame->ca != ca || frame->cot != CS101_COT_REQUEST) {
      continue;
    }
    if (frame->negative) {
      throw FileTransferError("Directory call refused");
    }
    if (frame->type != F_DR_TA_1) {
      continue;
    }
    for (auto &entry : frame->entries) {
      entries.push_back(std::move(entry));
    }
    if (frame->lastEntry) {
      return entries;
    }
  }
}

std::vector<std::string> Connection::readFile(
    const std::uint_fast16_t commonAddress, const std::uint_fast32_t ioa,
    const std::uint_fast16_t nameOfFile, const std::uint_fast32_t timeout_ms) {
  Module::ScopedGilRelease const scoped("Connection.read_file");
  std::unique_lock<std::mutex> call(file_call_mutex, std::try_to_lock);
  if (!call.owns_lock()) {
    throw FileTransferError("Another file transfer of this connection runs");
  }
  if (!isStarted()) {
    throw FileTransferError("Connection not started");
  }
  const auto ca = static_cast<std::uint16_t>(commonAddress);
  const auto nof = static_cast<std::uint16_t>(nameOfFile);
  const auto io = static_cast<int>(ioa);
  beginFileTransfer();
  TransferGuard const guard{this, [this]() { endFileTransfer(); }};

  const auto send = [&](InformationObject object) {
    return sendFileObject(CS101_COT_FILE_TRANSFER, ca, object);
  };
  const auto deactivate = [&]() {
    send(reinterpret_cast<InformationObject>(
        FileCallOrSelect_create(nullptr, io, nof, 0, SCQ_DEACTIVATE_FILE)));
  };
  // the next frame of this file; a negative mirror ends the transfer
  const auto next = [&]() -> FileFrame {
    while (true) {
      auto frame = awaitFileFrame(std::chrono::steady_clock::now() +
                                  std::chrono::milliseconds(timeout_ms));
      if (!frame) {
        deactivate();
        throw FileTransferError("File transfer timed out");
      }
      if (frame->ca != ca || frame->ioa != ioa) {
        continue;
      }
      if (frame->negative) {
        throw FileTransferError("File transfer refused by the server (cause " +
                                std::to_string(frame->cot) + ")");
      }
      if (frame->nof != nof) {
        continue;
      }
      return std::move(*frame);
    }
  };

  if (!send(reinterpret_cast<InformationObject>(
          FileCallOrSelect_create(nullptr, io, nof, 0, SCQ_SELECT_FILE)))) {
    throw FileTransferError("Cannot send the file selection");
  }
  FileFrame ready;
  do {
    ready = next();
  } while (ready.type != F_FR_NA_1);
  if ((ready.qualifier & 0x80) != 0) {
    throw FileTransferError("File selection refused by the server");
  }
  const auto fileLength = ready.length;
  if (fileLength > maxFileSize.load()) {
    deactivate();
    throw FileTransferError("File of " + std::to_string(fileLength) +
                            " octets exceeds max_file_size");
  }
  send(reinterpret_cast<InformationObject>(
      FileCallOrSelect_create(nullptr, io, nof, 0, SCQ_REQUEST_FILE)));

  std::vector<std::string> sections;
  std::string all;
  std::string buffer;
  std::uint32_t sectionLength = 0;
  bool receiving = false;
  int retries = 0;
  while (true) {
    auto frame = next();
    const auto expected = static_cast<std::uint8_t>(sections.size() + 1);
    switch (frame.type) {
    case F_SR_NA_1: {
      if ((frame.qualifier & 0x80) != 0) {
        break; // not ready yet
      }
      if (frame.nos != expected || frame.length == 0 ||
          all.size() + frame.length > fileLength) {
        deactivate();
        throw FileTransferError(
            "Unexpected section " + std::to_string(frame.nos), 5);
      }
      sectionLength = frame.length;
      buffer.clear();
      receiving = true;
      send(reinterpret_cast<InformationObject>(FileCallOrSelect_create(
          nullptr, io, nof, frame.nos, SCQ_REQUEST_SECTION)));
    } break;
    case F_SG_NA_1: {
      if (!receiving || frame.nos != expected ||
          buffer.size() + frame.data.size() > sectionLength) {
        deactivate();
        throw FileTransferError("Unexpected segment", 3);
      }
      buffer += frame.data;
    } break;
    case F_LS_NA_1: {
      const auto lsq = frame.qualifier;
      if (lsq == LSQ_FILE_DEACTIVATED || lsq == LSQ_SECTION_DEACTIVATED) {
        throw FileTransferError("File transfer aborted by the server");
      }
      if (lsq == LSQ_SECTION && receiving && frame.nos == expected) {
        receiving = false;
        if (buffer.size() == sectionLength && checksum(buffer) == frame.chs) {
          send(reinterpret_cast<InformationObject>(FileACK_create(
              nullptr, io, nof, frame.nos, AFQ_SECTION_POSITIVE)));
          all += buffer;
          sections.push_back(std::move(buffer));
          buffer.clear();
          retries = 0;
          break;
        }
        // a failed section is requested once more
        if (retries++ > 0) {
          deactivate();
          throw FileTransferError("Section checksum failed", ERROR_CHECKSUM);
        }
        send(reinterpret_cast<InformationObject>(
            FileACK_create(nullptr, io, nof, frame.nos,
                           static_cast<uint8_t>(AFQ_SECTION_NEGATIVE |
                                                (ERROR_CHECKSUM << 4)))));
        break;
      }
      if (lsq == LSQ_FILE && !receiving) {
        const bool ok = all.size() == fileLength && checksum(all) == frame.chs;
        send(reinterpret_cast<InformationObject>(
            FileACK_create(nullptr, io, nof, 0,
                           ok ? AFQ_FILE_POSITIVE
                              : static_cast<uint8_t>(AFQ_FILE_NEGATIVE |
                                                     (ERROR_CHECKSUM << 4)))));
        if (!ok) {
          throw FileTransferError("File checksum or length failed",
                                  ERROR_CHECKSUM);
        }
        return sections;
      }
      deactivate();
      throw FileTransferError("Unexpected last segment or section", 3);
    }
    default:
      break; // other frames of this file are not part of a download
    }
  }
}

bool Connection::writeFile(const std::uint_fast16_t commonAddress,
                           const std::uint_fast32_t ioa,
                           const std::uint_fast16_t nameOfFile,
                           const std::vector<std::string> &sections,
                           const std::uint_fast32_t timeout_ms) {
  if (sections.size() > 255) {
    throw std::invalid_argument("A file has at most 255 sections");
  }
  std::string all;
  for (const auto &section : sections) {
    if (section.empty()) {
      throw std::invalid_argument("A section must not be empty");
    }
    all += section;
  }
  if (all.size() > Object::FileInfo::MAX_LENGTH) {
    throw std::invalid_argument("A file has at most 16777215 octets");
  }

  Module::ScopedGilRelease const scoped("Connection.write_file");
  std::unique_lock<std::mutex> call(file_call_mutex, std::try_to_lock);
  if (!call.owns_lock()) {
    throw FileTransferError("Another file transfer of this connection runs");
  }
  if (!isStarted()) {
    return false;
  }
  const auto ca = static_cast<std::uint16_t>(commonAddress);
  const auto nof = static_cast<std::uint16_t>(nameOfFile);
  const auto io = static_cast<int>(ioa);
  beginFileTransfer();
  TransferGuard const guard{this, [this]() { endFileTransfer(); }};

  const auto send = [&](InformationObject object) {
    return sendFileObject(CS101_COT_FILE_TRANSFER, ca, object);
  };
  // the next frame of this file of the given type, nullopt: give up
  const auto next = [&](const int type) -> std::optional<FileFrame> {
    while (true) {
      auto frame = awaitFileFrame(std::chrono::steady_clock::now() +
                                  std::chrono::milliseconds(timeout_ms));
      if (!frame) {
        return std::nullopt;
      }
      if (frame->ca != ca || frame->ioa != ioa) {
        continue;
      }
      if (frame->negative) {
        return std::nullopt;
      }
      if (frame->nof != nof) {
        continue;
      }
      if (frame->type == type || frame->type == F_FR_NA_1 ||
          (frame->type == F_SC_NA_1 &&
           (frame->qualifier & 0x0F) == SCQ_DEACTIVATE_FILE)) {
        return frame;
      }
    }
  };
  const auto abort = [&]() {
    send(reinterpret_cast<InformationObject>(FileLastSegmentOrSection_create(
        nullptr, io, nof, 0, LSQ_FILE_DEACTIVATED, 0)));
    return false;
  };
  const auto refusedOrAborted = [](const FileFrame &frame) {
    return frame.type == F_FR_NA_1 ||
           (frame.type == F_SC_NA_1 &&
            (frame.qualifier & 0x0F) == SCQ_DEACTIVATE_FILE);
  };

  if (!send(reinterpret_cast<InformationObject>(FileReady_create(
          nullptr, io, nof, static_cast<uint32_t>(all.size()), true)))) {
    return false;
  }
  auto call_ = next(F_SC_NA_1);
  if (!call_ || refusedOrAborted(*call_) ||
      (call_->qualifier & 0x0F) != SCQ_REQUEST_FILE) {
    return false;
  }

  auto *params = CS104_Connection_getAppLayerParameters(connection);
  const auto maxSegment =
      static_cast<std::size_t>(FileSegment_GetMaxDataSize(params));
  for (std::size_t i = 0; i < sections.size(); ++i) {
    const auto nos = static_cast<std::uint8_t>(i + 1);
    const auto &data = sections[i];
    bool acknowledged = false;
    for (int attempt = 0; attempt < 2 && !acknowledged; ++attempt) {
      send(reinterpret_cast<InformationObject>(SectionReady_create(
          nullptr, io, nof, nos, static_cast<uint32_t>(data.size()), false)));
      auto sectionCall = next(F_SC_NA_1);
      if (!sectionCall || refusedOrAborted(*sectionCall) ||
          (sectionCall->qualifier & 0x0F) != SCQ_REQUEST_SECTION ||
          sectionCall->nos != nos) {
        return sectionCall ? abort() : false;
      }
      for (std::size_t offset = 0; offset < data.size(); offset += maxSegment) {
        const auto size = std::min(maxSegment, data.size() - offset);
        send(reinterpret_cast<InformationObject>(FileSegment_create(
            nullptr, io, nof, nos,
            reinterpret_cast<uint8_t *>(const_cast<char *>(data.data())) +
                offset,
            static_cast<uint8_t>(size))));
      }
      send(reinterpret_cast<InformationObject>(FileLastSegmentOrSection_create(
          nullptr, io, nof, nos, LSQ_SECTION, checksum(data))));
      auto sectionAck = next(F_AF_NA_1);
      if (!sectionAck || refusedOrAborted(*sectionAck)) {
        return false;
      }
      acknowledged = (sectionAck->qualifier & 0x0F) == AFQ_SECTION_POSITIVE;
    }
    if (!acknowledged) {
      return abort(); // the section failed twice
    }
  }

  send(reinterpret_cast<InformationObject>(FileLastSegmentOrSection_create(
      nullptr, io, nof, static_cast<uint8_t>(sections.size()), LSQ_FILE,
      checksum(all))));
  auto fileAck = next(F_AF_NA_1);
  return fileAck && fileAck->type == F_AF_NA_1 &&
         (fileAck->qualifier & 0x0F) == AFQ_FILE_POSITIVE;
}

bool Connection::deleteFile(const std::uint_fast16_t commonAddress,
                            const std::uint_fast32_t ioa,
                            const std::uint_fast16_t nameOfFile,
                            const std::uint_fast32_t timeout_ms) {
  Module::ScopedGilRelease const scoped("Connection.delete_file");
  std::unique_lock<std::mutex> call(file_call_mutex, std::try_to_lock);
  if (!call.owns_lock()) {
    throw FileTransferError("Another file transfer of this connection runs");
  }
  if (!isStarted()) {
    return false;
  }
  const auto ca = static_cast<std::uint16_t>(commonAddress);
  beginFileTransfer();
  TransferGuard const guard{this, [this]() { endFileTransfer(); }};
  if (!sendFileObject(
          CS101_COT_FILE_TRANSFER, ca,
          reinterpret_cast<InformationObject>(FileCallOrSelect_create(
              nullptr, static_cast<int>(ioa), static_cast<uint16_t>(nameOfFile),
              0, SCQ_DELETE_FILE)))) {
    return false;
  }
  while (auto frame = awaitFileFrame(std::chrono::steady_clock::now() +
                                     std::chrono::milliseconds(timeout_ms))) {
    if (frame->ca != ca || frame->ioa != ioa) {
      continue;
    }
    if (frame->negative) {
      return false;
    }
    if (frame->type == F_FR_NA_1 && frame->nof == nameOfFile) {
      return (frame->qualifier & 0x80) == 0;
    }
  }
  return false;
}

bool Connection::queryLog(const std::uint_fast16_t commonAddress,
                          const std::uint_fast32_t ioa,
                          const std::uint_fast16_t nameOfFile,
                          const std::optional<Object::DateTime> &start,
                          const std::optional<Object::DateTime> &stop,
                          const std::uint_fast32_t timeout_ms) {
  const auto ca = static_cast<std::uint16_t>(commonAddress);
  const auto station = getStation(ca);
  const auto stationTime =
      station ? station->getTimeSettings() : Object::StationTime{};
  // an empty time tag (all octets 0) means no limit (104 8.9)
  sCP56Time2a startTime{};
  sCP56Time2a stopTime{};
  if (start) {
    stationTime.encode(*start, startTime);
  }
  if (stop) {
    stationTime.encode(*stop, stopTime);
  }

  Module::ScopedGilRelease const scoped("Connection.query_log");
  std::unique_lock<std::mutex> call(file_call_mutex, std::try_to_lock);
  if (!call.owns_lock()) {
    throw FileTransferError("Another file transfer of this connection runs");
  }
  if (!isStarted()) {
    return false;
  }
  beginFileTransfer();
  TransferGuard const guard{this, [this]() { endFileTransfer(); }};
  if (!sendFileObject(CS101_COT_FILE_TRANSFER, ca,
                      reinterpret_cast<InformationObject>(
                          QueryLog_create(nullptr, static_cast<int>(ioa),
                                          static_cast<uint16_t>(nameOfFile),
                                          &startTime, &stopTime)))) {
    return false;
  }
  while (auto frame = awaitFileFrame(std::chrono::steady_clock::now() +
                                     std::chrono::milliseconds(timeout_ms))) {
    if (frame->ca != ca || frame->ioa != ioa) {
      continue;
    }
    if (frame->negative) {
      return false;
    }
    if (frame->type == F_FR_NA_1 && frame->nof == nameOfFile) {
      return (frame->qualifier & 0x80) == 0;
    }
  }
  return false;
}
