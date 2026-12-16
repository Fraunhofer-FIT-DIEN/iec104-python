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
 * @file Helper.cpp
 * @brief formatter and shared functionality related to lib60870-C
 *
 * @package iec104-python
 * @namespace Remote
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "Helper.h"
#include "module/ScopedGilAcquire.h"
#include "types.h"

#include <sys/stat.h>
#include <sys/types.h>

namespace {
/// largest IEC60870_5_TypeID (F_SC_NB_1), the enum's valid range is 0..127
constexpr unsigned MAX_TYPE_ID = 127;
} // namespace

bool Remote::isSingleCommonAddress(const std::uint_fast16_t commonAddress) {
  return 0 < commonAddress && IEC60870_GLOBAL_COMMON_ADDRESS > commonAddress;
}

bool Remote::isGlobalCommonAddress(const std::uint_fast16_t commonAddress) {
  return IEC60870_GLOBAL_COMMON_ADDRESS == commonAddress;
}

unsigned Remote::rawTypeId(CS101_ASDU asdu,
                           CS101_AppLayerParameters parameters) {
  const int headerLength = 2 + parameters->sizeOfCOT + parameters->sizeOfCA;
  // payload = asdu + header length in CS101_ASDU_create, _createFromBuffer
  // and _initializeStatic: the octet lies in the same buffer
  return CS101_ASDU_getPayload(asdu)[-headerLength];
}

std::string Remote::asduBytes(CS101_ASDU asdu,
                              CS101_AppLayerParameters parameters) {
  const int headerLength = 2 + parameters->sizeOfCOT + parameters->sizeOfCA;
  const int payloadSize = CS101_ASDU_getPayloadSize(asdu);
  // the header precedes the payload in the same buffer, see rawTypeId
  return {reinterpret_cast<const char *>(CS101_ASDU_getPayload(asdu)) -
              headerLength,
          static_cast<std::size_t>(headerLength +
                                   (payloadSize > 0 ? payloadSize : 0))};
}

CS101_ASDU Remote::asduFromBytes(sCS101_StaticASDU &target,
                                 CS101_AppLayerParameters parameters,
                                 const std::string &data) {
  const std::size_t headerLength =
      2 + parameters->sizeOfCOT + parameters->sizeOfCA;
  // IEC 60870-5-104: APDU of 253 octets, 4 of them control field
  const std::size_t maxLength =
      (parameters->maxSizeOfASDU > 0 && parameters->maxSizeOfASDU < 249)
          ? static_cast<std::size_t>(parameters->maxSizeOfASDU)
          : 249;
  if (data.size() < headerLength || data.size() > maxLength) {
    throw std::invalid_argument("An ASDU has " + std::to_string(headerLength) +
                                " to " + std::to_string(maxLength) +
                                " octets, got " + std::to_string(data.size()));
  }
  target.parameters = parameters;
  target.asdu = target.encodedData;
  target.asduHeaderLength = static_cast<int>(headerLength);
  target.payload = target.encodedData + headerLength;
  target.payloadSize = static_cast<int>(data.size() - headerLength);
  std::memcpy(target.encodedData, data.data(), data.size());
  // same layout as the private struct sCS101_ASDU, lib60870 casts alike
  // (CS101_ASDU_initializeStatic)
  return reinterpret_cast<CS101_ASDU>(&target);
}

IEC60870_5_TypeID Remote::typeIdOf(CS101_ASDU asdu,
                                   CS101_AppLayerParameters parameters) {
  const unsigned raw = rawTypeId(asdu, parameters);
  if (raw > MAX_TYPE_ID) {
    throw std::invalid_argument("Unknown type identification " +
                                std::to_string(raw));
  }
  return static_cast<IEC60870_5_TypeID>(raw);
}

CS101_ASDU Remote::cloneAsdu(CS101_ASDU source,
                             CS101_AppLayerParameters parameters) {
  if (!source || !parameters) {
    return nullptr;
  }
  CS101_ASDU copy = CS101_ASDU_create(
      parameters, CS101_ASDU_isSequence(source), CS101_ASDU_getCOT(source),
      CS101_ASDU_getOA(source), CS101_ASDU_getCA(source),
      CS101_ASDU_isTest(source), CS101_ASDU_isNegative(source));
  if (!copy) {
    return nullptr;
  }
  // copy the octet unchanged (may be above 127, see rawTypeId)
  CS101_ASDU_getPayload(
      copy)[-(2 + parameters->sizeOfCOT + parameters->sizeOfCA)] =
      static_cast<uint8_t>(rawTypeId(source, parameters));
  CS101_ASDU_setNumberOfElements(copy, CS101_ASDU_getNumberOfElements(source));
  if (!CS101_ASDU_addPayload(copy, CS101_ASDU_getPayload(source),
                             CS101_ASDU_getPayloadSize(source))) {
    CS101_ASDU_destroy(copy);
    return nullptr;
  }
  return copy;
}

