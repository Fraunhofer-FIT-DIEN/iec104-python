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
 * @file Shutdown.h
 * @brief coordinated python shutdown state
 *
 * @package iec104-python
 * @namespace module
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#ifndef C104_MODULE_SHUTDOWN_H
#define C104_MODULE_SHUTDOWN_H

#include <atomic>

namespace Module {

/**
 * @brief set by the atexit hook of the c104 module, before the interpreter
 * starts to finalize
 *
 * Py_IsFinalizing() alone cannot protect foreign threads: it may only be
 * called with a thread state, and PyGILState_Ensure() hangs a thread forever
 * once finalization began. This flag needs neither and is set while the
 * interpreter is still fully alive, so a thread that observes it skips any
 * further python work (TLS event callbacks, deferred reference releases).
 */
inline std::atomic_bool shutdownStarted{false};

/// @brief true once the c104 atexit hook started the shutdown
inline bool isShuttingDown() noexcept { return shutdownStarted.load(); }

/// @brief mark the start of the python shutdown (atexit hook)
inline void beginShutdown() noexcept { shutdownStarted.store(true); }

/// @brief undo beginShutdown(), only for tests in a still running process
inline void resetShutdownForTesting() noexcept { shutdownStarted.store(false); }

} // namespace Module

#endif // C104_MODULE_SHUTDOWN_H
