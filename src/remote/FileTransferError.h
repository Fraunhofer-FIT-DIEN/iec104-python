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
 * @file FileTransferError.h
 * @brief failed file transfer of a client (V3 plan F2)
 *
 * @package iec104-python
 * @namespace Remote
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */
#ifndef C104_REMOTE_FILETRANSFERERROR_H
#define C104_REMOTE_FILETRANSFERERROR_H

#include <stdexcept>
#include <string>

namespace Remote {

/**
 * @brief a file transfer failed (python: c104.FileTransferError)
 * @details code is the error code of the SCQ/AFQ high nibble (101 7.2.6.30,
 * 7.2.6.32): 1 memory not available, 2 checksum failed, 3 unexpected
 * service, 4 unexpected name of file, 5 unexpected name of section; 0 for a
 * refusal, a limit, a timeout or a lost connection
 */
class FileTransferError : public std::runtime_error {
public:
  FileTransferError(const std::string &message, const int code = 0)
      : std::runtime_error(message), code(code) {}

  [[nodiscard]] int getCode() const { return code; }

private:
  int code;
};

} // namespace Remote

#endif // C104_REMOTE_FILETRANSFERERROR_H
