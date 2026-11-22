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
 * @file Type.cpp
 * @brief mapping between type identifications and Information classes
 *
 * @package iec104-python
 * @namespace transformer
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "transformer/Type.h"

#include <stdexcept>
#include <string>
#include <typeindex>
#include <unordered_map>

using namespace Object;

std::shared_ptr<Information>
Transformer::fromType(const IEC60870_5_TypeID type) {
  std::shared_ptr<Information> info;
  switch (type) {
  case M_SP_NA_1:
    info =
        std::make_shared<SingleInfo>(false, Quality::None, std::nullopt, false);
    break;
  case M_SP_TB_1:
    info = std::make_shared<SingleInfo>(
        false, Quality::None, std::chrono::system_clock::now(), false);
    break;
  case C_SC_NA_1:
    info = std::make_shared<SingleCmd>(
        false, false, CS101_QualifierOfCommand::NONE, std::nullopt, false);
    break;
  case C_SC_TA_1:
    info = std::make_shared<SingleCmd>(false, false,
                                       CS101_QualifierOfCommand::NONE,
                                       std::chrono::system_clock::now(), false);
    break;
  case M_DP_NA_1:
    info = std::make_shared<DoubleInfo>(IEC60870_DOUBLE_POINT_OFF,
                                        Quality::None, std::nullopt, false);
    break;
  case M_DP_TB_1:
    info =
        std::make_shared<DoubleInfo>(IEC60870_DOUBLE_POINT_OFF, Quality::None,
                                     std::chrono::system_clock::now(), false);
    break;
  case C_DC_NA_1:
    info = std::make_shared<DoubleCmd>(IEC60870_DOUBLE_POINT_OFF, false,
                                       CS101_QualifierOfCommand::NONE,
                                       std::nullopt, false);
    break;
  case C_DC_TA_1:
    info = std::make_shared<DoubleCmd>(IEC60870_DOUBLE_POINT_OFF, false,
                                       CS101_QualifierOfCommand::NONE,
                                       std::chrono::system_clock::now(), false);
    break;
  case M_ST_NA_1:
    info = std::make_shared<StepInfo>(LimitedInt7(0), false, Quality::None,
                                      std::nullopt, false);
    break;
  case M_ST_TB_1:
    info = std::make_shared<StepInfo>(LimitedInt7(0), false, Quality::None,
                                      std::chrono::system_clock::now(), false);
    break;
  case C_RC_NA_1:
    info = std::make_shared<StepCmd>(IEC60870_STEP_LOWER, false,
                                     CS101_QualifierOfCommand::NONE,
                                     std::nullopt, false);
    break;
  case C_RC_TA_1:
    info = std::make_shared<StepCmd>(IEC60870_STEP_LOWER, false,
                                     CS101_QualifierOfCommand::NONE,
                                     std::chrono::system_clock::now(), false);
    break;
  case M_ME_NA_1:
  case M_ME_ND_1:
    info = std::make_shared<NormalizedInfo>(NormalizedFloat(0), Quality::None,
                                            std::nullopt, false);
    break;
  case M_ME_TD_1:
    info = std::make_shared<NormalizedInfo>(NormalizedFloat(0), Quality::None,
                                            std::chrono::system_clock::now(),
                                            false);
    break;
  case C_SE_NA_1:
    info = std::make_shared<NormalizedCmd>(
        NormalizedFloat(0), false, LimitedUInt7(0), std::nullopt, false);
    break;
  case C_SE_TA_1:
    info = std::make_shared<NormalizedCmd>(
        NormalizedFloat(0), false, LimitedUInt7(0),
        std::chrono::system_clock::now(), false);
    break;
  case M_ME_NB_1:
    info = std::make_shared<ScaledInfo>(LimitedInt16(0), Quality::None,
                                        std::nullopt, false);
    break;
  case M_ME_TE_1:
    info =
        std::make_shared<ScaledInfo>(LimitedInt16(0), Quality::None,
                                     std::chrono::system_clock::now(), false);
    break;
  case C_SE_NB_1:
    info = std::make_shared<ScaledCmd>(LimitedInt16(0), false, LimitedUInt7(0),
                                       std::nullopt, false);
    break;
  case C_SE_TB_1:
    info = std::make_shared<ScaledCmd>(LimitedInt16(0), false, LimitedUInt7(0),
                                       std::chrono::system_clock::now(), false);
    break;
  case M_ME_NC_1:
    info = std::make_shared<ShortInfo>(0.0, Quality::None, std::nullopt, false);
    break;
  case M_ME_TF_1:
    info = std::make_shared<ShortInfo>(0.0, Quality::None,
                                       std::chrono::system_clock::now(), false);
    break;
  case C_SE_NC_1:
    info = std::make_shared<ShortCmd>(0.0, false, LimitedUInt7(0), std::nullopt,
                                      false);
    break;
  case C_SE_TC_1:
    info = std::make_shared<ShortCmd>(0.0, false, LimitedUInt7(0),
                                      std::chrono::system_clock::now(), false);
    break;
  case M_BO_NA_1:
    info = std::make_shared<BinaryInfo>(Byte32(0), Quality::None, std::nullopt,
                                        false);
    break;
  case M_BO_TB_1:
    info = std::make_shared<BinaryInfo>(
        Byte32(0), Quality::None, std::chrono::system_clock::now(), false);
    break;
  case C_BO_NA_1:
    info = std::make_shared<BinaryCmd>(Byte32(0), std::nullopt, false);
    break;
  case C_BO_TA_1:
    info = std::make_shared<BinaryCmd>(Byte32(0),
                                       std::chrono::system_clock::now(), false);
    break;
  case M_IT_NA_1:
    info = std::make_shared<BinaryCounterInfo>(
        0, LimitedUInt5(0), BinaryCounterQuality::None, std::nullopt, false);
    break;
  case M_IT_TB_1:
    info = std::make_shared<BinaryCounterInfo>(
        0, LimitedUInt5(0), BinaryCounterQuality::None,
        std::chrono::system_clock::now(), false);
    break;
  case M_EP_TD_1:
    info = std::make_shared<ProtectionEquipmentEventInfo>(
        IEC60870_EVENTSTATE_OFF, LimitedUInt16(0), Quality::None,
        std::chrono::system_clock::now(), false);
    break;
  case M_EP_TE_1:
    info = std::make_shared<ProtectionEquipmentStartEventsInfo>(
        StartEvents::None, LimitedUInt16(0), Quality::None,
        std::chrono::system_clock::now(), false);
    break;
  case M_EP_TF_1:
    info = std::make_shared<ProtectionEquipmentOutputCircuitInfo>(
        OutputCircuits::None, LimitedUInt16(0), Quality::None,
        std::chrono::system_clock::now(), false);
    break;
  case M_PS_NA_1:
    info = std::make_shared<StatusWithChangeDetection>(
        FieldSet16(0), FieldSet16(0), Quality::None, std::nullopt, false);
    break;
  default:
    throw std::invalid_argument("Unsupported type " +
                                std::string(TypeID_toString(type)));
  }
  return info;
}

