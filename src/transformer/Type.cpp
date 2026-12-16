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
    info = std::make_shared<NormalizedInfo>(NormalizedFloat(0), Quality::None,
                                            std::nullopt, false);
    break;
  case M_ME_ND_1:
    info = std::make_shared<NormalizedValueInfo>(
        NormalizedFloat(0), Quality::None, std::nullopt, false);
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
  case P_ME_NA_1:
    info = std::make_shared<NormalizedParameter>(
        NormalizedFloat(0), CS101_KindOfParameter::THRESHOLD, false);
    break;
  case P_ME_NB_1:
    info = std::make_shared<ScaledParameter>(
        LimitedInt16(0), CS101_KindOfParameter::THRESHOLD, false);
    break;
  case P_ME_NC_1:
    info = std::make_shared<ShortParameter>(
        0.0f, CS101_KindOfParameter::THRESHOLD, false);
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
      {typeid(NormalizedValueInfo), {M_ME_ND_1, 0}},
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
      {typeid(NormalizedParameter), {P_ME_NA_1, 0}},
      {typeid(ScaledParameter), {P_ME_NB_1, 0}},
      {typeid(ShortParameter), {P_ME_NC_1, 0}},
  };
  return forms;
}

} // namespace

std::shared_ptr<Information>
Transformer::returnInformation(const Information &command) {
  const auto at = command.getRecordedAt();
  if (const auto *c = dynamic_cast<const SingleCmd *>(&command)) {
    return SingleInfo::create(c->isOn(), Quality::None, at);
  }
  if (const auto *c = dynamic_cast<const DoubleCmd *>(&command)) {
    return DoubleInfo::create(c->getState(), Quality::None, at);
  }
  if (const auto *c = dynamic_cast<const StepCmd *>(&command)) {
    // a regulating step has no position: one step down or up from 0
    return StepInfo::create(
        LimitedInt7(c->getStep() == IEC60870_STEP_LOWER ? -1 : 1), false,
        Quality::None, at);
  }
  if (const auto *c = dynamic_cast<const BinaryCmd *>(&command)) {
    return BinaryInfo::create(c->getBlob(), Quality::None, at);
  }
  if (const auto *c = dynamic_cast<const NormalizedCmd *>(&command)) {
    return NormalizedInfo::create(c->getTarget(), Quality::None, at);
  }
  if (const auto *c = dynamic_cast<const ScaledCmd *>(&command)) {
    return ScaledInfo::create(c->getTarget(), Quality::None, at);
  }
  if (const auto *c = dynamic_cast<const ShortCmd *>(&command)) {
    return ShortInfo::create(c->getTarget(), Quality::None, at);
  }
  return nullptr;
}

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

bool Transformer::hasForm(const Information &info, const bool timestamp) {
  const auto &forms = typeForms();
  const auto it = forms.find(std::type_index(typeid(info)));
  if (it == forms.end()) {
    return false;
  }
  return (timestamp ? it->second.timed : it->second.plain) != 0;
}

bool Transformer::hasTimeTag(const IEC60870_5_TypeID type) {
  switch (type) {
  case M_SP_TB_1:
  case M_DP_TB_1:
  case M_ST_TB_1:
  case M_BO_TB_1:
  case M_ME_TD_1:
  case M_ME_TE_1:
  case M_ME_TF_1:
  case M_IT_TB_1:
  case M_EP_TD_1:
  case M_EP_TE_1:
  case M_EP_TF_1:
  case C_SC_TA_1:
  case C_DC_TA_1:
  case C_RC_TA_1:
  case C_SE_TA_1:
  case C_SE_TB_1:
  case C_SE_TC_1:
  case C_BO_TA_1:
    return true;
  default:
    return false;
  }
}

IEC60870_5_TypeID Transformer::withoutTimeTag(const IEC60870_5_TypeID type) {
  switch (type) {
  case M_SP_TB_1:
    return M_SP_NA_1;
  case M_DP_TB_1:
    return M_DP_NA_1;
  case M_ST_TB_1:
    return M_ST_NA_1;
  case M_BO_TB_1:
    return M_BO_NA_1;
  case M_ME_TD_1:
    return M_ME_NA_1;
  case M_ME_TE_1:
    return M_ME_NB_1;
  case M_ME_TF_1:
    return M_ME_NC_1;
  case M_IT_TB_1:
    return M_IT_NA_1;
  case C_SC_TA_1:
    return C_SC_NA_1;
  case C_DC_TA_1:
    return C_DC_NA_1;
  case C_RC_TA_1:
    return C_RC_NA_1;
  case C_SE_TA_1:
    return C_SE_NA_1;
  case C_SE_TB_1:
    return C_SE_NB_1;
  case C_SE_TC_1:
    return C_SE_NC_1;
  case C_BO_TA_1:
    return C_BO_NA_1;
  default:
    return type;
  }
}

