/**
 * Copyright 2020-2025 Fraunhofer Institute for Applied Information Technology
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
 * @file Enums.cpp
 * @brief shared enums, flags and string conversion of these
 *
 * @package iec104-python
 * @namespace
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include <numeric>
#include <vector>

#include "enums.h"

std::string Debug_toString(const Debug &mode) {
  if (is_none(mode)) {
    return "Debug set: {}, is_none: True";
  }
  std::vector<std::string> sv{};
  if (test(mode, Debug::Server))
    sv.emplace_back("Server");
  if (test(mode, Debug::Client))
    sv.emplace_back("Client");
  if (test(mode, Debug::Connection))
    sv.emplace_back("Connection");
  if (test(mode, Debug::Station))
    sv.emplace_back("Station");
  if (test(mode, Debug::Point))
    sv.emplace_back("Point");
  if (test(mode, Debug::Message))
    sv.emplace_back("Message");
  if (test(mode, Debug::Callback))
    sv.emplace_back("Callback");
  if (test(mode, Debug::Gil))
    sv.emplace_back("Gil");
  if (sv.empty())
    return "Debug set: { UNSUPPORTED_BITS_DETECTED }, is_none: False";
  return "Debug set: { " +
         std::accumulate(std::next(sv.begin()), sv.end(), sv[0],
                         [](const std::string &a, const std::string &b) {
                           return a + " | " + b;
                         }) +
         " }, is_none: False";
}

std::string Debug_toFlagString(const Debug &mode) {
  if (is_none(mode)) {
    return "None";
  }
  std::vector<std::string> sv{};
  if (test(mode, Debug::Server))
    sv.emplace_back("Server");
  if (test(mode, Debug::Client))
    sv.emplace_back("Client");
  if (test(mode, Debug::Connection))
    sv.emplace_back("Connection");
  if (test(mode, Debug::Station))
    sv.emplace_back("Station");
  if (test(mode, Debug::Point))
    sv.emplace_back("Point");
  if (test(mode, Debug::Message))
    sv.emplace_back("Message");
  if (test(mode, Debug::Callback))
    sv.emplace_back("Callback");
  if (test(mode, Debug::Gil))
    sv.emplace_back("Gil");
  if (sv.empty())
    return "UNSUPPORTED_BITS_DETECTED";
  return std::accumulate(
      std::next(sv.begin()), sv.end(), sv[0],
      [](const std::string &a, const std::string &b) { return a + " | " + b; });
}

std::string Quality_toString(const Quality &quality) {
  if (is_none(quality)) {
    return "Quality set: {}, is_good: True";
  }
  std::vector<std::string> sv{};
  if (test(quality, Quality::Overflow))
    sv.emplace_back("Overflow");
  if (static_cast<int>(quality) & 0x02)
    sv.emplace_back("UNSUPPORTED_BIT_1");
  if (static_cast<int>(quality) & 0x04)
    sv.emplace_back("UNSUPPORTED_BIT_2");
  if (test(quality, Quality::ElapsedTimeInvalid))
    sv.emplace_back("ElapsedTimeInvalid");
  if (test(quality, Quality::Blocked))
    sv.emplace_back("Blocked");
  if (test(quality, Quality::Substituted))
    sv.emplace_back("Substituted");
  if (test(quality, Quality::NonTopical))
    sv.emplace_back("NonTopical");
  if (test(quality, Quality::Invalid))
    sv.emplace_back("Invalid");
  if (sv.empty())
    return "Quality set: { UNSUPPORTED_BITS_DETECTED }, is_good: False";
  return "Quality set: { " +
         std::accumulate(std::next(sv.begin()), sv.end(), sv[0],
                         [](const std::string &a, const std::string &b) {
                           return a + " | " + b;
                         }) +
         " }, is_good: False";
}

std::string BinaryCounterQuality_toString(const BinaryCounterQuality &quality) {
  if (is_none(quality)) {
    return "BinaryCounterQuality set: {}, is_good: True";
  }
  std::vector<std::string> sv{};
  if (static_cast<int>(quality) & 0x01)
    sv.emplace_back("UNSUPPORTED_BIT_0");
  if (static_cast<int>(quality) & 0x02)
    sv.emplace_back("UNSUPPORTED_BIT_1");
  if (static_cast<int>(quality) & 0x04)
    sv.emplace_back("UNSUPPORTED_BIT_2");
  if (static_cast<int>(quality) & 0x08)
    sv.emplace_back("UNSUPPORTED_BIT_3");
  if (static_cast<int>(quality) & 0x10)
    sv.emplace_back("UNSUPPORTED_BIT_4");
  if (test(quality, BinaryCounterQuality::Adjusted))
    sv.emplace_back("Adjusted");
  if (test(quality, BinaryCounterQuality::Carry))
    sv.emplace_back("Carry");
  if (test(quality, BinaryCounterQuality::Invalid))
    sv.emplace_back("Invalid");
  if (sv.empty())
    return "BinaryCounterQuality set: { UNSUPPORTED_BITS_DETECTED }, is_good: "
           "False";
  return "BinaryCounterQuality set: { " +
         std::accumulate(std::next(sv.begin()), sv.end(), sv[0],
                         [](const std::string &a, const std::string &b) {
                           return a + " | " + b;
                         }) +
         " }, is_good: False";
}

std::string StartEvents_toString(const StartEvents &events) {
  if (is_none(events)) {
    return "StartEvent set: {}";
  }
  std::vector<std::string> sv{};
  if (test(events, StartEvents::General))
    sv.emplace_back("General");
  if (test(events, StartEvents::PhaseL1))
    sv.emplace_back("PhaseL1");
  if (test(events, StartEvents::PhaseL2))
    sv.emplace_back("PhaseL2");
  if (test(events, StartEvents::PhaseL3))
    sv.emplace_back("PhaseL3");
  if (test(events, StartEvents::InEarthCurrent))
    sv.emplace_back("InEarthCurrent");
  if (test(events, StartEvents::ReverseDirection))
    sv.emplace_back("ReverseDirection");
  if (static_cast<int>(events) & 0x40)
    sv.emplace_back("UNSUPPORTED_BIT_6");
  if (static_cast<int>(events) & 0x80)
    sv.emplace_back("UNSUPPORTED_BIT_7");
  if (sv.empty())
    return "StartEvents set: { UNSUPPORTED_BITS_DETECTED }";
  return "StartEvents set: { " +
         std::accumulate(std::next(sv.begin()), sv.end(), sv[0],
                         [](const std::string &a, const std::string &b) {
                           return a + " | " + b;
                         }) +
         " }";
}

std::string OutputCircuits_toString(const OutputCircuits &infos) {
  if (is_none(infos)) {
    return "OutputCircuit set: {}";
  }
  std::vector<std::string> sv{};
  if (test(infos, OutputCircuits::General))
    sv.emplace_back("General");
  if (test(infos, OutputCircuits::PhaseL1))
    sv.emplace_back("PhaseL1");
  if (test(infos, OutputCircuits::PhaseL2))
    sv.emplace_back("PhaseL2");
  if (test(infos, OutputCircuits::PhaseL3))
    sv.emplace_back("PhaseL3");
  if (static_cast<int>(infos) & 0x10)
    sv.emplace_back("UNSUPPORTED_BIT_4");
  if (static_cast<int>(infos) & 0x20)
    sv.emplace_back("UNSUPPORTED_BIT_5");
  if (static_cast<int>(infos) & 0x40)
    sv.emplace_back("UNSUPPORTED_BIT_6");
  if (static_cast<int>(infos) & 0x80)
    sv.emplace_back("UNSUPPORTED_BIT_7");
  if (sv.empty())
    return "OutputCircuit set: { UNSUPPORTED_BITS_DETECTED }";
  return "OutputCircuit set: { " +
         std::accumulate(std::next(sv.begin()), sv.end(), sv[0],
                         [](const std::string &a, const std::string &b) {
                           return a + " | " + b;
                         }) +
         " }";
}

std::string FieldSet16_toString(const FieldSet16 &infos) {
  if (is_none(infos)) {
    return "Field set: {}";
  }
  std::vector<std::string> sv{};
  if (test(infos, FieldSet16::I0))
    sv.emplace_back("I0");
  if (test(infos, FieldSet16::I1))
    sv.emplace_back("I1");
  if (test(infos, FieldSet16::I2))
    sv.emplace_back("I2");
  if (test(infos, FieldSet16::I3))
    sv.emplace_back("I3");
  if (test(infos, FieldSet16::I4))
    sv.emplace_back("I4");
  if (test(infos, FieldSet16::I5))
    sv.emplace_back("I5");
  if (test(infos, FieldSet16::I6))
    sv.emplace_back("I6");
  if (test(infos, FieldSet16::I7))
    sv.emplace_back("I7");
  if (test(infos, FieldSet16::I8))
    sv.emplace_back("I8");
  if (test(infos, FieldSet16::I9))
    sv.emplace_back("I9");
  if (test(infos, FieldSet16::I10))
    sv.emplace_back("I10");
  if (test(infos, FieldSet16::I11))
    sv.emplace_back("I11");
  if (test(infos, FieldSet16::I12))
    sv.emplace_back("I12");
  if (test(infos, FieldSet16::I13))
    sv.emplace_back("I13");
  if (test(infos, FieldSet16::I14))
    sv.emplace_back("I14");
  if (test(infos, FieldSet16::I15))
    sv.emplace_back("I15");
  if (sv.empty())
    return "PackedSingle set: { UNSUPPORTED_BITS_DETECTED }";
  return "PackedSingle set: { " +
         std::accumulate(std::next(sv.begin()), sv.end(), sv[0],
                         [](const std::string &a, const std::string &b) {
                           return a + " | " + b;
                         }) +
         " }";
}

std::string QualifierOfCommand_toString(const int qualifier) {
  // QU is 5 bits: 4..31 are reserved, kept as integer (V3 plan C5)
  switch (qualifier) {
  case 0:
    return "NONE";
  case 1:
    return "SHORT_PULSE";
  case 2:
    return "LONG_PULSE";
  case 3:
    return "PERSISTENT";
  default:
    return std::to_string(qualifier);
  }
}

std::string KindOfParameter_toString(const CS101_KindOfParameter kind) {
  switch (kind) {
  case CS101_KindOfParameter::NOT_USED:
    return "NOT_USED";
  case CS101_KindOfParameter::THRESHOLD:
    return "THRESHOLD";
  case CS101_KindOfParameter::SMOOTHING_FACTOR:
    return "SMOOTHING_FACTOR";
  case CS101_KindOfParameter::LOW_LIMIT:
    return "LOW_LIMIT";
  case CS101_KindOfParameter::HIGH_LIMIT:
    return "HIGH_LIMIT";
  }
  return std::to_string(static_cast<int>(kind));
}

std::string ConnectionState_toString(const ConnectionState &state) {
  switch (state) {
  case CLOSED:
    return "CLOSED";
  case CLOSED_AWAIT_OPEN:
    return "CLOSED_AWAIT_OPEN";
  case CLOSED_AWAIT_RECONNECT:
    return "CLOSED_AWAIT_RECONNECT";
  case OPEN_MUTED:
    return "OPEN_MUTED";
  case OPEN:
    return "OPEN";
  case OPEN_AWAIT_CLOSED:
    return "OPEN_AWAIT_CLOSED";
  default:
    return "UNKNOWN";
  }
}

std::string ConnectionEvent_toString(const CS104_ConnectionEvent &event) {
  switch (event) {
  case CS104_CONNECTION_OPENED:
    return "OPENED";
  case CS104_CONNECTION_CLOSED:
    return "CLOSED";
  case CS104_CONNECTION_STARTDT_CON_RECEIVED:
    return "ACTIVATED";
  case CS104_CONNECTION_STOPDT_CON_RECEIVED:
    return "DEACTIVATED";
  case CS104_CONNECTION_FAILED:
    return "FAILED";
  default:
    return "UNKNOWN";
  }
}

std::string
PeerConnectionEvent_toString(const CS104_PeerConnectionEvent &event) {
  switch (event) {
  case CS104_CON_EVENT_CONNECTION_OPENED:
    return "OPENED";
  case CS104_CON_EVENT_CONNECTION_CLOSED:
    return "CLOSED";
  case CS104_CON_EVENT_ACTIVATED:
    return "ACTIVATED";
  case CS104_CON_EVENT_DEACTIVATED:
    return "DEACTIVATED";
  default:
    return "UNKNOWN";
  }
}

std::string DoublePointValue_toString(const DoublePointValue &value) {
  switch (value) {
  case IEC60870_DOUBLE_POINT_INDETERMINATE:
    return "INDETERMINATE";
  case IEC60870_DOUBLE_POINT_OFF:
    return "OFF";
  case IEC60870_DOUBLE_POINT_ON:
    return "ON";
  case IEC60870_DOUBLE_POINT_INTERMEDIATE:
    return "INTERMEDIATE";
  default:
    return "UNKNOWN";
  }
}

std::string StepCommandValue_toString(const StepCommandValue &value) {
  switch (value) {
  case IEC60870_STEP_INVALID_0:
    return "INVALID_0";
  case IEC60870_STEP_LOWER:
    return "LOWER";
  case IEC60870_STEP_HIGHER:
    return "HIGHER";
  case IEC60870_STEP_INVALID_3:
    return "INVALID_3";
  default:
    return "UNKNOWN";
  }
}

std::string EventState_toString(const EventState &state) {
  switch (state) {
  case IEC60870_EVENTSTATE_INDETERMINATE_0:
    return "INDETERMINATE_0";
  case IEC60870_EVENTSTATE_OFF:
    return "OFF";
  case IEC60870_EVENTSTATE_ON:
    return "ON";
  case IEC60870_EVENTSTATE_INDETERMINATE_3:
    return "INDETERMINATE_3";
  default:
    return "UNKNOWN";
  }
}

std::string
CommandTransmissionMode_toString(const CommandTransmissionMode &mode) {
  switch (mode) {
  case DIRECT_COMMAND:
    return "DIRECT";
  case SELECT_AND_EXECUTE_COMMAND:
    return "SELECT_AND_EXECUTE";
  default:
    return "UNKNOWN";
  }
}

std::string
UnexpectedMessageCause_toString(const UnexpectedMessageCause &cause) {
  switch (cause) {
  case NO_ERROR_CAUSE:
    return "NO_ERROR_CAUSE";
  case UNKNOWN_TYPE_ID:
    return "UNKNOWN_TYPE_ID";
  case UNKNOWN_COT:
    return "UNKNOWN_COT";
  case UNKNOWN_CA:
    return "UNKNOWN_CA";
  case UNKNOWN_IOA:
    return "UNKNOWN_IOA";
  case INVALID_COT:
    return "INVALID_COT";
  case INVALID_TYPE_ID:
    return "INVALID_TYPE_ID";
  case MISMATCHED_TYPE_ID:
    return "MISMATCHED_TYPE_ID";
  case UNIMPLEMENTED_GROUP:
    return "UNIMPLEMENTED_GROUP";
  default:
    return "UNKNOWN";
  }
}

std::string
CauseOfInitialization_toString(const CS101_CauseOfInitialization &cause) {
  switch (cause) {
  case CS101_CauseOfInitialization::LOCAL_POWER_ON:
    return "LOCAL_POWER_ON";
  case CS101_CauseOfInitialization::LOCAL_MANUAL_RESET:
    return "LOCAL_MANUAL_RESET";
  case CS101_CauseOfInitialization::REMOTE_RESET:
    return "REMOTE_RESET";
  default:
    return "UNKNOWN";
  }
}

std::string ConnectionInit_toString(const ConnectionInit &init) {
  switch (init) {
  case ConnectionInit::INIT_ALL:
    return "INIT_ALL";
  case ConnectionInit::INIT_INTERROGATION:
    return "INIT_INTERROGATION";
  case ConnectionInit::INIT_CLOCK_SYNC:
    return "INIT_CLOCK_SYNC";
  case ConnectionInit::INIT_MUTED:
    return "INIT_MUTED";
  case ConnectionInit::INIT_NONE:
    return "INIT_NONE";
  default:
    return "UNKNOWN";
  }
}

std::string CommandResponseState_toString(const CommandResponseState &state) {
  switch (state) {
  case CommandResponseState::RESPONSE_STATE_FAILURE:
    return "RESPONSE_STATE_FAILURE";
  case CommandResponseState::RESPONSE_STATE_SUCCESS:
    return "RESPONSE_STATE_SUCCESS";
  case CommandResponseState::RESPONSE_STATE_NONE:
    return "RESPONSE_STATE_NONE";
  default:
    return "UNKNOWN";
  }
}

std::string CommandProcessState_toString(const CommandProcessState &state) {
  switch (state) {
  case CommandProcessState::COMMAND_FAILURE:
    return "COMMAND_FAILURE";
  case CommandProcessState::COMMAND_SUCCESS:
    return "COMMAND_SUCCESS";
  case CommandProcessState::COMMAND_AWAIT_CON:
    return "COMMAND_AWAIT_CON";
  case CommandProcessState::COMMAND_AWAIT_TERM:
    return "COMMAND_AWAIT_TERM";
  case CommandProcessState::COMMAND_AWAIT_CON_TERM:
    return "COMMAND_AWAIT_CON_TERM";
  case CommandProcessState::COMMAND_AWAIT_REQUEST:
    return "COMMAND_AWAIT_REQUEST";
  case CommandProcessState::COMMAND_AWAIT_DEACT_CON:
    return "COMMAND_AWAIT_DEACT_CON";
  default:
    return "UNKNOWN";
  }
}

std::string TLSCipherSuite_toString(const TLSCipherSuite &cipher) {
  switch (cipher) {
  case TLSCipherSuite::RSA_WITH_NULL_MD5:
    return "RSA_WITH_NULL_MD5";
  case TLSCipherSuite::RSA_WITH_NULL_SHA:
    return "RSA_WITH_NULL_SHA";
  case TLSCipherSuite::PSK_WITH_NULL_SHA:
    return "PSK_WITH_NULL_SHA";
  case TLSCipherSuite::DHE_PSK_WITH_NULL_SHA:
    return "DHE_PSK_WITH_NULL_SHA";
  case TLSCipherSuite::RSA_PSK_WITH_NULL_SHA:
    return "RSA_PSK_WITH_NULL_SHA";
  case TLSCipherSuite::RSA_WITH_AES_128_CBC_SHA:
    return "RSA_WITH_AES_128_CBC_SHA";
  case TLSCipherSuite::DHE_RSA_WITH_AES_128_CBC_SHA:
    return "DHE_RSA_WITH_AES_128_CBC_SHA";
  case TLSCipherSuite::RSA_WITH_AES_256_CBC_SHA:
    return "RSA_WITH_AES_256_CBC_SHA";
  case TLSCipherSuite::DHE_RSA_WITH_AES_256_CBC_SHA:
    return "DHE_RSA_WITH_AES_256_CBC_SHA";
  case TLSCipherSuite::RSA_WITH_NULL_SHA256:
    return "RSA_WITH_NULL_SHA256";
  case TLSCipherSuite::RSA_WITH_AES_128_CBC_SHA256:
    return "RSA_WITH_AES_128_CBC_SHA256";
  case TLSCipherSuite::RSA_WITH_AES_256_CBC_SHA256:
    return "RSA_WITH_AES_256_CBC_SHA256";
  case TLSCipherSuite::RSA_WITH_CAMELLIA_128_CBC_SHA:
    return "RSA_WITH_CAMELLIA_128_CBC_SHA";
  case TLSCipherSuite::DHE_RSA_WITH_CAMELLIA_128_CBC_SHA:
    return "DHE_RSA_WITH_CAMELLIA_128_CBC_SHA";
  case TLSCipherSuite::DHE_RSA_WITH_AES_128_CBC_SHA256:
    return "DHE_RSA_WITH_AES_128_CBC_SHA256";
  case TLSCipherSuite::DHE_RSA_WITH_AES_256_CBC_SHA256:
    return "DHE_RSA_WITH_AES_256_CBC_SHA256";
  case TLSCipherSuite::RSA_WITH_CAMELLIA_256_CBC_SHA:
    return "RSA_WITH_CAMELLIA_256_CBC_SHA";
  case TLSCipherSuite::DHE_RSA_WITH_CAMELLIA_256_CBC_SHA:
    return "DHE_RSA_WITH_CAMELLIA_256_CBC_SHA";
  case TLSCipherSuite::PSK_WITH_AES_128_CBC_SHA:
    return "PSK_WITH_AES_128_CBC_SHA";
  case TLSCipherSuite::PSK_WITH_AES_256_CBC_SHA:
    return "PSK_WITH_AES_256_CBC_SHA";
  case TLSCipherSuite::DHE_PSK_WITH_AES_128_CBC_SHA:
    return "DHE_PSK_WITH_AES_128_CBC_SHA";
  case TLSCipherSuite::DHE_PSK_WITH_AES_256_CBC_SHA:
    return "DHE_PSK_WITH_AES_256_CBC_SHA";
  case TLSCipherSuite::RSA_PSK_WITH_AES_128_CBC_SHA:
    return "RSA_PSK_WITH_AES_128_CBC_SHA";
  case TLSCipherSuite::RSA_PSK_WITH_AES_256_CBC_SHA:
    return "RSA_PSK_WITH_AES_256_CBC_SHA";
  case TLSCipherSuite::RSA_WITH_AES_128_GCM_SHA256:
    return "RSA_WITH_AES_128_GCM_SHA256";
  case TLSCipherSuite::RSA_WITH_AES_256_GCM_SHA384:
    return "RSA_WITH_AES_256_GCM_SHA384";
  case TLSCipherSuite::DHE_RSA_WITH_AES_128_GCM_SHA256:
    return "DHE_RSA_WITH_AES_128_GCM_SHA256";
  case TLSCipherSuite::DHE_RSA_WITH_AES_256_GCM_SHA384:
    return "DHE_RSA_WITH_AES_256_GCM_SHA384";
  case TLSCipherSuite::PSK_WITH_AES_128_GCM_SHA256:
    return "PSK_WITH_AES_128_GCM_SHA256";
  case TLSCipherSuite::PSK_WITH_AES_256_GCM_SHA384:
    return "PSK_WITH_AES_256_GCM_SHA384";
  case TLSCipherSuite::DHE_PSK_WITH_AES_128_GCM_SHA256:
    return "DHE_PSK_WITH_AES_128_GCM_SHA256";
  case TLSCipherSuite::DHE_PSK_WITH_AES_256_GCM_SHA384:
    return "DHE_PSK_WITH_AES_256_GCM_SHA384";
  case TLSCipherSuite::RSA_PSK_WITH_AES_128_GCM_SHA256:
    return "RSA_PSK_WITH_AES_128_GCM_SHA256";
  case TLSCipherSuite::RSA_PSK_WITH_AES_256_GCM_SHA384:
    return "RSA_PSK_WITH_AES_256_GCM_SHA384";
  case TLSCipherSuite::PSK_WITH_AES_128_CBC_SHA256:
    return "PSK_WITH_AES_128_CBC_SHA256";
  case TLSCipherSuite::PSK_WITH_AES_256_CBC_SHA384:
    return "PSK_WITH_AES_256_CBC_SHA384";
  case TLSCipherSuite::PSK_WITH_NULL_SHA256:
    return "PSK_WITH_NULL_SHA256";
  case TLSCipherSuite::PSK_WITH_NULL_SHA384:
    return "PSK_WITH_NULL_SHA384";
  case TLSCipherSuite::DHE_PSK_WITH_AES_128_CBC_SHA256:
    return "DHE_PSK_WITH_AES_128_CBC_SHA256";
  case TLSCipherSuite::DHE_PSK_WITH_AES_256_CBC_SHA384:
    return "DHE_PSK_WITH_AES_256_CBC_SHA384";
  case TLSCipherSuite::DHE_PSK_WITH_NULL_SHA256:
    return "DHE_PSK_WITH_NULL_SHA256";
  case TLSCipherSuite::DHE_PSK_WITH_NULL_SHA384:
    return "DHE_PSK_WITH_NULL_SHA384";
  case TLSCipherSuite::RSA_PSK_WITH_AES_128_CBC_SHA256:
    return "RSA_PSK_WITH_AES_128_CBC_SHA256";
  case TLSCipherSuite::RSA_PSK_WITH_AES_256_CBC_SHA384:
    return "RSA_PSK_WITH_AES_256_CBC_SHA384";
  case TLSCipherSuite::RSA_PSK_WITH_NULL_SHA256:
    return "RSA_PSK_WITH_NULL_SHA256";
  case TLSCipherSuite::RSA_PSK_WITH_NULL_SHA384:
    return "RSA_PSK_WITH_NULL_SHA384";
  case TLSCipherSuite::RSA_WITH_CAMELLIA_128_CBC_SHA256:
    return "RSA_WITH_CAMELLIA_128_CBC_SHA256";
  case TLSCipherSuite::DHE_RSA_WITH_CAMELLIA_128_CBC_SHA256:
    return "DHE_RSA_WITH_CAMELLIA_128_CBC_SHA256";
  case TLSCipherSuite::RSA_WITH_CAMELLIA_256_CBC_SHA256:
    return "RSA_WITH_CAMELLIA_256_CBC_SHA256";
  case TLSCipherSuite::DHE_RSA_WITH_CAMELLIA_256_CBC_SHA256:
    return "DHE_RSA_WITH_CAMELLIA_256_CBC_SHA256";
  case TLSCipherSuite::ECDH_ECDSA_WITH_NULL_SHA:
    return "ECDH_ECDSA_WITH_NULL_SHA";
  case TLSCipherSuite::ECDH_ECDSA_WITH_AES_128_CBC_SHA:
    return "ECDH_ECDSA_WITH_AES_128_CBC_SHA";
  case TLSCipherSuite::ECDH_ECDSA_WITH_AES_256_CBC_SHA:
    return "ECDH_ECDSA_WITH_AES_256_CBC_SHA";
  case TLSCipherSuite::ECDHE_ECDSA_WITH_NULL_SHA:
    return "ECDHE_ECDSA_WITH_NULL_SHA";
  case TLSCipherSuite::ECDHE_ECDSA_WITH_AES_128_CBC_SHA:
    return "ECDHE_ECDSA_WITH_AES_128_CBC_SHA";
  case TLSCipherSuite::ECDHE_ECDSA_WITH_AES_256_CBC_SHA:
    return "ECDHE_ECDSA_WITH_AES_256_CBC_SHA";
  case TLSCipherSuite::ECDH_RSA_WITH_NULL_SHA:
    return "ECDH_RSA_WITH_NULL_SHA";
  case TLSCipherSuite::ECDH_RSA_WITH_AES_128_CBC_SHA:
    return "ECDH_RSA_WITH_AES_128_CBC_SHA";
  case TLSCipherSuite::ECDH_RSA_WITH_AES_256_CBC_SHA:
    return "ECDH_RSA_WITH_AES_256_CBC_SHA";
  case TLSCipherSuite::ECDHE_RSA_WITH_NULL_SHA:
    return "ECDHE_RSA_WITH_NULL_SHA";
  case TLSCipherSuite::ECDHE_RSA_WITH_AES_128_CBC_SHA:
    return "ECDHE_RSA_WITH_AES_128_CBC_SHA";
  case TLSCipherSuite::ECDHE_RSA_WITH_AES_256_CBC_SHA:
    return "ECDHE_RSA_WITH_AES_256_CBC_SHA";
  case TLSCipherSuite::ECDHE_ECDSA_WITH_AES_128_CBC_SHA256:
    return "ECDHE_ECDSA_WITH_AES_128_CBC_SHA256";
  case TLSCipherSuite::ECDHE_ECDSA_WITH_AES_256_CBC_SHA384:
    return "ECDHE_ECDSA_WITH_AES_256_CBC_SHA384";
  case TLSCipherSuite::ECDH_ECDSA_WITH_AES_128_CBC_SHA256:
    return "ECDH_ECDSA_WITH_AES_128_CBC_SHA256";
  case TLSCipherSuite::ECDH_ECDSA_WITH_AES_256_CBC_SHA384:
    return "ECDH_ECDSA_WITH_AES_256_CBC_SHA384";
  case TLSCipherSuite::ECDHE_RSA_WITH_AES_128_CBC_SHA256:
    return "ECDHE_RSA_WITH_AES_128_CBC_SHA256";
  case TLSCipherSuite::ECDHE_RSA_WITH_AES_256_CBC_SHA384:
    return "ECDHE_RSA_WITH_AES_256_CBC_SHA384";
  case TLSCipherSuite::ECDH_RSA_WITH_AES_128_CBC_SHA256:
    return "ECDH_RSA_WITH_AES_128_CBC_SHA256";
  case TLSCipherSuite::ECDH_RSA_WITH_AES_256_CBC_SHA384:
    return "ECDH_RSA_WITH_AES_256_CBC_SHA384";
  case TLSCipherSuite::ECDHE_ECDSA_WITH_AES_128_GCM_SHA256:
    return "ECDHE_ECDSA_WITH_AES_128_GCM_SHA256";
  case TLSCipherSuite::ECDHE_ECDSA_WITH_AES_256_GCM_SHA384:
    return "ECDHE_ECDSA_WITH_AES_256_GCM_SHA384";
  case TLSCipherSuite::ECDH_ECDSA_WITH_AES_128_GCM_SHA256:
    return "ECDH_ECDSA_WITH_AES_128_GCM_SHA256";
  case TLSCipherSuite::ECDH_ECDSA_WITH_AES_256_GCM_SHA384:
    return "ECDH_ECDSA_WITH_AES_256_GCM_SHA384";
  case TLSCipherSuite::ECDHE_RSA_WITH_AES_128_GCM_SHA256:
    return "ECDHE_RSA_WITH_AES_128_GCM_SHA256";
  case TLSCipherSuite::ECDHE_RSA_WITH_AES_256_GCM_SHA384:
    return "ECDHE_RSA_WITH_AES_256_GCM_SHA384";
  case TLSCipherSuite::ECDH_RSA_WITH_AES_128_GCM_SHA256:
    return "ECDH_RSA_WITH_AES_128_GCM_SHA256";
  case TLSCipherSuite::ECDH_RSA_WITH_AES_256_GCM_SHA384:
    return "ECDH_RSA_WITH_AES_256_GCM_SHA384";
  case TLSCipherSuite::ECDHE_PSK_WITH_AES_128_CBC_SHA:
    return "ECDHE_PSK_WITH_AES_128_CBC_SHA";
  case TLSCipherSuite::ECDHE_PSK_WITH_AES_256_CBC_SHA:
    return "ECDHE_PSK_WITH_AES_256_CBC_SHA";
  case TLSCipherSuite::ECDHE_PSK_WITH_AES_128_CBC_SHA256:
    return "ECDHE_PSK_WITH_AES_128_CBC_SHA256";
  case TLSCipherSuite::ECDHE_PSK_WITH_AES_256_CBC_SHA384:
    return "ECDHE_PSK_WITH_AES_256_CBC_SHA384";
  case TLSCipherSuite::ECDHE_PSK_WITH_NULL_SHA:
    return "ECDHE_PSK_WITH_NULL_SHA";
  case TLSCipherSuite::ECDHE_PSK_WITH_NULL_SHA256:
    return "ECDHE_PSK_WITH_NULL_SHA256";
  case TLSCipherSuite::ECDHE_PSK_WITH_NULL_SHA384:
    return "ECDHE_PSK_WITH_NULL_SHA384";
  case TLSCipherSuite::RSA_WITH_ARIA_128_CBC_SHA256:
    return "RSA_WITH_ARIA_128_CBC_SHA256";
  case TLSCipherSuite::RSA_WITH_ARIA_256_CBC_SHA384:
    return "RSA_WITH_ARIA_256_CBC_SHA384";
  case TLSCipherSuite::DHE_RSA_WITH_ARIA_128_CBC_SHA256:
    return "DHE_RSA_WITH_ARIA_128_CBC_SHA256";
  case TLSCipherSuite::DHE_RSA_WITH_ARIA_256_CBC_SHA384:
    return "DHE_RSA_WITH_ARIA_256_CBC_SHA384";
  case TLSCipherSuite::ECDHE_ECDSA_WITH_ARIA_128_CBC_SHA256:
    return "ECDHE_ECDSA_WITH_ARIA_128_CBC_SHA256";
  case TLSCipherSuite::ECDHE_ECDSA_WITH_ARIA_256_CBC_SHA384:
    return "ECDHE_ECDSA_WITH_ARIA_256_CBC_SHA384";
  case TLSCipherSuite::ECDH_ECDSA_WITH_ARIA_128_CBC_SHA256:
    return "ECDH_ECDSA_WITH_ARIA_128_CBC_SHA256";
  case TLSCipherSuite::ECDH_ECDSA_WITH_ARIA_256_CBC_SHA384:
    return "ECDH_ECDSA_WITH_ARIA_256_CBC_SHA384";
  case TLSCipherSuite::ECDHE_RSA_WITH_ARIA_128_CBC_SHA256:
    return "ECDHE_RSA_WITH_ARIA_128_CBC_SHA256";
  case TLSCipherSuite::ECDHE_RSA_WITH_ARIA_256_CBC_SHA384:
    return "ECDHE_RSA_WITH_ARIA_256_CBC_SHA384";
  case TLSCipherSuite::ECDH_RSA_WITH_ARIA_128_CBC_SHA256:
    return "ECDH_RSA_WITH_ARIA_128_CBC_SHA256";
  case TLSCipherSuite::ECDH_RSA_WITH_ARIA_256_CBC_SHA384:
    return "ECDH_RSA_WITH_ARIA_256_CBC_SHA384";
  case TLSCipherSuite::RSA_WITH_ARIA_128_GCM_SHA256:
    return "RSA_WITH_ARIA_128_GCM_SHA256";
  case TLSCipherSuite::RSA_WITH_ARIA_256_GCM_SHA384:
    return "RSA_WITH_ARIA_256_GCM_SHA384";
  case TLSCipherSuite::DHE_RSA_WITH_ARIA_128_GCM_SHA256:
    return "DHE_RSA_WITH_ARIA_128_GCM_SHA256";
  case TLSCipherSuite::DHE_RSA_WITH_ARIA_256_GCM_SHA384:
    return "DHE_RSA_WITH_ARIA_256_GCM_SHA384";
  case TLSCipherSuite::ECDHE_ECDSA_WITH_ARIA_128_GCM_SHA256:
    return "ECDHE_ECDSA_WITH_ARIA_128_GCM_SHA256";
  case TLSCipherSuite::ECDHE_ECDSA_WITH_ARIA_256_GCM_SHA384:
    return "ECDHE_ECDSA_WITH_ARIA_256_GCM_SHA384";
  case TLSCipherSuite::ECDH_ECDSA_WITH_ARIA_128_GCM_SHA256:
    return "ECDH_ECDSA_WITH_ARIA_128_GCM_SHA256";
  case TLSCipherSuite::ECDH_ECDSA_WITH_ARIA_256_GCM_SHA384:
    return "ECDH_ECDSA_WITH_ARIA_256_GCM_SHA384";
  case TLSCipherSuite::ECDHE_RSA_WITH_ARIA_128_GCM_SHA256:
    return "ECDHE_RSA_WITH_ARIA_128_GCM_SHA256";
  case TLSCipherSuite::ECDHE_RSA_WITH_ARIA_256_GCM_SHA384:
    return "ECDHE_RSA_WITH_ARIA_256_GCM_SHA384";
  case TLSCipherSuite::ECDH_RSA_WITH_ARIA_128_GCM_SHA256:
    return "ECDH_RSA_WITH_ARIA_128_GCM_SHA256";
  case TLSCipherSuite::ECDH_RSA_WITH_ARIA_256_GCM_SHA384:
    return "ECDH_RSA_WITH_ARIA_256_GCM_SHA384";
  case TLSCipherSuite::PSK_WITH_ARIA_128_CBC_SHA256:
    return "PSK_WITH_ARIA_128_CBC_SHA256";
  case TLSCipherSuite::PSK_WITH_ARIA_256_CBC_SHA384:
    return "PSK_WITH_ARIA_256_CBC_SHA384";
  case TLSCipherSuite::DHE_PSK_WITH_ARIA_128_CBC_SHA256:
    return "DHE_PSK_WITH_ARIA_128_CBC_SHA256";
  case TLSCipherSuite::DHE_PSK_WITH_ARIA_256_CBC_SHA384:
    return "DHE_PSK_WITH_ARIA_256_CBC_SHA384";
  case TLSCipherSuite::RSA_PSK_WITH_ARIA_128_CBC_SHA256:
    return "RSA_PSK_WITH_ARIA_128_CBC_SHA256";
  case TLSCipherSuite::RSA_PSK_WITH_ARIA_256_CBC_SHA384:
    return "RSA_PSK_WITH_ARIA_256_CBC_SHA384";
  case TLSCipherSuite::PSK_WITH_ARIA_128_GCM_SHA256:
    return "PSK_WITH_ARIA_128_GCM_SHA256";
  case TLSCipherSuite::PSK_WITH_ARIA_256_GCM_SHA384:
    return "PSK_WITH_ARIA_256_GCM_SHA384";
  case TLSCipherSuite::DHE_PSK_WITH_ARIA_128_GCM_SHA256:
    return "DHE_PSK_WITH_ARIA_128_GCM_SHA256";
  case TLSCipherSuite::DHE_PSK_WITH_ARIA_256_GCM_SHA384:
    return "DHE_PSK_WITH_ARIA_256_GCM_SHA384";
  case TLSCipherSuite::RSA_PSK_WITH_ARIA_128_GCM_SHA256:
    return "RSA_PSK_WITH_ARIA_128_GCM_SHA256";
  case TLSCipherSuite::RSA_PSK_WITH_ARIA_256_GCM_SHA384:
    return "RSA_PSK_WITH_ARIA_256_GCM_SHA384";
  case TLSCipherSuite::ECDHE_PSK_WITH_ARIA_128_CBC_SHA256:
    return "ECDHE_PSK_WITH_ARIA_128_CBC_SHA256";
  case TLSCipherSuite::ECDHE_PSK_WITH_ARIA_256_CBC_SHA384:
    return "ECDHE_PSK_WITH_ARIA_256_CBC_SHA384";
  case TLSCipherSuite::ECDHE_ECDSA_WITH_CAMELLIA_128_CBC_SHA256:
    return "ECDHE_ECDSA_WITH_CAMELLIA_128_CBC_SHA256";
  case TLSCipherSuite::ECDHE_ECDSA_WITH_CAMELLIA_256_CBC_SHA384:
    return "ECDHE_ECDSA_WITH_CAMELLIA_256_CBC_SHA384";
  case TLSCipherSuite::ECDH_ECDSA_WITH_CAMELLIA_128_CBC_SHA256:
    return "ECDH_ECDSA_WITH_CAMELLIA_128_CBC_SHA256";
  case TLSCipherSuite::ECDH_ECDSA_WITH_CAMELLIA_256_CBC_SHA384:
    return "ECDH_ECDSA_WITH_CAMELLIA_256_CBC_SHA384";
  case TLSCipherSuite::ECDHE_RSA_WITH_CAMELLIA_128_CBC_SHA256:
    return "ECDHE_RSA_WITH_CAMELLIA_128_CBC_SHA256";
  case TLSCipherSuite::ECDHE_RSA_WITH_CAMELLIA_256_CBC_SHA384:
    return "ECDHE_RSA_WITH_CAMELLIA_256_CBC_SHA384";
  case TLSCipherSuite::ECDH_RSA_WITH_CAMELLIA_128_CBC_SHA256:
    return "ECDH_RSA_WITH_CAMELLIA_128_CBC_SHA256";
  case TLSCipherSuite::ECDH_RSA_WITH_CAMELLIA_256_CBC_SHA384:
    return "ECDH_RSA_WITH_CAMELLIA_256_CBC_SHA384";
  case TLSCipherSuite::RSA_WITH_CAMELLIA_128_GCM_SHA256:
    return "RSA_WITH_CAMELLIA_128_GCM_SHA256";
  case TLSCipherSuite::RSA_WITH_CAMELLIA_256_GCM_SHA384:
    return "RSA_WITH_CAMELLIA_256_GCM_SHA384";
  case TLSCipherSuite::DHE_RSA_WITH_CAMELLIA_128_GCM_SHA256:
    return "DHE_RSA_WITH_CAMELLIA_128_GCM_SHA256";
  case TLSCipherSuite::DHE_RSA_WITH_CAMELLIA_256_GCM_SHA384:
    return "DHE_RSA_WITH_CAMELLIA_256_GCM_SHA384";
  case TLSCipherSuite::ECDHE_ECDSA_WITH_CAMELLIA_128_GCM_SHA256:
    return "ECDHE_ECDSA_WITH_CAMELLIA_128_GCM_SHA256";
  case TLSCipherSuite::ECDHE_ECDSA_WITH_CAMELLIA_256_GCM_SHA384:
    return "ECDHE_ECDSA_WITH_CAMELLIA_256_GCM_SHA384";
  case TLSCipherSuite::ECDH_ECDSA_WITH_CAMELLIA_128_GCM_SHA256:
    return "ECDH_ECDSA_WITH_CAMELLIA_128_GCM_SHA256";
  case TLSCipherSuite::ECDH_ECDSA_WITH_CAMELLIA_256_GCM_SHA384:
    return "ECDH_ECDSA_WITH_CAMELLIA_256_GCM_SHA384";
  case TLSCipherSuite::ECDHE_RSA_WITH_CAMELLIA_128_GCM_SHA256:
    return "ECDHE_RSA_WITH_CAMELLIA_128_GCM_SHA256";
  case TLSCipherSuite::ECDHE_RSA_WITH_CAMELLIA_256_GCM_SHA384:
    return "ECDHE_RSA_WITH_CAMELLIA_256_GCM_SHA384";
  case TLSCipherSuite::ECDH_RSA_WITH_CAMELLIA_128_GCM_SHA256:
    return "ECDH_RSA_WITH_CAMELLIA_128_GCM_SHA256";
  case TLSCipherSuite::ECDH_RSA_WITH_CAMELLIA_256_GCM_SHA384:
    return "ECDH_RSA_WITH_CAMELLIA_256_GCM_SHA384";
  case TLSCipherSuite::PSK_WITH_CAMELLIA_128_GCM_SHA256:
    return "PSK_WITH_CAMELLIA_128_GCM_SHA256";
  case TLSCipherSuite::PSK_WITH_CAMELLIA_256_GCM_SHA384:
    return "PSK_WITH_CAMELLIA_256_GCM_SHA384";
  case TLSCipherSuite::DHE_PSK_WITH_CAMELLIA_128_GCM_SHA256:
    return "DHE_PSK_WITH_CAMELLIA_128_GCM_SHA256";
  case TLSCipherSuite::DHE_PSK_WITH_CAMELLIA_256_GCM_SHA384:
    return "DHE_PSK_WITH_CAMELLIA_256_GCM_SHA384";
  case TLSCipherSuite::RSA_PSK_WITH_CAMELLIA_128_GCM_SHA256:
    return "RSA_PSK_WITH_CAMELLIA_128_GCM_SHA256";
  case TLSCipherSuite::RSA_PSK_WITH_CAMELLIA_256_GCM_SHA384:
    return "RSA_PSK_WITH_CAMELLIA_256_GCM_SHA384";
  case TLSCipherSuite::PSK_WITH_CAMELLIA_128_CBC_SHA256:
    return "PSK_WITH_CAMELLIA_128_CBC_SHA256";
  case TLSCipherSuite::PSK_WITH_CAMELLIA_256_CBC_SHA384:
    return "PSK_WITH_CAMELLIA_256_CBC_SHA384";
  case TLSCipherSuite::DHE_PSK_WITH_CAMELLIA_128_CBC_SHA256:
    return "DHE_PSK_WITH_CAMELLIA_128_CBC_SHA256";
  case TLSCipherSuite::DHE_PSK_WITH_CAMELLIA_256_CBC_SHA384:
    return "DHE_PSK_WITH_CAMELLIA_256_CBC_SHA384";
  case TLSCipherSuite::RSA_PSK_WITH_CAMELLIA_128_CBC_SHA256:
    return "RSA_PSK_WITH_CAMELLIA_128_CBC_SHA256";
  case TLSCipherSuite::RSA_PSK_WITH_CAMELLIA_256_CBC_SHA384:
    return "RSA_PSK_WITH_CAMELLIA_256_CBC_SHA384";
  case TLSCipherSuite::ECDHE_PSK_WITH_CAMELLIA_128_CBC_SHA256:
    return "ECDHE_PSK_WITH_CAMELLIA_128_CBC_SHA256";
  case TLSCipherSuite::ECDHE_PSK_WITH_CAMELLIA_256_CBC_SHA384:
    return "ECDHE_PSK_WITH_CAMELLIA_256_CBC_SHA384";
  case TLSCipherSuite::RSA_WITH_AES_128_CCM:
    return "RSA_WITH_AES_128_CCM";
  case TLSCipherSuite::RSA_WITH_AES_256_CCM:
    return "RSA_WITH_AES_256_CCM";
  case TLSCipherSuite::DHE_RSA_WITH_AES_128_CCM:
    return "DHE_RSA_WITH_AES_128_CCM";
  case TLSCipherSuite::DHE_RSA_WITH_AES_256_CCM:
    return "DHE_RSA_WITH_AES_256_CCM";
  case TLSCipherSuite::RSA_WITH_AES_128_CCM_8:
    return "RSA_WITH_AES_128_CCM_8";
  case TLSCipherSuite::RSA_WITH_AES_256_CCM_8:
    return "RSA_WITH_AES_256_CCM_8";
  case TLSCipherSuite::DHE_RSA_WITH_AES_128_CCM_8:
    return "DHE_RSA_WITH_AES_128_CCM_8";
  case TLSCipherSuite::DHE_RSA_WITH_AES_256_CCM_8:
    return "DHE_RSA_WITH_AES_256_CCM_8";
  case TLSCipherSuite::PSK_WITH_AES_128_CCM:
    return "PSK_WITH_AES_128_CCM";
  case TLSCipherSuite::PSK_WITH_AES_256_CCM:
    return "PSK_WITH_AES_256_CCM";
  case TLSCipherSuite::DHE_PSK_WITH_AES_128_CCM:
    return "DHE_PSK_WITH_AES_128_CCM";
  case TLSCipherSuite::DHE_PSK_WITH_AES_256_CCM:
    return "DHE_PSK_WITH_AES_256_CCM";
  case TLSCipherSuite::PSK_WITH_AES_128_CCM_8:
    return "PSK_WITH_AES_128_CCM_8";
  case TLSCipherSuite::PSK_WITH_AES_256_CCM_8:
    return "PSK_WITH_AES_256_CCM_8";
  case TLSCipherSuite::DHE_PSK_WITH_AES_128_CCM_8:
    return "DHE_PSK_WITH_AES_128_CCM_8";
  case TLSCipherSuite::DHE_PSK_WITH_AES_256_CCM_8:
    return "DHE_PSK_WITH_AES_256_CCM_8";
  case TLSCipherSuite::ECDHE_ECDSA_WITH_AES_128_CCM:
    return "ECDHE_ECDSA_WITH_AES_128_CCM";
  case TLSCipherSuite::ECDHE_ECDSA_WITH_AES_256_CCM:
    return "ECDHE_ECDSA_WITH_AES_256_CCM";
  case TLSCipherSuite::ECDHE_ECDSA_WITH_AES_128_CCM_8:
    return "ECDHE_ECDSA_WITH_AES_128_CCM_8";
  case TLSCipherSuite::ECDHE_ECDSA_WITH_AES_256_CCM_8:
    return "ECDHE_ECDSA_WITH_AES_256_CCM_8";
  case TLSCipherSuite::ECJPAKE_WITH_AES_128_CCM_8:
    return "ECJPAKE_WITH_AES_128_CCM_8";
  case TLSCipherSuite::ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256:
    return "ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256";
  case TLSCipherSuite::ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256:
    return "ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256";
  case TLSCipherSuite::DHE_RSA_WITH_CHACHA20_POLY1305_SHA256:
    return "DHE_RSA_WITH_CHACHA20_POLY1305_SHA256";
  case TLSCipherSuite::PSK_WITH_CHACHA20_POLY1305_SHA256:
    return "PSK_WITH_CHACHA20_POLY1305_SHA256";
  case TLSCipherSuite::ECDHE_PSK_WITH_CHACHA20_POLY1305_SHA256:
    return "ECDHE_PSK_WITH_CHACHA20_POLY1305_SHA256";
  case TLSCipherSuite::DHE_PSK_WITH_CHACHA20_POLY1305_SHA256:
    return "DHE_PSK_WITH_CHACHA20_POLY1305_SHA256";
  case TLSCipherSuite::RSA_PSK_WITH_CHACHA20_POLY1305_SHA256:
    return "RSA_PSK_WITH_CHACHA20_POLY1305_SHA256";
  case TLSCipherSuite::TLS1_3_AES_128_GCM_SHA256:
    return "TLS1_3_AES_128_GCM_SHA256";
  case TLSCipherSuite::TLS1_3_AES_256_GCM_SHA384:
    return "TLS1_3_AES_256_GCM_SHA384";
  case TLSCipherSuite::TLS1_3_CHACHA20_POLY1305_SHA256:
    return "TLS1_3_CHACHA20_POLY1305_SHA256";
  case TLSCipherSuite::TLS1_3_AES_128_CCM_SHA256:
    return "TLS1_3_AES_128_CCM_SHA256";
  case TLSCipherSuite::TLS1_3_AES_128_CCM_8_SHA256:
    return "TLS1_3_AES_128_CCM_8_SHA256";
  default:
    return "UNKNOWN";
  }
}