namespace {

struct TypeForms {
  /// type without time tag, 0 if the class has none
  int plain;
  /// type with CP56Time2a time tag, 0 if the class has none
  int timed;
};

const std::unordered_map<std::type_index, TypeForms> &typeForms() {
  static const std::unordered_map<std::type_index, TypeForms> forms = {
      {typeid(SingleInfo), {M_SP_NA_1, M_SP_TB_1}},
      {typeid(DoubleInfo), {M_DP_NA_1, M_DP_TB_1}},
      {typeid(StepInfo), {M_ST_NA_1, M_ST_TB_1}},
      {typeid(BinaryInfo), {M_BO_NA_1, M_BO_TB_1}},
      {typeid(NormalizedInfo), {M_ME_NA_1, M_ME_TD_1}},
      {typeid(ScaledInfo), {M_ME_NB_1, M_ME_TE_1}},
      {typeid(ShortInfo), {M_ME_NC_1, M_ME_TF_1}},
      {typeid(BinaryCounterInfo), {M_IT_NA_1, M_IT_TB_1}},
      {typeid(ProtectionEquipmentEventInfo), {0, M_EP_TD_1}},
      {typeid(ProtectionEquipmentStartEventsInfo), {0, M_EP_TE_1}},
      {typeid(ProtectionEquipmentOutputCircuitInfo), {0, M_EP_TF_1}},
      {typeid(StatusWithChangeDetection), {M_PS_NA_1, 0}},
      {typeid(SingleCmd), {C_SC_NA_1, C_SC_TA_1}},
      {typeid(DoubleCmd), {C_DC_NA_1, C_DC_TA_1}},
      {typeid(StepCmd), {C_RC_NA_1, C_RC_TA_1}},
      {typeid(BinaryCmd), {C_BO_NA_1, C_BO_TA_1}},
      {typeid(NormalizedCmd), {C_SE_NA_1, C_SE_TA_1}},
      {typeid(ScaledCmd), {C_SE_NB_1, C_SE_TB_1}},
      {typeid(ShortCmd), {C_SE_NC_1, C_SE_TC_1}},
      {typeid(ClockSyncInfo), {0, C_CS_NA_1}},
  };
  return forms;
}

} // namespace

IEC60870_5_TypeID Transformer::asType(const Information &info,
                                      const bool timestamp) {
  const auto &forms = typeForms();
  const auto it = forms.find(std::type_index(typeid(info)));
  if (it == forms.end()) {
    throw std::invalid_argument("No type for information " + info.name());
  }
  const int type = timestamp ? it->second.timed : it->second.plain;
  if (type == 0) {
    throw std::invalid_argument("Information " + info.name() +
                                (timestamp ? " has no form with time tag"
                                           : " has no form without time tag"));
  }
  return static_cast<IEC60870_5_TypeID>(type);
}