std::string Remote::rawMessageFormatter(const uint_fast8_t *msg,
                                        const int msgSize) {
  std::string s;

  // Guard: the buffer must be long enough to safely read the start octet,
  // the length octet and the first control-field octet (offset 0..2). A
  // shorter buffer cannot be parsed and would otherwise cause an out-of-bounds
  // read (CWE-125) when fed from e.g. an on_receive_raw handler.
  if (msgSize < 4) {
    s += "INVALID_MESSAGE";
    return s;
  }

  // clamp to max apdu length
  const auto clampedMsgSize = static_cast<size_t>(std::min(msgSize, 255));
  // authoritative APDU length: 2 start/length octets plus the length octet
  const auto messageSize =
      std::min(clampedMsgSize, static_cast<size_t>(2) + msg[1]);

  /*
  for (int i = 0; i < messageSize; i++) {
      char buffer[6];
      snprintf(buffer, 5, "%02x ", msg[i]);
      s += buffer;
  }
  return s;*/

  if (msg[IEC60870_FORMAT_OFFSET] & 0b00000001) {
    if (msg[IEC60870_FORMAT_OFFSET] & 0b00000010) {
      s += "U-Format";
      if (msg[IEC60870_FORMAT_OFFSET] & 0b00000100) {
        s += " | StartDT act";
      }
      if (msg[IEC60870_FORMAT_OFFSET] & 0b00001000) {
        s += " | StartDT con";
      }
      if (msg[IEC60870_FORMAT_OFFSET] & 0b00010000) {
        s += " | StopDT act";
      }
      if (msg[IEC60870_FORMAT_OFFSET] & 0b00100000) {
        s += " | StopDT con";
      }
      if (msg[IEC60870_FORMAT_OFFSET] & 0b01000000) {
        s += " | TestFR act";
      }
      if (msg[IEC60870_FORMAT_OFFSET] & 0b10000000) {
        s += " | TestFR con";
      }
    } else {
      s += "S-Format";
    }
  } else {
    s += "I-Format";

    uint8_t numberOfObjects = 0;
    bool sequence = false;

    // The I-format ASDU header spans offsets 6..11 and needs at least 12
    // octets in the buffer to be read safely.
    if (messageSize >= 12) {
      // peer data: IEC60870_5_TypeID has no fixed underlying type and ends at
      // 127, casting a larger octet to it is undefined behaviour
      const auto rawType = msg[IEC60870_TYPEID_OFFSET];
      if (rawType <= MAX_TYPE_ID) {
        s += " | " + std::string(TypeID_toString(
                         static_cast<IEC60870_5_TypeID>(rawType)));
      } else {
        s += " | UNKNOWN_TYPE_ID(" + std::to_string(rawType) + ")";
      }

      numberOfObjects =
          static_cast<uint8_t>(msg[IEC60870_STRUCTURE_OFFSET] & 0b01111111);
      sequence = static_cast<bool>(msg[IEC60870_STRUCTURE_OFFSET] & 0b10000000);

      auto cot = static_cast<CS101_CauseOfTransmission>(
          msg[IEC60870_MSGINFO_OFFSET] & 0b00111111);
      s += " | " + std::string(CS101_CauseOfTransmission_toString(cot));

      if (msg[IEC60870_MSGINFO_OFFSET] & 0b01000000) {
        s += " | NEGATIVE";
      } else {
        s += " | POSITIVE";
      }

      if (msg[IEC60870_MSGINFO_OFFSET] & 0b10000000) {
        s += " | TEST";
      }

      uint_fast16_t targetCommonAddress = msg[IEC60870_TARGETCA1_OFFSET] +
                                          (msg[IEC60870_TARGETCA2_OFFSET] << 8);
      if (targetCommonAddress == IEC60870_GLOBAL_COMMON_ADDRESS) {
        s += " | GLOBAL";
      } else {
        s += " | CA " + std::to_string(targetCommonAddress);
      }

      uint_fast16_t sourceCommonAddress = msg[IEC60870_SOURCECA_OFFSET];
      if (sourceCommonAddress > 0)
        s += " | OA " + std::to_string(sourceCommonAddress);
    }

    if (messageSize > IEC60870_OBJECT_OFFSET) {

      if (messageSize > IEC60870_OBJECT_OFFSET + 2) {
        uint_fast16_t firstIOA = msg[IEC60870_OBJECT_OFFSET] +
                                 (msg[IEC60870_OBJECT_OFFSET + 1] << 8) +
                                 (msg[IEC60870_OBJECT_OFFSET + 2] << 16);
        s += " | 1st IOA " + std::to_string(firstIOA);
      }

      if (numberOfObjects > 0) {
        if (sequence) {
          s += " | SEQUENCE[" + std::to_string(numberOfObjects) + "]";
        } else {
          s += " | LIST[" + std::to_string(numberOfObjects) + "]";
        }
      }
      s += " (";
      int i;
      for (i = IEC60870_OBJECT_OFFSET; i < static_cast<int>(messageSize); i++) {
        char buffer[6];
        snprintf(buffer, 5, "%02x ", msg[i]);
        s += buffer;
      }
      if (static_cast<int>(messageSize) < msgSize) {
        s += "...APDU_LENGTH_EXCEEDED";
      }
      s += ")";
    }
  }

  return s;
}

