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
 * @file Helper.h
 * @brief formatter and shared functionality related to lib60870-C
 *
 * @package iec104-python
 * @namespace Remote
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#ifndef C104_REMOTE_HELPER_H
#define C104_REMOTE_HELPER_H

// short address not allowed for 104 (only 101) #define
// IEC60870_GLOBAL_COMMON_ADDRESS_SHORT 255
#define IEC60870_GLOBAL_COMMON_ADDRESS 65535

#define IEC60870_FORMAT_OFFSET 2
#define IEC60870_TYPEID_OFFSET 6
#define IEC60870_STRUCTURE_OFFSET 7
#define IEC60870_MSGINFO_OFFSET 8
#define IEC60870_SOURCECA_OFFSET 9
#define IEC60870_TARGETCA1_OFFSET 10
#define IEC60870_TARGETCA2_OFFSET 11
#define IEC60870_OBJECT_OFFSET 12

#include <iec60870_common.h>
#include <iostream>
#include <pybind11/pybind11.h>

namespace py = pybind11;

namespace Remote {
/**
 * @brief test if the common address is valid and identifies a single station
 * @param commonAddress address to be tested
 * @return if the common address identifies a single station
 */
bool isSingleCommonAddress(std::uint_fast16_t commonAddress);

/**
 * @brief test if common address is a broadcast address
 * @param commonAddress address to be tested
 * @return if common address is a broadcast address
 */
bool isGlobalCommonAddress(std::uint_fast16_t commonAddress);

/**
 * @brief deep copy an ASDU that references the given application layer
 * parameters instead of the parameters of the source ASDU
 * @details CS101_ASDU_clone keeps the parameter pointer of the source, so a
 * clone can never outlive the owner of the source parameters. Use this helper
 * whenever the copy must be bound to a different (longer living) parameter
 * block.
 * @param source ASDU to copy
 * @param parameters parameter block the copy refers to, must outlive the copy
 * @return heap allocated ASDU (free via CS101_ASDU_destroy) or nullptr
 */
CS101_ASDU cloneAsdu(CS101_ASDU source, CS101_AppLayerParameters parameters);

/**
 * @brief the octets of an ASDU, from the type identification to the last
 * information object
 * @param asdu ASDU, created with parameters
 * @param parameters application layer parameters of asdu
 */
std::string asduBytes(CS101_ASDU asdu, CS101_AppLayerParameters parameters);

/**
 * @brief wrap octets as ASDU without checking their content
 * @details CS101_ASDU_createFromBuffer refuses an ASDU whose payload is
 * shorter than its type and number of objects demand. A test tool has to be
 * able to send exactly that, so only the length is checked here.
 * @param target storage of the ASDU, must outlive the returned pointer
 * @param parameters application layer parameters, must outlive the ASDU
 * @param data octets from the type identification on
 * @return ASDU that lives in target
 * @throws std::invalid_argument if data is shorter than the ASDU header or
 * longer than the largest ASDU
 */
CS101_ASDU asduFromBytes(sCS101_StaticASDU &target,
                         CS101_AppLayerParameters parameters,
                         const std::string &data);

/**
 * @brief type identification octet of an ASDU as integer
 * @details CS101_ASDU_getTypeID() returns the octet as IEC60870_5_TypeID,
 * which cannot hold a peer value above 127 in C++ (enumeration without fixed
 * underlying type, undefined behaviour). The octet precedes the payload by
 * the ASDU header length (type, VSQ, COT, CA) in every lib60870 ASDU.
 * @param asdu ASDU, created with parameters
 * @param parameters application layer parameters of asdu
 * @return octet 0..255
 */
unsigned rawTypeId(CS101_ASDU asdu, CS101_AppLayerParameters parameters);

/**
 * @brief type identification of an ASDU, checked
 * @throws std::invalid_argument if the octet is above 127
 */
IEC60870_5_TypeID typeIdOf(CS101_ASDU asdu,
                           CS101_AppLayerParameters parameters);

/**
 * @brief convert a raw message byte stream to a humanly readable string
 * @param msg pointer to first character of message
 * @param msgSize character count of message
 * @return string
 */
std::string rawMessageFormatter(const uint_fast8_t *msg, int msgSize);

/**
 * @brief convert a raw message byte stream to a humanly readable string
 * @param msg pointer to first character of message
 * @param msgSize character count of message
 * @return string
 */
py::dict rawMessageDictionaryFormatter(const uint_fast8_t *msg, int msgSize);

/**
 * @brief convert a CP56Time2a timestamp to a readable date time string
 * @param time formatted as CP56Time2a
 * @return time formatted as string
 */
std::string CP56Time2a_toString(CP56Time2a time);

/**
 * @brief validate ip and port and join them to a connectionString
 * @param ip ip address or hostname of remote server
 * @param port port address of remote server
 * @return connectionString (ip:port)
 */
std::string connectionStringFormatter(const std::string &ip,
                                      uint_fast16_t port);

/**
 * @brief test if a path is an existing, readable regular file
 * @param name file path
 * @return if file is readable or not
 */
bool file_exists(const std::string &name);

/**
 * @brief report the exception that is being handled, without throwing
 * @details lib60870 calls the handlers of Server and Connection from its own
 * threads, which are C code: an exception that leaves a handler terminates
 * the process. Call this inside the catch block of such a handler. The
 * message is truncated, so a failure driven by a peer cannot flood the log.
 * @param owner name of the class, e.g. "Server"
 * @param site name of the handler
 * @return the text written to stderr, empty if not even that was possible
 */
std::string reportContainedFailure(const char *owner,
                                   const char *site) noexcept;

} // namespace Remote

#endif // C104_REMOTE_HELPER_H
