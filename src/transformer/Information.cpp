/**
 * Copyright 2026-2026 Fraunhofer Institute for Applied Information Technology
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
 * @file Information.cpp
 * @brief single codec between Information objects and lib60870 information
 * objects
 *
 * @package iec104-python
 * @namespace transformer
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "transformer/Information.h"
#include "transformer/Type.h"

#include <stdexcept>
#include <string>

namespace {

/// decode a peer time tag in the station's timezone: flags kept, no range
/// check, read-only (SEC-13)
Object::DateTime decodeTime(const Object::StationTime &settings,
                            const CP56Time2a time) {
  return settings.decode(*time);
}

/// the information class required by a type, else std::invalid_argument
template <typename T>
std::shared_ptr<T> as(const std::shared_ptr<Object::Information> &info) {
  auto typed = std::dynamic_pointer_cast<T>(info);
  if (!typed) {
    throw std::invalid_argument("Information " +
                                (info ? info->name() : std::string("None")) +
                                " does not match the type");
  }
  return typed;
}

} // namespace

std::shared_ptr<Object::Information>
Transformer::fromInformationObject(InformationObject io,
                                   const IEC60870_5_TypeID type,
                                   const Object::StationTime &stationTime) {
  std::shared_ptr<Object::Information> info;
  if (io == nullptr) {
    return info;
  }
  switch (type) {
    /**
     * MONITORING
     */

  case M_SP_NA_1: {
    info = std::make_shared<Object::SingleInfo>(
        SinglePointInformation_getValue(
            reinterpret_cast<SinglePointInformation>(io)),
        static_cast<Quality>(SinglePointInformation_getQuality(
            reinterpret_cast<SinglePointInformation>(io))),
        std::nullopt, true);
  } break;

  case M_SP_TB_1: {
    info = std::make_shared<Object::SingleInfo>(
        SinglePointInformation_getValue(
            reinterpret_cast<SinglePointInformation>(io)),
        static_cast<Quality>(SinglePointInformation_getQuality(
            reinterpret_cast<SinglePointInformation>(io))),
        decodeTime(stationTime,
                   SinglePointWithCP56Time2a_getTimestamp(
                       reinterpret_cast<SinglePointWithCP56Time2a>(io))),
        true);
  } break;

  case M_DP_NA_1: {
    info = std::make_shared<Object::DoubleInfo>(
        DoublePointInformation_getValue(
            reinterpret_cast<DoublePointInformation>(io)),
        static_cast<Quality>(DoublePointInformation_getQuality(
            reinterpret_cast<DoublePointInformation>(io))),
        std::nullopt, true);
  } break;

  case M_DP_TB_1: {
    info = std::make_shared<Object::DoubleInfo>(
        DoublePointInformation_getValue(
            reinterpret_cast<DoublePointInformation>(io)),
        static_cast<Quality>(DoublePointInformation_getQuality(
            reinterpret_cast<DoublePointInformation>(io))),
        decodeTime(stationTime,
                   DoublePointWithCP56Time2a_getTimestamp(
                       reinterpret_cast<DoublePointWithCP56Time2a>(io))),
        true);
  } break;

  case M_ST_NA_1: {
    info = std::make_shared<Object::StepInfo>(
        LimitedInt7(StepPositionInformation_getValue(
            reinterpret_cast<StepPositionInformation>(io))),
        StepPositionInformation_isTransient(
            reinterpret_cast<StepPositionInformation>(io)),
        static_cast<Quality>(StepPositionInformation_getQuality(
            reinterpret_cast<StepPositionInformation>(io))),
        std::nullopt, true);
  } break;

  case M_ST_TB_1: {
    info = std::make_shared<Object::StepInfo>(
        LimitedInt7(StepPositionInformation_getValue(
            reinterpret_cast<StepPositionInformation>(io))),
        StepPositionInformation_isTransient(
            reinterpret_cast<StepPositionInformation>(io)),
        static_cast<Quality>(StepPositionInformation_getQuality(
            reinterpret_cast<StepPositionInformation>(io))),
        decodeTime(stationTime,
                   StepPositionWithCP56Time2a_getTimestamp(
                       reinterpret_cast<StepPositionWithCP56Time2a>(io))),
        true);
  } break;

  case M_BO_NA_1: {
    info = std::make_shared<Object::BinaryInfo>(
        Byte32(BitString32_getValue(reinterpret_cast<BitString32>(io))),
        static_cast<Quality>(
            BitString32_getQuality(reinterpret_cast<BitString32>(io))),
        std::nullopt, true);
  } break;

  case M_BO_TB_1: {
    info = std::make_shared<Object::BinaryInfo>(
        Byte32(BitString32_getValue(reinterpret_cast<BitString32>(io))),
        static_cast<Quality>(
            BitString32_getQuality(reinterpret_cast<BitString32>(io))),
        decodeTime(stationTime,
                   Bitstring32WithCP56Time2a_getTimestamp(
                       reinterpret_cast<Bitstring32WithCP56Time2a>(io))),
        true);
  } break;

  case M_ME_NA_1: {
    info = std::make_shared<Object::NormalizedInfo>(
        NormalizedFloat(MeasuredValueNormalized_getValue(
            reinterpret_cast<MeasuredValueNormalized>(io))),
        static_cast<Quality>(MeasuredValueNormalized_getQuality(
            reinterpret_cast<MeasuredValueNormalized>(io))),
        std::nullopt, true);
  } break;

  case M_ME_TD_1: {
    info = std::make_shared<Object::NormalizedInfo>(
        NormalizedFloat(MeasuredValueNormalized_getValue(
            reinterpret_cast<MeasuredValueNormalized>(io))),
        static_cast<Quality>(MeasuredValueNormalized_getQuality(
            reinterpret_cast<MeasuredValueNormalized>(io))),
        decodeTime(
            stationTime,
            MeasuredValueNormalizedWithCP56Time2a_getTimestamp(
                reinterpret_cast<MeasuredValueNormalizedWithCP56Time2a>(io))),
        true);
  } break;

  case M_ME_NB_1: {
    info = std::make_shared<Object::ScaledInfo>(
        LimitedInt16(MeasuredValueScaled_getValue(
            reinterpret_cast<MeasuredValueScaled>(io))),
        static_cast<Quality>(MeasuredValueScaled_getQuality(
            reinterpret_cast<MeasuredValueScaled>(io))),
        std::nullopt, true);
  } break;

  case M_ME_TE_1: {
    info = std::make_shared<Object::ScaledInfo>(
        LimitedInt16(MeasuredValueScaled_getValue(
            reinterpret_cast<MeasuredValueScaled>(io))),
        static_cast<Quality>(MeasuredValueScaled_getQuality(
            reinterpret_cast<MeasuredValueScaled>(io))),
        decodeTime(
            stationTime,
            MeasuredValueScaledWithCP56Time2a_getTimestamp(
                reinterpret_cast<MeasuredValueScaledWithCP56Time2a>(io))),
        true);
  } break;

  case M_ME_NC_1: {
    info = std::make_shared<Object::ShortInfo>(
        MeasuredValueShort_getValue(reinterpret_cast<MeasuredValueShort>(io)),
        static_cast<Quality>(MeasuredValueShort_getQuality(
            reinterpret_cast<MeasuredValueShort>(io))),
        std::nullopt, true);
  } break;

  case M_ME_TF_1: {
    info = std::make_shared<Object::ShortInfo>(
        MeasuredValueShort_getValue(reinterpret_cast<MeasuredValueShort>(io)),
        static_cast<Quality>(MeasuredValueShort_getQuality(
            reinterpret_cast<MeasuredValueShort>(io))),
        decodeTime(stationTime,
                   MeasuredValueShortWithCP56Time2a_getTimestamp(
                       reinterpret_cast<MeasuredValueShortWithCP56Time2a>(io))),
        true);
  } break;

  case M_IT_NA_1: {
    BinaryCounterReading bcr1 =
        IntegratedTotals_getBCR(reinterpret_cast<IntegratedTotals>(io));
    info = std::make_shared<Object::BinaryCounterInfo>(
        BinaryCounterReading_getValue(bcr1),
        LimitedUInt5(static_cast<uint32_t>(
            BinaryCounterReading_getSequenceNumber(bcr1))),
        static_cast<BinaryCounterQuality>(bcr1->encodedValue[4] & 0b11100000),
        std::nullopt, true);
  } break;

  case M_IT_TB_1: {
    BinaryCounterReading bcr1 =
        IntegratedTotals_getBCR(reinterpret_cast<IntegratedTotals>(io));
    info = std::make_shared<Object::BinaryCounterInfo>(
        BinaryCounterReading_getValue(bcr1),
        LimitedUInt5(static_cast<uint32_t>(
            BinaryCounterReading_getSequenceNumber(bcr1))),
        static_cast<BinaryCounterQuality>(bcr1->encodedValue[4] & 0b11100000),
        decodeTime(stationTime,
                   IntegratedTotalsWithCP56Time2a_getTimestamp(
                       reinterpret_cast<IntegratedTotalsWithCP56Time2a>(io))),
        true);
  } break;

  case M_EP_TD_1: {
    SingleEvent single_event =
        EventOfProtectionEquipmentWithCP56Time2a_getEvent(
            reinterpret_cast<EventOfProtectionEquipmentWithCP56Time2a>(io));
    info = std::make_shared<Object::ProtectionEquipmentEventInfo>(
        static_cast<EventState>(*single_event & 0b00000011),
        LimitedUInt16(CP16Time2a_getEplapsedTimeInMs(
            EventOfProtectionEquipmentWithCP56Time2a_getElapsedTime(
                reinterpret_cast<EventOfProtectionEquipmentWithCP56Time2a>(
                    io)))),
        static_cast<Quality>(*single_event & 0b11111000),
        decodeTime(
            stationTime,
            EventOfProtectionEquipmentWithCP56Time2a_getTimestamp(
                reinterpret_cast<EventOfProtectionEquipmentWithCP56Time2a>(
                    io))),
        true);
  } break;

  case M_EP_TE_1: {
    info = std::make_shared<Object::ProtectionEquipmentStartEventsInfo>(
        static_cast<StartEvents>(
            PackedStartEventsOfProtectionEquipmentWithCP56Time2a_getEvent(
                reinterpret_cast<
                    PackedStartEventsOfProtectionEquipmentWithCP56Time2a>(io)) &
            0b00111111),
        LimitedUInt16(CP16Time2a_getEplapsedTimeInMs(
            PackedStartEventsOfProtectionEquipmentWithCP56Time2a_getElapsedTime(
                reinterpret_cast<
                    PackedStartEventsOfProtectionEquipmentWithCP56Time2a>(
                    io)))),
        static_cast<Quality>(
            PackedStartEventsOfProtectionEquipmentWithCP56Time2a_getQuality(
                reinterpret_cast<
                    PackedStartEventsOfProtectionEquipmentWithCP56Time2a>(io))),
        decodeTime(
            stationTime,
            PackedStartEventsOfProtectionEquipmentWithCP56Time2a_getTimestamp(
                reinterpret_cast<
                    PackedStartEventsOfProtectionEquipmentWithCP56Time2a>(io))),
        true);
  } break;

  case M_EP_TF_1: {
    info = std::make_shared<Object::ProtectionEquipmentOutputCircuitInfo>(
        static_cast<OutputCircuits>(
            PackedOutputCircuitInfoWithCP56Time2a_getOCI(
                reinterpret_cast<PackedOutputCircuitInfoWithCP56Time2a>(io)) &
            0b00001111),
        LimitedUInt16(CP16Time2a_getEplapsedTimeInMs(
            PackedOutputCircuitInfoWithCP56Time2a_getOperatingTime(
                reinterpret_cast<PackedOutputCircuitInfoWithCP56Time2a>(io)))),
        static_cast<Quality>(PackedOutputCircuitInfoWithCP56Time2a_getQuality(
            reinterpret_cast<PackedOutputCircuitInfoWithCP56Time2a>(io))),
        decodeTime(
            stationTime,
            PackedOutputCircuitInfoWithCP56Time2a_getTimestamp(
                reinterpret_cast<PackedOutputCircuitInfoWithCP56Time2a>(io))),
        true);
  } break;

  case M_PS_NA_1: {
    StatusAndStatusChangeDetection sscd = PackedSinglePointWithSCD_getSCD(
        reinterpret_cast<PackedSinglePointWithSCD>(io));
    info = std::make_shared<Object::StatusWithChangeDetection>(
        static_cast<FieldSet16>(
            (static_cast<uint16_t>(sscd->encodedValue[0]) << 0) +
            (static_cast<uint16_t>(sscd->encodedValue[1]) << 8)),
        static_cast<FieldSet16>(
            (static_cast<uint16_t>(sscd->encodedValue[2]) << 0) +
            (static_cast<uint16_t>(sscd->encodedValue[3]) << 8)),
        static_cast<Quality>(PackedSinglePointWithSCD_getQuality(
            reinterpret_cast<PackedSinglePointWithSCD>(io))),
        std::nullopt, true);
  } break;

  case M_ME_ND_1: {
    info = std::make_shared<Object::NormalizedValueInfo>(
        NormalizedFloat(MeasuredValueNormalizedWithoutQuality_getValue(
            reinterpret_cast<MeasuredValueNormalizedWithoutQuality>(io))),
        Quality::None, std::nullopt, true);
  } break;

    /**
     * CONTROL
     */

  case C_SC_NA_1: {
    info = std::make_shared<Object::SingleCmd>(
        SingleCommand_getState(reinterpret_cast<SingleCommand>(io)),
        SingleCommand_isSelect(reinterpret_cast<SingleCommand>(io)),
        static_cast<std::uint8_t>(
            SingleCommand_getQU(reinterpret_cast<SingleCommand>(io))),
        std::nullopt, true);
  } break;

  case C_SC_TA_1: {
    info = std::make_shared<Object::SingleCmd>(
        SingleCommand_getState(reinterpret_cast<SingleCommand>(io)),
        SingleCommand_isSelect(reinterpret_cast<SingleCommand>(io)),
        static_cast<std::uint8_t>(
            SingleCommand_getQU(reinterpret_cast<SingleCommand>(io))),
        decodeTime(stationTime,
                   SingleCommandWithCP56Time2a_getTimestamp(
                       reinterpret_cast<SingleCommandWithCP56Time2a>(io))),
        true);
  } break;

  case C_DC_NA_1: {
    info = std::make_shared<Object::DoubleCmd>(
        static_cast<DoublePointValue>(
            DoubleCommand_getState(reinterpret_cast<DoubleCommand>(io))),
        DoubleCommand_isSelect(reinterpret_cast<DoubleCommand>(io)),
        static_cast<std::uint8_t>(
            DoubleCommand_getQU(reinterpret_cast<DoubleCommand>(io))),
        std::nullopt, true);
  } break;

  case C_DC_TA_1: {
    info = std::make_shared<Object::DoubleCmd>(
        static_cast<DoublePointValue>(
            DoubleCommand_getState(reinterpret_cast<DoubleCommand>(io))),
        DoubleCommand_isSelect(reinterpret_cast<DoubleCommand>(io)),
        static_cast<std::uint8_t>(
            DoubleCommand_getQU(reinterpret_cast<DoubleCommand>(io))),
        decodeTime(stationTime,
                   DoubleCommandWithCP56Time2a_getTimestamp(
                       reinterpret_cast<DoubleCommandWithCP56Time2a>(io))),
        true);
  } break;

  case C_RC_NA_1: {
    info = std::make_shared<Object::StepCmd>(
        static_cast<StepCommandValue>(
            StepCommand_getState(reinterpret_cast<StepCommand>(io))),
        StepCommand_isSelect(reinterpret_cast<StepCommand>(io)),
        static_cast<std::uint8_t>(
            StepCommand_getQU(reinterpret_cast<StepCommand>(io))),
        std::nullopt, true);
  } break;

  case C_RC_TA_1: {
    info = std::make_shared<Object::StepCmd>(
        static_cast<StepCommandValue>(
            StepCommand_getState(reinterpret_cast<StepCommand>(io))),
        StepCommand_isSelect(reinterpret_cast<StepCommand>(io)),
        static_cast<std::uint8_t>(
            StepCommand_getQU(reinterpret_cast<StepCommand>(io))),
        decodeTime(stationTime,
                   StepCommandWithCP56Time2a_getTimestamp(
                       reinterpret_cast<StepCommandWithCP56Time2a>(io))),
        true);
  } break;

  case C_SE_NA_1: {
    info = std::make_shared<Object::NormalizedCmd>(
        NormalizedFloat(SetpointCommandNormalized_getValue(
            reinterpret_cast<SetpointCommandNormalized>(io))),
        SetpointCommandNormalized_isSelect(
            reinterpret_cast<SetpointCommandNormalized>(io)),
        LimitedUInt7(static_cast<uint32_t>(SetpointCommandNormalized_getQL(
            reinterpret_cast<SetpointCommandNormalized>(io)))),
        std::nullopt, true);
  } break;

  case C_SE_TA_1: {
    info = std::make_shared<Object::NormalizedCmd>(
        NormalizedFloat(SetpointCommandNormalized_getValue(
            reinterpret_cast<SetpointCommandNormalized>(io))),
        SetpointCommandNormalized_isSelect(
            reinterpret_cast<SetpointCommandNormalized>(io)),
        LimitedUInt7(static_cast<uint32_t>(SetpointCommandNormalized_getQL(
            reinterpret_cast<SetpointCommandNormalized>(io)))),
        decodeTime(
            stationTime,
            SetpointCommandNormalizedWithCP56Time2a_getTimestamp(
                reinterpret_cast<SetpointCommandNormalizedWithCP56Time2a>(io))),
        true);
  } break;

  case C_SE_NB_1: {
    info = std::make_shared<Object::ScaledCmd>(
        LimitedInt16(SetpointCommandScaled_getValue(
            reinterpret_cast<SetpointCommandScaled>(io))),
        SetpointCommandScaled_isSelect(
            reinterpret_cast<SetpointCommandScaled>(io)),
        LimitedUInt7(static_cast<uint32_t>(SetpointCommandScaled_getQL(
            reinterpret_cast<SetpointCommandScaled>(io)))),
        std::nullopt, true);
  } break;

  case C_SE_TB_1: {
    info = std::make_shared<Object::ScaledCmd>(
        LimitedInt16(SetpointCommandScaled_getValue(
            reinterpret_cast<SetpointCommandScaled>(io))),
        SetpointCommandScaled_isSelect(
            reinterpret_cast<SetpointCommandScaled>(io)),
        LimitedUInt7(static_cast<uint32_t>(SetpointCommandScaled_getQL(
            reinterpret_cast<SetpointCommandScaled>(io)))),
        decodeTime(
            stationTime,
            SetpointCommandScaledWithCP56Time2a_getTimestamp(
                reinterpret_cast<SetpointCommandScaledWithCP56Time2a>(io))),
        true);
  } break;

  case C_SE_NC_1: {
    info = std::make_shared<Object::ShortCmd>(
        SetpointCommandShort_getValue(
            reinterpret_cast<SetpointCommandShort>(io)),
        SetpointCommandShort_isSelect(
            reinterpret_cast<SetpointCommandShort>(io)),
        LimitedUInt7(static_cast<uint32_t>(SetpointCommandShort_getQL(
            reinterpret_cast<SetpointCommandShort>(io)))),
        std::nullopt, true);
  } break;

  case C_SE_TC_1: {
    info = std::make_shared<Object::ShortCmd>(
        SetpointCommandShort_getValue(
            reinterpret_cast<SetpointCommandShort>(io)),
        SetpointCommandShort_isSelect(
            reinterpret_cast<SetpointCommandShort>(io)),
        LimitedUInt7(static_cast<uint32_t>(SetpointCommandShort_getQL(
            reinterpret_cast<SetpointCommandShort>(io)))),
        decodeTime(
            stationTime,
            SetpointCommandShortWithCP56Time2a_getTimestamp(
                reinterpret_cast<SetpointCommandShortWithCP56Time2a>(io))),
        true);
  } break;

    /**
     * PARAMETER (101 7.3.5.1..3): the kind is bits 1..6 of the QPM, LPC and
     * POP are not used
     */

  case P_ME_NA_1: {
    auto p = reinterpret_cast<ParameterNormalizedValue>(io);
    info = std::make_shared<Object::NormalizedParameter>(
        NormalizedFloat(ParameterNormalizedValue_getValue(p)),
        static_cast<CS101_KindOfParameter>(ParameterNormalizedValue_getQPM(p) &
                                           0x3F),
        true);
  } break;

  case P_ME_NB_1: {
    auto p = reinterpret_cast<ParameterScaledValue>(io);
    info = std::make_shared<Object::ScaledParameter>(
        LimitedInt16(ParameterScaledValue_getValue(p)),
        static_cast<CS101_KindOfParameter>(ParameterScaledValue_getQPM(p) &
                                           0x3F),
        true);
  } break;

  case P_ME_NC_1: {
    auto p = reinterpret_cast<ParameterFloatValue>(io);
    info = std::make_shared<Object::ShortParameter>(
        ParameterFloatValue_getValue(p),
        static_cast<CS101_KindOfParameter>(ParameterFloatValue_getQPM(p) &
                                           0x3F),
        true);
  } break;

  case C_BO_NA_1: {
    info = std::make_shared<Object::BinaryCmd>(
        Byte32(Bitstring32Command_getValue(
            reinterpret_cast<Bitstring32Command>(io))),
        std::nullopt, true);
  } break;

  case C_BO_TA_1: {
    info = std::make_shared<Object::BinaryCmd>(
        Byte32(Bitstring32Command_getValue(
            reinterpret_cast<Bitstring32Command>(io))),
        decodeTime(stationTime,
                   Bitstring32CommandWithCP56Time2a_getTimestamp(
                       reinterpret_cast<Bitstring32CommandWithCP56Time2a>(io))),
        true);
  } break;
  case C_CS_NA_1: {
    info = std::make_shared<Object::ClockSyncInfo>(
        decodeTime(stationTime,
                   ClockSynchronizationCommand_getTime(
                       reinterpret_cast<ClockSynchronizationCommand>(io))),
        true);
  } break;

  case M_EI_NA_1:
  case C_IC_NA_1:
  case C_CI_NA_1:
  case C_RD_NA_1:
  case C_TS_NA_1:
    // allow get valid message to pass and extract informationObjectAddress
    // even though no further info is extracted
    break;

    /**
     * Unhandled message
     */

  default:
    // peer-controlled: never write to stderr per frame (log flooding), the
    // frame is ignored anyway; visible with c104.set_debug_mode(MESSAGE)
    DEBUG_PRINT(Debug::Message, std::string("Unsupported type ") +
                                    TypeID_toString(type) + " ignored");
  }
  return info;
}