py::dict Remote::rawMessageDictionaryFormatter(const uint_fast8_t *msg,
                                               const int msgSize) {
  Module::ScopedGilAcquire gilAcquire("rawMessageDictionaryFormatter");
  py::dict d;

  // Guard: the buffer must be long enough to safely read the start octet,
  // the length octet and the first control-field octet (offset 0..2). A
  // shorter buffer cannot be parsed and would otherwise cause an out-of-bounds
  // read (CWE-125) when fed from e.g. an on_receive_raw handler.
  if (msgSize < 4) {
    d["format"] = "INVALID";
    return d;
  }

  // clamp to max apdu length
  const auto clampedMsgSize = static_cast<size_t>(std::min(msgSize, 255));
  // authoritative APDU length: 2 start/length octets plus the length octet
  const auto messageSize =
      std::min(clampedMsgSize, static_cast<size_t>(2) + msg[1]);

  /*
  for (int i = 0; i < messageSize; i++) {
      char buffer[6];
      snprintf(buffer, 5, "%02x ", msg[i]);
      s += buffer;
  }
  return s;*/

  if (msg[IEC60870_FORMAT_OFFSET] & 0b00000001) {
    if (msg[IEC60870_FORMAT_OFFSET] & 0b00000010) {
      d["format"] = "U";
      if (msg[IEC60870_FORMAT_OFFSET] & 0b00000100) {
        d["type"] = "STARTDT";
        d["cot"] = "ACT";
      }
      if (msg[IEC60870_FORMAT_OFFSET] & 0b00001000) {
        d["type"] = "STARTDT";
        d["cot"] = "CON";
      }
      if (msg[IEC60870_FORMAT_OFFSET] & 0b00010000) {
        d["type"] = "STOPDT";
        d["cot"] = "ACT";
      }
      if (msg[IEC60870_FORMAT_OFFSET] & 0b00100000) {
        d["type"] = "STOPDT";
        d["cot"] = "CON";
      }
      if (msg[IEC60870_FORMAT_OFFSET] & 0b01000000) {
        d["type"] = "TESTFR";
        d["cot"] = "ACT";
      }
      if (msg[IEC60870_FORMAT_OFFSET] & 0b10000000) {
        d["type"] = "TESTFR";
        d["cot"] = "CON";
      }
    } else {
      d["format"] = "S";
      if (messageSize >= 6) {
        d["rx"] = (static_cast<uint16_t>(msg[IEC60870_FORMAT_OFFSET + 2]) +
                   (msg[IEC60870_FORMAT_OFFSET + 3] << 8)) >>
                  1;
      }
    }
  } else {
    d["format"] = "I";

    // the frame sequence (tx/rx) counters live at offsets 2..5 and need at
    // least 6 octets to be read safely
    if (messageSize >= 6) {
      uint16_t rx = (static_cast<uint16_t>(msg[IEC60870_FORMAT_OFFSET + 2]) +
                     (msg[IEC60870_FORMAT_OFFSET + 3] << 8)) >>
                    1;
      d["tx"] = (static_cast<uint16_t>(msg[IEC60870_FORMAT_OFFSET]) +
                 (msg[IEC60870_FORMAT_OFFSET + 1] << 8)) >>
                1;
      d["rx"] = rx;
    }

    IEC60870_5_TypeID type = IEC60870_5_TypeID::M_SP_NA_1;

    // the ASDU header spans offsets 6..11 and needs at least 12 octets to be
    // read safely
    if (messageSize >= 12) {
      // peer data: see rawMessageFormatter, an octet above 127 is no type
      const auto rawType = msg[IEC60870_TYPEID_OFFSET];
      if (rawType <= MAX_TYPE_ID) {
        type = static_cast<IEC60870_5_TypeID>(rawType);
        d["type"] = type;
      } else {
        d["type"] = static_cast<int>(rawType);
      }

      d["numberOfObjects"] =
          static_cast<uint8_t>(msg[IEC60870_STRUCTURE_OFFSET] & 0b01111111);
      d["sequence"] =
          static_cast<bool>(msg[IEC60870_STRUCTURE_OFFSET] & 0b10000000);

      d["cot"] = static_cast<CS101_CauseOfTransmission>(
          msg[IEC60870_MSGINFO_OFFSET] & 0b00111111);
      d["negative"] =
          static_cast<bool>(msg[IEC60870_MSGINFO_OFFSET] & 0b01000000);
      d["test"] = static_cast<bool>(msg[IEC60870_MSGINFO_OFFSET] & 0b10000000);

      d["commonAddress"] =
          static_cast<uint16_t>(msg[IEC60870_TARGETCA1_OFFSET]) +
          (msg[IEC60870_TARGETCA2_OFFSET] << 8);
      d["originatorAddress"] =
          static_cast<uint8_t>(msg[IEC60870_SOURCECA_OFFSET]);
    }

    if (messageSize > IEC60870_OBJECT_OFFSET) {

      if (messageSize > IEC60870_OBJECT_OFFSET + 2) {
        d["firstInformationObjectAddress"] =
            static_cast<uint32_t>(msg[IEC60870_OBJECT_OFFSET]) +
            (msg[IEC60870_OBJECT_OFFSET + 1] << 8) +
            (msg[IEC60870_OBJECT_OFFSET + 2] << 16);

        if ((type >= C_SC_NA_1 && type <= C_SE_NC_1) ||
            (type >= C_SC_TA_1 && type <= C_SE_TC_1)) {
          if (messageSize > IEC60870_OBJECT_OFFSET + 3) {
            d["select"] =
                static_cast<bool>(msg[IEC60870_OBJECT_OFFSET + 3] >> 7);
          }
        }
      }

      std::string s;
      for (int i = IEC60870_OBJECT_OFFSET; i < static_cast<int>(messageSize);
           i++) {
        char buffer[6];
        snprintf(buffer, 5, "%02x ", msg[i]);
        s += buffer;
      }
      d["elements"] = s;
    }
  }

  return d;
}

