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
 * @file constants.h
 * @brief protocol constants
 *
 * @package iec104-python
 * @namespace
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#ifndef C104_CONSTANTS_H
#define C104_CONSTANTS_H

// information object address range of IEC 60870-5-104 (3 octets)
#define MAX_INFORMATION_OBJECT_ADDRESS 16777215
#define UNDEFINED_INFORMATION_OBJECT_ADDRESS 16777216
// upper bound of octets written by one send_raw call (an APDU has up to 255)
#define MAX_RAW_FRAME_SIZE 65535

#endif // C104_CONSTANTS_H