InformationObject Transformer::asInformationObject(
    const std::shared_ptr<Object::Information> &info,
    const std::uint_fast32_t informationObjectAddress,
    const IEC60870_5_TypeID type, const Object::StationTime &stationTime,
    const bool select) {
  if (!info) {
    throw std::invalid_argument("Cannot encode without information");
  }
  // recorded_at, else processed_at as module generated time tag (DEC-5)
  auto encodeTime = [&info, &stationTime](sCP56Time2a &out) {
    if (const auto recorded = info->getRecordedAtDateTime()) {
      stationTime.encode(*recorded, out, false);
    } else {
      stationTime.encode(info->getProcessedAtDateTime(), out, true);
    }
  };
  InformationObject io = nullptr;

  switch (type) {

  // Valid cause of transmission: 2,3,5,11,12,20-36
  case M_SP_NA_1: {
    auto i = as<Object::SingleInfo>(info);
    io = reinterpret_cast<InformationObject>(SinglePointInformation_create(
        nullptr, informationObjectAddress, i->isOn(),
        static_cast<uint8_t>(std::get<Quality>(i->getQuality()))));
  } break;

    // Valid cause of transmission: 2,3,5,11,12,20-36
  case M_SP_TB_1: {
    auto i = as<Object::SingleInfo>(info);
    sCP56Time2a time{};
    encodeTime(time);
    io = reinterpret_cast<InformationObject>(SinglePointWithCP56Time2a_create(
        nullptr, informationObjectAddress, i->isOn(),
        static_cast<uint8_t>(std::get<Quality>(i->getQuality())), &time));
  } break;

    // Valid cause of transmission: 2,3,5,11,12,20-36
  case M_DP_NA_1: {
    auto i = as<Object::DoubleInfo>(info);
    io = reinterpret_cast<InformationObject>(DoublePointInformation_create(
        nullptr, informationObjectAddress, i->getState(),
        static_cast<uint8_t>(std::get<Quality>(i->getQuality()))));
  } break;

    // Valid cause of transmission: 2,3,5,11,12,20-36
  case M_DP_TB_1: {
    auto i = as<Object::DoubleInfo>(info);
    sCP56Time2a time{};
    encodeTime(time);
    io = reinterpret_cast<InformationObject>(DoublePointWithCP56Time2a_create(
        nullptr, informationObjectAddress, i->getState(),
        static_cast<uint8_t>(std::get<Quality>(i->getQuality())), &time));
  } break;

    // Valid cause of transmission: 2,3,5,11,12,20-36
  case M_ST_NA_1: {
    auto i = as<Object::StepInfo>(info);
    io = reinterpret_cast<InformationObject>(StepPositionInformation_create(
        nullptr, informationObjectAddress, i->getPosition().get(),
        i->isTransient(),
        static_cast<uint8_t>(std::get<Quality>(i->getQuality()))));
  } break;

    // Valid cause of transmission: 2,3,5,11,12,20-36
  case M_ST_TB_1: {
    auto i = as<Object::StepInfo>(info);
    sCP56Time2a time{};
    encodeTime(time);
    io = reinterpret_cast<InformationObject>(StepPositionWithCP56Time2a_create(
        nullptr, informationObjectAddress, i->getPosition().get(),
        i->isTransient(),
        static_cast<uint8_t>(std::get<Quality>(i->getQuality())), &time));
  } break;

  case M_BO_NA_1: {
    auto i = as<Object::BinaryInfo>(info);
    io = reinterpret_cast<InformationObject>(BitString32_createEx(
        nullptr, informationObjectAddress, i->getBlob().get(),
        static_cast<uint8_t>(std::get<Quality>(i->getQuality()))));
  } break;

  case M_BO_TB_1: {
    auto i = as<Object::BinaryInfo>(info);
    sCP56Time2a time{};
    encodeTime(time);
    io = reinterpret_cast<InformationObject>(Bitstring32WithCP56Time2a_createEx(
        nullptr, informationObjectAddress, i->getBlob().get(),
        static_cast<uint8_t>(std::get<Quality>(i->getQuality())), &time));
  } break;

    // Valid cause of transmission: 1,2,3,5,20-36
  case M_ME_NA_1: {
    auto i = as<Object::NormalizedInfo>(info);
    io = reinterpret_cast<InformationObject>(MeasuredValueNormalized_create(
        nullptr, informationObjectAddress, i->getActual().get(),
        static_cast<uint8_t>(std::get<Quality>(i->getQuality()))));
  } break;

    // Valid cause of transmission: 1,2,3,5,20-36
  case M_ME_TD_1: {
    auto i = as<Object::NormalizedInfo>(info);
    sCP56Time2a time{};
    encodeTime(time);
    io = reinterpret_cast<InformationObject>(
        MeasuredValueNormalizedWithCP56Time2a_create(
            nullptr, informationObjectAddress, i->getActual().get(),
            static_cast<uint8_t>(std::get<Quality>(i->getQuality())), &time));
  } break;

    // Valid cause of transmission: 1,2,3,5,20-36
  case M_ME_NB_1: {
    auto i = as<Object::ScaledInfo>(info);
    io = reinterpret_cast<InformationObject>(MeasuredValueScaled_create(
        nullptr, informationObjectAddress, i->getActual().get(),
        static_cast<uint8_t>(std::get<Quality>(i->getQuality()))));
  } break;

    // Valid cause of transmission: 1,2,3,5,20-36
  case M_ME_TE_1: {
    auto i = as<Object::ScaledInfo>(info);
    sCP56Time2a time{};
    encodeTime(time);
    io = reinterpret_cast<InformationObject>(
        MeasuredValueScaledWithCP56Time2a_create(
            nullptr, informationObjectAddress, i->getActual().get(),
            static_cast<uint8_t>(std::get<Quality>(i->getQuality())), &time));
  } break;

    // Valid cause of transmission: 1,2,3,5,20-36
  case M_ME_NC_1: {
    auto i = as<Object::ShortInfo>(info);
    io = reinterpret_cast<InformationObject>(MeasuredValueShort_create(
        nullptr, informationObjectAddress, i->getActual(),
        static_cast<uint8_t>(std::get<Quality>(i->getQuality()))));
  } break;

    // Valid cause of transmission: 1,2,3,5,20-36
  case M_ME_TF_1: {
    auto i = as<Object::ShortInfo>(info);
    sCP56Time2a time{};
    encodeTime(time);
    io = reinterpret_cast<InformationObject>(
        MeasuredValueShortWithCP56Time2a_create(
            nullptr, informationObjectAddress, i->getActual(),
            static_cast<uint8_t>(std::get<Quality>(i->getQuality())), &time));
  } break;

  case M_IT_NA_1: {
    auto i = as<Object::BinaryCounterInfo>(info);
    // the frozen reading, or the running one if never frozen (DEC-9)
    const auto reading = i->getReported();
    const auto q = reading.quality;
    // The BCR is copied into the information object, so a zero-initialized
    // stack instance is enough: no heap allocation and no destroy (see
    // BinaryCounterReading_create / IntegratedTotals_create).
    sBinaryCounterReading bcr{};
    BinaryCounterReading _value =
        BinaryCounterReading_create(&bcr, reading.value, reading.sequence.get(),
                                    ::test(q, BinaryCounterQuality::Carry),
                                    ::test(q, BinaryCounterQuality::Adjusted),
                                    ::test(q, BinaryCounterQuality::Invalid));
    io = reinterpret_cast<InformationObject>(
        IntegratedTotals_create(nullptr, informationObjectAddress, _value));
  } break;

  case M_IT_TB_1: {
    auto i = as<Object::BinaryCounterInfo>(info);
    // the frozen reading, or the running one if never frozen (DEC-9)
    const auto reading = i->getReported();
    const auto q = reading.quality;
    sCP56Time2a time{};
    if (reading.frozenAt.has_value()) {
      // time of the freeze, taken by the module (D4)
      stationTime.encode(*reading.frozenAt, time, true);
    } else {
      encodeTime(time);
    }
    sBinaryCounterReading bcr{};
    BinaryCounterReading _value =
        BinaryCounterReading_create(&bcr, reading.value, reading.sequence.get(),
                                    ::test(q, BinaryCounterQuality::Carry),
                                    ::test(q, BinaryCounterQuality::Adjusted),
                                    ::test(q, BinaryCounterQuality::Invalid));
    io = reinterpret_cast<InformationObject>(
        IntegratedTotalsWithCP56Time2a_create(nullptr, informationObjectAddress,
                                              _value, &time));
  } break;

  case M_EP_TD_1: {
    auto i = as<Object::ProtectionEquipmentEventInfo>(info);
    sCP56Time2a time{};
    encodeTime(time);
    sCP16Time2a elapsed{};
    CP16Time2a_setEplapsedTimeInMs(&elapsed, i->getElapsed_ms().get());
    tSingleEvent event =
        ((static_cast<uint8_t>(i->getState()) & 0b00000011) |
         (static_cast<uint8_t>(std::get<Quality>(i->getQuality())) &
          0b11111000));
    io = reinterpret_cast<InformationObject>(
        EventOfProtectionEquipmentWithCP56Time2a_create(
            nullptr, informationObjectAddress, &event, &elapsed, &time));
  } break;

  case M_EP_TE_1: {
    auto i = as<Object::ProtectionEquipmentStartEventsInfo>(info);
    sCP56Time2a time{};
    encodeTime(time);
    sCP16Time2a elapsed{};
    CP16Time2a_setEplapsedTimeInMs(&elapsed, i->getRelayDuration_ms().get());
    io = reinterpret_cast<InformationObject>(
        PackedStartEventsOfProtectionEquipmentWithCP56Time2a_create(
            nullptr, informationObjectAddress,
            static_cast<uint8_t>(i->getEvents()),
            static_cast<uint8_t>(std::get<Quality>(i->getQuality())), &elapsed,
            &time));
  } break;

  case M_EP_TF_1: {
    auto i = as<Object::ProtectionEquipmentOutputCircuitInfo>(info);
    sCP56Time2a time{};
    encodeTime(time);
    sCP16Time2a elapsed{};
    CP16Time2a_setEplapsedTimeInMs(&elapsed, i->getRelayOperating_ms().get());
    io = reinterpret_cast<InformationObject>(
        PackedOutputCircuitInfoWithCP56Time2a_create(
            nullptr, informationObjectAddress,
            static_cast<uint8_t>(i->getCircuits()),
            static_cast<uint8_t>(std::get<Quality>(i->getQuality())), &elapsed,
            &time));
  } break;

  case M_PS_NA_1: {
    auto i = as<Object::StatusWithChangeDetection>(info);
    sStatusAndStatusChangeDetection sscd{};
    auto status = static_cast<uint16_t>(i->getStatus());
    auto changed = static_cast<uint16_t>(i->getChanged());
    sscd.encodedValue[0] = (status >> 0) & 0b11111111;
    sscd.encodedValue[1] = (status >> 8) & 0b11111111;
    sscd.encodedValue[2] = (changed >> 0) & 0b11111111;
    sscd.encodedValue[3] = (changed >> 8) & 0b11111111;
    io = reinterpret_cast<InformationObject>(PackedSinglePointWithSCD_create(
        nullptr, informationObjectAddress, &sscd,
        static_cast<uint8_t>(std::get<Quality>(i->getQuality()))));
  } break;

    // float Measurement Value (NORMALIZED) - Quality
  case M_ME_ND_1: {
    auto i = as<Object::NormalizedInfo>(info);
    io = reinterpret_cast<InformationObject>(
        MeasuredValueNormalizedWithoutQuality_create(
            nullptr, informationObjectAddress, i->getActual().get()));
  } break;

  case C_SC_NA_1: {
    auto i = as<Object::SingleCmd>(info);
    io = reinterpret_cast<InformationObject>(
        SingleCommand_create(nullptr, informationObjectAddress, i->isOn(),
                             select, static_cast<uint8_t>(i->getQualifier())));
  } break;

  case C_SC_TA_1: {
    auto i = as<Object::SingleCmd>(info);
    sCP56Time2a time{};
    encodeTime(time);
    io = reinterpret_cast<InformationObject>(SingleCommandWithCP56Time2a_create(
        nullptr, informationObjectAddress, i->isOn(), select,
        static_cast<uint8_t>(i->getQualifier()), &time));
  } break;

  case C_DC_NA_1: {
    auto i = as<Object::DoubleCmd>(info);
    io = reinterpret_cast<InformationObject>(
        DoubleCommand_create(nullptr, informationObjectAddress, i->getState(),
                             select, static_cast<uint8_t>(i->getQualifier())));
  } break;

  case C_DC_TA_1: {
    auto i = as<Object::DoubleCmd>(info);
    sCP56Time2a time{};
    encodeTime(time);
    io = reinterpret_cast<InformationObject>(DoubleCommandWithCP56Time2a_create(
        nullptr, informationObjectAddress, i->getState(), select,
        static_cast<uint8_t>(i->getQualifier()), &time));
  } break;

  case C_RC_NA_1: {
    auto i = as<Object::StepCmd>(info);
    io = reinterpret_cast<InformationObject>(
        StepCommand_create(nullptr, informationObjectAddress, i->getStep(),
                           select, static_cast<uint8_t>(i->getQualifier())));
  } break;

  case C_RC_TA_1: {
    auto i = as<Object::StepCmd>(info);
    sCP56Time2a time{};
    encodeTime(time);
    io = reinterpret_cast<InformationObject>(StepCommandWithCP56Time2a_create(
        nullptr, informationObjectAddress, i->getStep(), select,
        static_cast<uint8_t>(i->getQualifier()), &time));
  } break;

  case C_BO_NA_1: {
    auto i = as<Object::BinaryCmd>(info);
    io = reinterpret_cast<InformationObject>(Bitstring32Command_create(
        nullptr, informationObjectAddress, i->getBlob().get()));
  } break;

  case C_BO_TA_1: {
    auto i = as<Object::BinaryCmd>(info);
    sCP56Time2a time{};
    encodeTime(time);
    io = reinterpret_cast<InformationObject>(
        Bitstring32CommandWithCP56Time2a_create(
            nullptr, informationObjectAddress, i->getBlob().get(), &time));
  } break;

  case C_SE_NA_1: {
    auto i = as<Object::NormalizedCmd>(info);
    io = reinterpret_cast<InformationObject>(SetpointCommandNormalized_create(
        nullptr, informationObjectAddress, i->getTarget().get(), select,
        i->getQualifier().get()));
  } break;

  case C_SE_TA_1: {
    auto i = as<Object::NormalizedCmd>(info);
    sCP56Time2a time{};
    encodeTime(time);
    io = reinterpret_cast<InformationObject>(
        SetpointCommandNormalizedWithCP56Time2a_create(
            nullptr, informationObjectAddress, i->getTarget().get(), select,
            i->getQualifier().get(), &time));
  } break;

  case C_SE_NB_1: {
    auto i = as<Object::ScaledCmd>(info);
    io = reinterpret_cast<InformationObject>(SetpointCommandScaled_create(
        nullptr, informationObjectAddress, i->getTarget().get(), select,
        i->getQualifier().get()));
  } break;

  case C_SE_TB_1: {
    auto i = as<Object::ScaledCmd>(info);
    sCP56Time2a time{};
    encodeTime(time);
    io = reinterpret_cast<InformationObject>(
        SetpointCommandScaledWithCP56Time2a_create(
            nullptr, informationObjectAddress, i->getTarget().get(), select,
            i->getQualifier().get(), &time));
  } break;

    // float Setpoint Command (SHORT)
  case C_SE_NC_1: {
    auto i = as<Object::ShortCmd>(info);
    io = reinterpret_cast<InformationObject>(SetpointCommandShort_create(
        nullptr, informationObjectAddress, i->getTarget(), select,
        i->getQualifier().get()));
  } break;

    // float Setpoint Command (SHORT) + Extended Time
  case C_SE_TC_1: {
    auto i = as<Object::ShortCmd>(info);
    sCP56Time2a time{};
    encodeTime(time);
    io = reinterpret_cast<InformationObject>(
        SetpointCommandShortWithCP56Time2a_create(
            nullptr, informationObjectAddress, i->getTarget(), select,
            i->getQualifier().get(), &time));
  } break;

    // parameters of measured values: QPM = kind, LPC = POP = 0
  case P_ME_NA_1: {
    auto i = as<Object::NormalizedParameter>(info);
    io = reinterpret_cast<InformationObject>(ParameterNormalizedValue_create(
        nullptr, informationObjectAddress, i->getTarget().get(),
        static_cast<QualifierOfParameterMV>(i->getKind())));
  } break;

  case P_ME_NB_1: {
    auto i = as<Object::ScaledParameter>(info);
    io = reinterpret_cast<InformationObject>(ParameterScaledValue_create(
        nullptr, informationObjectAddress, i->getTarget().get(),
        static_cast<QualifierOfParameterMV>(i->getKind())));
  } break;

  case P_ME_NC_1: {
    auto i = as<Object::ShortParameter>(info);
    io = reinterpret_cast<InformationObject>(ParameterFloatValue_create(
        nullptr, informationObjectAddress, i->getTarget(),
        static_cast<QualifierOfParameterMV>(i->getKind())));
  } break;

  case M_SP_TA_1:
  case M_DP_TA_1:
  case M_ST_TA_1:
  case M_BO_TA_1:
  case M_ME_TA_1:
  case M_ME_TB_1:
  case M_ME_TC_1:
  case M_IT_TA_1:
  case M_EP_TA_1:
  case M_EP_TB_1:
  case M_EP_TC_1: {
    throw std::invalid_argument("CP24Time based messages "
                                "not supported by norm IEC60870-5-104!");
  }

  default:
    throw std::invalid_argument("Unsupported type " +
                                std::string(TypeID_toString(type)));
  }
  return io;
}

InformationObject Transformer::asInformationObject(
    const std::shared_ptr<Object::Information> &info,
    const std::uint_fast32_t informationObjectAddress, const bool timestamp,
    const Object::StationTime &stationTime, const bool select) {
  if (!info) {
    throw std::invalid_argument("Cannot encode without information");
  }
  return asInformationObject(info, informationObjectAddress,
                             asType(*info, timestamp), stationTime, select);
}