bool Transformer::sequenceAllowed(const IEC60870_5_TypeID type) {
  switch (type) {
  case M_SP_NA_1:
  case M_DP_NA_1:
  case M_ST_NA_1:
  case M_BO_NA_1:
  case M_ME_NA_1:
  case M_ME_NB_1:
  case M_ME_NC_1:
  case M_IT_NA_1:
  case M_PS_NA_1:
  case M_ME_ND_1:
    return true;
  default:
    return false;
  }
}

bool Transformer::singleObjectOnly(const IEC60870_5_TypeID type) {
  return type == M_EP_TE_1 || type == M_EP_TF_1;
}

bool Transformer::timeTagAllowed(const CS101_CauseOfTransmission cause) {
  if (cause == CS101_COT_PERIODIC || cause == CS101_COT_BACKGROUND_SCAN) {
    return false;
  }
  return cause < CS101_COT_INTERROGATED_BY_STATION ||
         cause > CS101_COT_INTERROGATED_BY_GROUP_16;
}

std::optional<bool>
Transformer::resolveTimeTag(const CS101_CauseOfTransmission cause,
                            const std::optional<bool> requested) {
  if (timeTagAllowed(cause)) {
    return requested;
  }
  if (requested.value_or(false)) {
    throw std::invalid_argument(
        "Cause of transmission " +
        std::string(CS101_CauseOfTransmission_toString(cause)) +
        " does not allow a time tag (IEC 60870-5-104 clause 9)");
  }
  return false;
}

