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
 * @file bindings.h
 * @brief declarations of the per-class python binding functions
 *
 * @package iec104-python
 * @namespace
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#ifndef C104_BINDINGS_H
#define C104_BINDINGS_H

#include "remote/Helper.h"
#include "types.h"

#include "Client.h"
#include "ProtocolParameters.h"
#include "Server.h"
#include "module/Shutdown.h"
#include "object/DateTime.h"
#include "object/DateTimeCaster.h"
#include "remote/message/Batch.h"

#include <pybind11/chrono.h>
#include <pybind11/operators.h>
#include <pybind11/stl.h>

#include <functional>

// Each function registers one group of classes on the module. They are
// called from src/python.cpp in this order, which is the registration order
// pybind11 needs (bases and argument types first).
void init_enums(py::module_ &m);
void init_numbers(py::module_ &m);
void init_date_time(py::module_ &m);
void init_protocol_parameters(py::module_ &m);
void init_transport_security(py::module_ &m);
void init_client(py::module_ &m);
void init_server(py::module_ &m);
void init_connection(py::module_ &m);
void init_station(py::module_ &m);
void init_data_point(py::module_ &m);
void init_information(py::module_ &m);
void init_incoming_message(py::module_ &m);
void init_batch(py::module_ &m);

#endif // C104_BINDINGS_H
