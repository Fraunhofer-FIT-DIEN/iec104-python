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
 * @file FileInfo.h
 * @brief entry of a file directory (F_DR_TA_1, V3 plan F1)
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */
#ifndef C104_OBJECT_FILEINFO_H
#define C104_OBJECT_FILEINFO_H

#include <cstdint>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>

#include "constants.h"
#include "object/DateTime.h"

namespace Object {

/**
 * @brief one file or subdirectory of a directory (101 7.3.6.7)
 * @details the module moves bytes only (DEC-16): name of file, length and
 * status are passed through; LFD (last file of directory) and FA (file
 * active) are set by the module
 */
class FileInfo {
public:
  /// @brief largest length of a file or section (101 7.2.6.35)
  static constexpr std::uint32_t MAX_LENGTH = 16777215;

  /**
   * @throws std::invalid_argument for an address above 16777215, name of
   * file 0, a length above 16777215 or a status above 31
   */
  FileInfo(const std::uint32_t ioa, const std::uint16_t nameOfFile,
           const std::uint32_t length = 0,
           std::optional<DateTime> createdAt = std::nullopt,
           const bool isDirectory = false, const std::uint8_t status = 0)
      : ioa(ioa), nameOfFile(nameOfFile), length(length),
        createdAt(std::move(createdAt)), directory(isDirectory),
        status(status) {
    if (ioa > MAX_INFORMATION_OBJECT_ADDRESS) {
      throw std::invalid_argument("Invalid information object address " +
                                  std::to_string(ioa));
    }
    if (nameOfFile == 0) {
      throw std::invalid_argument(
          "Name of file 0 is not used (IEC 60870-5-101 7.2.6.33)");
    }
    if (length > MAX_LENGTH) {
      throw std::invalid_argument("Length of file exceeds 16777215 octets");
    }
    if (status > 31) {
      throw std::invalid_argument("Status of file exceeds 31 (5 bits)");
    }
  }

  [[nodiscard]] std::uint32_t getIOA() const { return ioa; }
  [[nodiscard]] std::uint16_t getNameOfFile() const { return nameOfFile; }
  [[nodiscard]] std::uint32_t getLength() const { return length; }
  [[nodiscard]] const std::optional<DateTime> &getCreatedAt() const {
    return createdAt;
  }
  [[nodiscard]] bool isDirectory() const { return directory; }
  [[nodiscard]] std::uint8_t getStatus() const { return status; }

  [[nodiscard]] std::string toString() const {
    std::ostringstream oss;
    oss << "<c104.FileInfo io_address=" << ioa
        << ", name_of_file=" << nameOfFile << ", length=" << length
        << ", is_directory=" << (directory ? "True" : "False")
        << ", status=" << static_cast<int>(status) << ">";
    return oss.str();
  }

private:
  std::uint32_t ioa;
  std::uint16_t nameOfFile;
  std::uint32_t length;
  std::optional<DateTime> createdAt;
  bool directory;
  std::uint8_t status;
};

} // namespace Object

#endif // C104_OBJECT_FILEINFO_H