bool Transformer::causeAllowed(const IEC60870_5_TypeID type,
                               const CS101_CauseOfTransmission cot) {
  // IEC 60870-5-104 clause 9, assignment of causes of transmission to type
  // identifications (both directions, incl. the mirrored negative replies
  // 44..47 of control direction)
  bool result = true;
  switch (type) {
  case M_SP_NA_1:
  case M_DP_NA_1:
  case M_ST_NA_1: {
    if (cot != CS101_COT_BACKGROUND_SCAN && cot != CS101_COT_SPONTANEOUS &&
        cot != CS101_COT_REQUEST && cot != CS101_COT_RETURN_INFO_REMOTE &&
        cot != CS101_COT_RETURN_INFO_LOCAL &&
        (cot < CS101_COT_INTERROGATED_BY_STATION ||
         cot > CS101_COT_INTERROGATED_BY_GROUP_16)) {
      result = false;
    }
  } break;
  case M_BO_NA_1:
  case M_PS_NA_1: {
    if (cot != CS101_COT_BACKGROUND_SCAN && cot != CS101_COT_SPONTANEOUS &&
        cot != CS101_COT_REQUEST &&
        (cot < CS101_COT_INTERROGATED_BY_STATION ||
         cot > CS101_COT_INTERROGATED_BY_GROUP_16)) {
      result = false;
    }
  } break;
  case M_ME_NA_1:
  case M_ME_NB_1:
  case M_ME_NC_1:
  case M_ME_ND_1: {
    if (cot != CS101_COT_PERIODIC && cot != CS101_COT_BACKGROUND_SCAN &&
        cot != CS101_COT_SPONTANEOUS && cot != CS101_COT_REQUEST &&
        (cot < CS101_COT_INTERROGATED_BY_STATION ||
         cot > CS101_COT_INTERROGATED_BY_GROUP_16)) {
      result = false;
    }
  } break;
  case M_IT_NA_1:
  case M_IT_TB_1: {
    if (cot != CS101_COT_SPONTANEOUS &&
        (cot < CS101_COT_REQUESTED_BY_GENERAL_COUNTER ||
         cot > CS101_COT_REQUESTED_BY_GROUP_4_COUNTER)) {
      result = false;
    }
  } break;
  case M_SP_TB_1:
  case M_DP_TB_1:
  case M_ST_TB_1: {
    if (cot != CS101_COT_SPONTANEOUS && cot != CS101_COT_REQUEST &&
        cot != CS101_COT_RETURN_INFO_REMOTE &&
        cot != CS101_COT_RETURN_INFO_LOCAL) {
      result = false;
    }
  } break;
  case M_BO_TB_1:
  case M_ME_TD_1:
  case M_ME_TE_1:
  case M_ME_TF_1:
  case F_DR_TA_1: {
    if (cot != CS101_COT_SPONTANEOUS && cot != CS101_COT_REQUEST) {
      result = false;
    }
  } break;
  case M_EP_TD_1:
  case M_EP_TE_1:
  case M_EP_TF_1: {
    if (cot != CS101_COT_SPONTANEOUS) {
      result = false;
    }
  } break;
  case C_SC_NA_1:
  case C_SC_TA_1:
  case C_DC_NA_1:
  case C_DC_TA_1:
  case C_RC_NA_1:
  case C_RC_TA_1:
  case C_SE_NA_1:
  case C_SE_TA_1:
  case C_SE_NB_1:
  case C_SE_TB_1:
  case C_SE_NC_1:
  case C_SE_TC_1:
  case C_IC_NA_1: {
    if ((cot < CS101_COT_ACTIVATION ||
         cot > CS101_COT_ACTIVATION_TERMINATION) &&
        (cot < CS101_COT_UNKNOWN_TYPE_ID || cot > CS101_COT_UNKNOWN_IOA)) {
      result = false;
    }
  } break;
  case C_BO_NA_1:
  case C_BO_TA_1:
  case C_CI_NA_1: {
    if ((cot != CS101_COT_ACTIVATION && cot != CS101_COT_ACTIVATION_CON &&
         cot != CS101_COT_ACTIVATION_TERMINATION) &&
        (cot < CS101_COT_UNKNOWN_TYPE_ID || cot > CS101_COT_UNKNOWN_IOA)) {
      result = false;
    }
  } break;
  case M_EI_NA_1: {
    if (cot != CS101_COT_INITIALIZED) {
      result = false;
    }
  } break;
  case C_RD_NA_1: {
    // IEC 60870-5-101 7.3.4.3: control direction COT 5 (request), monitor
    // direction only the mirrored request with COT 44..47; there is no
    // confirmation (the answer is the requested object with COT 5)
    if (cot != CS101_COT_REQUEST &&
        (cot < CS101_COT_UNKNOWN_TYPE_ID || cot > CS101_COT_UNKNOWN_IOA)) {
      result = false;
    }
  } break;
  case C_CS_NA_1: {
    if (cot != CS101_COT_ACTIVATION && cot != CS101_COT_ACTIVATION_CON &&
        // cot != CS101_COT_SPONTANEOUS && only cs 101, not
        // allowed in 104
        (cot < CS101_COT_UNKNOWN_TYPE_ID || cot > CS101_COT_UNKNOWN_IOA)) {
      result = false;
    }
  } break;
  case C_RP_NA_1:
  case C_TS_TA_1: {
    if (cot != CS101_COT_ACTIVATION && cot != CS101_COT_ACTIVATION_CON &&
        (cot < CS101_COT_UNKNOWN_TYPE_ID || cot > CS101_COT_UNKNOWN_IOA)) {
      result = false;
    }
  } break;
  case P_ME_NA_1:
  case P_ME_NB_1:
  case P_ME_NC_1: {
    if (cot != CS101_COT_ACTIVATION && cot != CS101_COT_ACTIVATION_CON &&
        (cot < CS101_COT_INTERROGATED_BY_STATION ||
         cot > CS101_COT_INTERROGATED_BY_GROUP_16) &&
        (cot < CS101_COT_UNKNOWN_TYPE_ID || cot > CS101_COT_UNKNOWN_IOA)) {
      result = false;
    }
  } break;
  case P_AC_NA_1: {
    if ((cot < CS101_COT_ACTIVATION || cot > CS101_COT_DEACTIVATION_CON) &&
        (cot < CS101_COT_UNKNOWN_TYPE_ID || cot > CS101_COT_UNKNOWN_IOA)) {
      result = false;
    }
  } break;
  case F_FR_NA_1:
  case F_SR_NA_1:
  case F_LS_NA_1:
  case F_AF_NA_1:
  case F_SG_NA_1: {
    if (cot != CS101_COT_FILE_TRANSFER &&
        (cot < CS101_COT_UNKNOWN_TYPE_ID || cot > CS101_COT_UNKNOWN_IOA)) {
      result = false;
    }
  } break;
  case F_SC_NA_1: {
    if (cot != CS101_COT_REQUEST && cot != CS101_COT_FILE_TRANSFER &&
        (cot < CS101_COT_UNKNOWN_TYPE_ID || cot > CS101_COT_UNKNOWN_IOA)) {
      result = false;
    }
  } break;
  case F_SC_NB_1: {
    if (cot != CS101_COT_SPONTANEOUS && cot != CS101_COT_REQUEST &&
        cot != CS101_COT_FILE_TRANSFER &&
        (cot < CS101_COT_UNKNOWN_TYPE_ID || cot > CS101_COT_UNKNOWN_IOA)) {
      result = false;
    }
  } break;
  }

  return result;
}