std::string Remote::CP56Time2a_toString(CP56Time2a time) {
  char buffer[100];
  snprintf(buffer, 99, "%02i:%02i:%02i %02i/%02i/%04i",
           CP56Time2a_getHour(time), CP56Time2a_getMinute(time),
           CP56Time2a_getSecond(time), CP56Time2a_getDayOfMonth(time),
           CP56Time2a_getMonth(time) + 1, CP56Time2a_getYear(time) + 2000);

  return std::string(buffer);
}

std::string Remote::connectionStringFormatter(const std::string &ip,
                                              const uint_fast16_t port) {
  return (0 == port) ? ip + ":" + std::to_string(IEC_60870_5_104_DEFAULT_PORT)
                     : ip + ":" + std::to_string(port);
}

bool Remote::file_exists(const std::string &name) {
  // fopen(..., "r") alone also succeeds on directories (POSIX), so check for a
  // regular file first
  struct stat st {};
  if (stat(name.c_str(), &st) != 0 || (st.st_mode & S_IFMT) != S_IFREG) {
    return false;
  }
  if (FILE *file = fopen(name.c_str(), "r")) {
    fclose(file);
    return true;
  }
  return false;
}

std::string Remote::reportContainedFailure(const char *owner,
                                           const char *site) noexcept {
  try {
    std::string message = "unknown exception";
    try {
      throw;
    } catch (const std::exception &e) {
      message = e.what();
    } catch (...) {
    }
    constexpr std::size_t maxMessageLength = 200;
    if (message.size() > maxMessageLength) {
      message.resize(maxMessageLength);
      message += "...";
    }
    std::string text = std::string("[c104.") + owner + "] " + site +
                       "] Contained failure: " + message;
    std::cerr << text << std::endl;
    return text;
  } catch (...) {
    // a diagnostic must never throw out of the catch block of a C callback
    return {};
  }
}
