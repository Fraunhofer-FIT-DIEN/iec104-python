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
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with iec104-python. If not, see <https://www.gnu.org/licenses/>.
 *
 * See LICENSE file for the complete license text.
 *
 *
 * @file c104_mbedtls_config.h
 * @brief settings added to the default configuration of mbedtls
 * (MBEDTLS_USER_CONFIG_FILE)
 *
 * Every TLS connection runs on its own thread, and all of them share the PSA
 * key store, the session cache and the random number generator of mbedtls.
 * Without MBEDTLS_THREADING_C these are not protected. The mutex functions
 * come from src/mbedtls/Threading.cpp, the same on every platform.
 *
 * @package iec104-python
 * @namespace
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#ifndef C104_MBEDTLS_CONFIG_H
#define C104_MBEDTLS_CONFIG_H

#define MBEDTLS_THREADING_C
#define MBEDTLS_THREADING_ALT

#endif // C104_MBEDTLS_CONFIG_H
