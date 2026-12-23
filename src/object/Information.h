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
 * @file Information.h
 * @brief forwarding header: all information classes
 *
 * @package iec104-python
 * @namespace object
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#ifndef C104_OBJECT_INFORMATION_H
#define C104_OBJECT_INFORMATION_H

#include "object/information/BinaryCmd.h"
#include "object/information/BinaryCounterInfo.h"
#include "object/information/BinaryInfo.h"
#include "object/information/ClockSyncInfo.h"
#include "object/information/Command.h"
#include "object/information/DoubleCmd.h"
#include "object/information/DoubleInfo.h"
#include "object/information/Information.h"
#include "object/information/NormalizedCmd.h"
#include "object/information/NormalizedInfo.h"
#include "object/information/NormalizedValueInfo.h"
#include "object/information/Parameter.h"
#include "object/information/ProtectionEquipmentEventInfo.h"
#include "object/information/ProtectionEquipmentOutputCircuitInfo.h"
#include "object/information/ProtectionEquipmentStartEventsInfo.h"
#include "object/information/ScaledCmd.h"
#include "object/information/ScaledInfo.h"
#include "object/information/ShortCmd.h"
#include "object/information/ShortInfo.h"
#include "object/information/SingleCmd.h"
#include "object/information/SingleInfo.h"
#include "object/information/StatusWithChangeDetection.h"
#include "object/information/StepCmd.h"
#include "object/information/StepInfo.h"

#endif // C104_OBJECT_INFORMATION_H
