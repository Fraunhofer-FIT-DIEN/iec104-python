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
 * @file Callback.h
 * @brief mangage python callbacks and verify function signatures
 *
 * @package iec104-python
 * @namespace module
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#ifndef C104_MODULE_CALLBACK_H
#define C104_MODULE_CALLBACK_H

#include <iostream>
#include <optional>
#include <utility>

#include "module/GilAwareMutex.h"
#include "module/GilState.h"
#include "module/ScopedGilAcquire.h"
#include "module/Shutdown.h"
#include "types.h"

using namespace pybind11::literals;

namespace Module {

/**
 * @brief Marks the current thread as running a python callback.
 *
 * A callback blocks the thread that called it: a receive thread of lib60870,
 * the run thread of a client or server, or the thread of the caller. A call
 * that waits for a response of the remote side is therefore refused inside
 * every callback, see Remote::Connection::refuseWaitInCallback(). Scopes nest.
 */
class CallbackScope {
public:
  CallbackScope() noexcept { ++depth(); }
  ~CallbackScope() { --depth(); }
  CallbackScope(const CallbackScope &) = delete;
  CallbackScope &operator=(const CallbackScope &) = delete;

  /// @brief does the current thread run a python callback right now?
  static bool active() noexcept { return depth() > 0; }

private:
  static int &depth() noexcept {
    thread_local int value = 0;
    return value;
  }
};

/**
 * @brief The CallbackBase class.
 *
 * This class represents a base class for callback functions.
 * A callback function is a function that is passed as an argument to another
 * function. This class provides functionality for setting, resetting, and
 * checking if the callback function is set.
 */
class CallbackBase {
public:
  CallbackBase(std::string cb_name, std::string cb_signature)
      : callback(py::none()), name(std::move(cb_name)) {
    cb_signature.erase(
        remove_if(cb_signature.begin(), cb_signature.end(), isspace),
        cb_signature.end());
    signature = std::move(cb_signature);
  }

  // noncopyable: copies would duplicate the python reference without the GIL
  CallbackBase(const CallbackBase &) = delete;
  CallbackBase &operator=(const CallbackBase &) = delete;

  /**
   * @brief bring the text of a callable's signature (without whitespace) to
   * the form the expected signatures use
   *
   * The same annotation has several spellings: a string (``from __future__
   * import annotations``, or written as one), ``typing.Optional[X]`` and
   * ``typing.Union[X, None]`` for ``X | None`` (the only ones Python 3.9 can
   * evaluate), ``typing.List`` / ``typing.Tuple`` for ``list`` / ``tuple``.
   */
  static std::string normalizeSignature(std::string s) {
    // string annotations
    s.erase(std::remove_if(s.begin(), s.end(),
                           [](const char c) { return c == '\'' || c == '"'; }),
            s.end());
    const auto replaceAll = [&s](const std::string &from, const std::string &to,
                                 const bool word) {
      std::size_t at = 0;
      while ((at = s.find(from, at)) != std::string::npos) {
        const bool inside =
            word && at > 0 &&
            (std::isalnum(static_cast<unsigned char>(s[at - 1])) ||
             s[at - 1] == '_' || s[at - 1] == '.');
        if (inside) {
          at += from.size();
          continue;
        }
        s.replace(at, from.size(), to);
        at += to.size();
      }
    };
    replaceAll("typing.", "", true);
    replaceAll("List[", "list[", true);
    replaceAll("Tuple[", "tuple[", true);
    // typing.Union[X, None] prints its last member as NoneType
    replaceAll("NoneType", "None", true);
    // Optional[X] -> X|None, Union[A,B] -> A|B, innermost last
    for (const std::string &generic : {"Optional[", "Union["}) {
      std::size_t at = 0;
      while ((at = s.find(generic, at)) != std::string::npos) {
        const bool inside =
            at > 0 && (std::isalnum(static_cast<unsigned char>(s[at - 1])) ||
                       s[at - 1] == '_' || s[at - 1] == '.');
        if (inside) {
          at += generic.size();
          continue;
        }
        // matching bracket
        const std::size_t open = at + generic.size() - 1;
        std::size_t close = open;
        int depth = 0;
        for (; close < s.size(); ++close) {
          if (s[close] == '[') {
            ++depth;
          } else if (s[close] == ']' && --depth == 0) {
            break;
          }
        }
        if (close >= s.size()) {
          break; // unbalanced: leave it, the comparison fails
        }
        std::string inner = s.substr(open + 1, close - open - 1);
        if (generic == "Optional[") {
          inner += "|None";
        } else {
          // top-level commas separate the members
          depth = 0;
          for (auto &c : inner) {
            if (c == '[') {
              ++depth;
            } else if (c == ']') {
              --depth;
            } else if (c == ',' && depth == 0) {
              c = '|';
            }
          }
        }
        s.replace(at, close - at + 1, inner);
        // rescan from here: the inner text may hold further generics
      }
    }
    return s;
  }

  /**
   * @brief Releases the python reference with the GIL held.
   *
   * The owning object may be destroyed on a lib60870 or worker thread that
   * dropped the last shared_ptr, so the GIL cannot be assumed here.
   */
  ~CallbackBase() {
    try {
      if (!Py_IsInitialized() || callback.is_none()) {
        // interpreter is gone, or nothing worth releasing (None is never
        // freed): leak instead of touching refcounts
        callback.release();
        return;
      }
      if (hasAttachedThreadState()) {
        // holding the GIL, so finalization cannot start concurrently
        if (Module::isFinalizing()) {
          callback.release();
        } else {
          callback = py::object();
        }
        return;
      }
      // Foreign thread without a thread state, so without the GIL: checking
      // Py_IsFinalizing() and then calling PyGILState_Ensure() races with
      // interpreter shutdown, and PyGILState_Ensure() hangs the thread forever
      // once finalization began (python >= 3.12). Hand the reference to the
      // interpreter instead: Py_AddPendingCall() needs neither the GIL nor a
      // thread state, the main thread drops the reference with the GIL held.
      // If the call cannot be queued (queue full, interpreter shutting down),
      // leak it.
      PyObject *const obj = callback.release().ptr();
      if (Module::isShuttingDown()) {
        // the c104 atexit hook ran: Py_Finalize() may complete at any time,
        // a pending call queued now could be run against a dead interpreter.
        // Leaking at exit is harmless.
        return;
      }
      if (Py_AddPendingCall(&CallbackBase::releasePending, obj) != 0) {
        DEBUG_PRINT(Debug::Callback,
                    name + "] could not queue release, reference leaked");
      }
    } catch (...) {
      // never throw from a destructor; worst case the reference leaks
    }
  }

  /**
   * @brief Resets the callback function to a new value.
   *
   * This function generates a signature for the `callable` object, and compares
   *it with the expected signature. If the signatures don't match, the callback
   *function is unset, and an `invalid_argument ` exception is thrown.
   *
   * @param callable The new callback function.
   *
   * @throws std::invalid_argument If the `callable` object is not a callable or
   *if its signature does not match the expected signature.
   */
  void reset(py::object &callable) {
    DEBUG_PRINT(Debug::Callback, "REGISTER " + name);

    if (callable.is_none()) {
      unset();
      return;
    }

    auto inspect = py::module_::import("inspect");
    auto empty = inspect.attr("Parameter").attr("empty");

    // throws if callback is not a callable
    auto sig = inspect.attr("signature")(callable);
    // create a derived signature object without non-empty parameters
    auto parameters = py::dict(sig.attr("parameters"));
    auto empty_params = py::list();
    for (auto param : parameters) {
      if (param.second.attr("default").is(empty)) {
        empty_params.append(param.second);
      }
    }
    auto sig1 = inspect.attr("Signature")("parameters"_a = empty_params,
                                          "return_annotation"_a =
                                              sig.attr("return_annotation"));
    std::string callable_signature = py::cast<std::string>(py::str(sig1));
    callable_signature.erase(remove_if(callable_signature.begin(),
                                       callable_signature.end(), isspace),
                             callable_signature.end());
    callable_signature = normalizeSignature(std::move(callable_signature));

    if (signature != callable_signature) {
      unset();
      throw std::invalid_argument("Invalid callback signature, expected: " +
                                  signature + ", got: " + callable_signature);
    }
    // Drop the previous callable only after callback_mutex is released: its
    // __del__ may re-register or query this very callback.
    py::object previous;
    {
      std::lock_guard<Module::GilAwareMutex> const lock(callback_mutex);
      previous = std::exchange(callback, callable);
    }
  }

  /**
   * @brief Check if the callback function is set.
   *
   * This function checks if the callback object is not None.
   *
   * @return true if the callback function is set, false otherwise.
   */
  bool is_set() const {
    std::lock_guard<Module::GilAwareMutex> const lock(callback_mutex);

    return !callback.is_none();
  }

protected:
  /// @brief Py_AddPendingCall() target, runs on the main thread with the GIL
  static int releasePending(void *obj) {
    Py_XDECREF(static_cast<PyObject *>(obj));
    return 0;
  }

  /**
   * @brief Unsets the callback function.
   *
   * This function unsets the callback function by setting it to `py::none()`.
   * Must be called with the GIL held: dropping the reference may run python
   * code (__del__), a failure there is reported but never propagated.
   */
  void unset() noexcept(true) {
    try {
      DEBUG_PRINT(Debug::Callback, "CLEAR " + name);
      py::object previous;
      {
        std::lock_guard<Module::GilAwareMutex> const lock(callback_mutex);
        if (callback.is_none()) {
          return;
        }
        previous = std::exchange(callback, py::none());
      }
      // previous is released here, outside of callback_mutex
    } catch (...) {
      std::cerr << "[c104.Callback] " << name
                << "] unset failed, the callback may still be registered"
                << std::endl;
    }
  }

  /**
   * @brief Take a snapshot of the callback reference.
   *
   * @return the callable, or py::none() if no callback is set
   */
  py::object snapshot() const {
    std::lock_guard<Module::GilAwareMutex> const lock(callback_mutex);
    return callback;
  }

  /**
   * @brief Report an exception raised by the python callback.
   *
   * The handler stays registered: a remote peer must not be able to strip a
   * validation hook by provoking an exception in it (callers treat a failed
   * call as a rejected request instead). The exception is handed to
   * sys.unraisablehook with the callable as context, exactly like python does
   * for exceptions in __del__ or ctypes callbacks: the default hook prints
   * the traceback to stderr, applications may install their own hook to
   * alert, count or terminate. Must not throw, because call() is noexcept and
   * runs on lib60870 threads.
   *
   * @param cb the callable that raised
   * @param e the exception fetched by pybind11
   */
  void reportException(const py::object &cb, py::error_already_set &e) const
      noexcept(true) {
    DEBUG_PRINT(Debug::Callback,
                name + "] raised, request rejected, handler kept");
    try {
      e.discard_as_unraisable(cb);
    } catch (...) {
      // the hook itself failed; python already dropped the error
    }
  }

  /**
   * @brief Report a return value that cannot be converted to the expected type.
   *
   * Raises a TypeError through sys.unraisablehook, see reportException() for
   * the no-throw and keep-handler rationale.
   *
   * @param cb the callable that produced the value
   * @param result_type the python type name of the returned value
   */
  void reportCastError(const py::object &cb,
                       const std::string &result_type) const noexcept(true) {
    DEBUG_PRINT(Debug::Callback, name + "] incompatible return value, "
                                        "request rejected, handler kept");
    try {
      std::string expected = signature.substr(signature.find("->") + 2);
      try {
        auto inspect = py::module_::import("inspect");
        auto sig = inspect.attr("signature")(cb);
        expected =
            py::cast<std::string>(py::str(sig.attr("return_annotation")));
      } catch (...) {
        // fall back to the annotation of the registered signature
      }
      std::string const msg =
          name + ": cannot convert returned type " + result_type +
          " to expected type " + expected +
          ". Please make sure your callback function is returning an "
          "instance of " +
          expected + " or a compatible type.";
      PyErr_SetString(PyExc_TypeError, msg.c_str());
      PyErr_WriteUnraisable(cb.ptr());
    } catch (...) {
      PyErr_Clear();
    }
  }

  /**
   * @brief Discard a python error indicator left behind by a failed call.
   *
   * pybind11 raises the indicator (`set_error()`) *before* it throws, e.g. when
   * an argument cannot be converted to a python object or a return value has an
   * unregistered type. Containing the C++ exception alone would leave that
   * indicator pending, and it would then be attributed to whatever python call
   * runs next on this thread. Only called when a thread state is available: on
   * a foreign thread without the GIL there is no indicator of ours to clear.
   */
  static void discardPendingError() noexcept(true) {
    try {
      if (hasAttachedThreadState() && PyErr_Occurred() != nullptr) {
        PyErr_Clear();
      }
    } catch (...) {
      // nothing left to report to
    }
  }

  /**
   * @brief Report a C++ exception thrown while invoking the callback.
   *
   * Covers everything that is neither a python exception nor a failed return
   * value conversion, e.g. an argument that pybind11 cannot convert.
   */
  void reportUnknownError() const noexcept(true) {
    try {
      std::string what = "unknown error";
      try {
        throw;
      } catch (const std::exception &e) {
        what = e.what();
      } catch (...) {
      }
      discardPendingError();
      std::cerr << "[c104.Callback] " << name
                << "] failed to invoke the callback: " << what
                << ", request rejected, handler kept" << std::endl;
    } catch (...) {
      // stderr itself failed, nothing left to report to
    }
  }

  /// @brief callback function reference
  py::object callback;

  /// @brief callback function name, used for debug logging
  std::string name{"Callback"};

  /// @brief callback function signature, used for validation
  std::string signature{"() -> None"};

  /// @brief mutex for accessing the callback object
  mutable Module::GilAwareMutex callback_mutex{"Callback::callback_mutex"};
};

/**
 * @brief The Callback class (with return type).
 *
 * This class is used for managing user-defined callback functions.
 * It allows assigning a function with well-known signature to be executed at a
 * specific point, and provides mechanisms for invoking the function securely
 * and receiving the return value.
 */
template <typename T> class Callback : public CallbackBase {
public:
  Callback(std::string cb_name, std::string cb_signature)
      : CallbackBase(std::move(cb_name), std::move(cb_signature)) {}

  /**
   * @brief Calls the callback function with the given values.
   *
   * The result is returned by value instead of being stored in the object, so
   * concurrent calls (free-threaded builds) can never observe each other's
   * result. A callback that raises or returns an incompatible value stays
   * registered; the caller decides what a missing result means (fail closed).
   *
   * @tparam Types The types of the values to pass to the callback
   * @param values The values to pass to the callback
   * @return the converted return value, or std::nullopt if no callback is set,
   * the callback raised or the return value could not be converted to T
   */
  template <typename... Types>
  std::optional<T> call(Types &&...values) noexcept(true) {
    auto const cb = this->snapshot();
    if (cb.is_none()) {
      return std::nullopt;
    }

    // locals, not members: call() may run concurrently in free-threaded builds
    std::chrono::steady_clock::time_point begin;
    if (DEBUG_TEST(Debug::Callback)) {
      begin = std::chrono::steady_clock::now();
    }

    std::optional<T> result;
    std::string result_type{"None"};
    bool called = false;
    try {
      CallbackScope const scope;
      py::object res = cb(std::forward<Types>(values)...);
      called = true;

      // Safely get the result type as a string
      result_type = py::cast<std::string>(py::str(res.get_type()));

      // Cast the result to the expected type
      result = res.cast<T>();
    } catch (py::error_already_set &e) {
      this->reportException(cb, e);
    } catch (py::builtin_exception &e) {
      if (called) {
        this->reportCastError(cb, result_type);
      } else {
        // an argument could not be converted, the callable never ran
        this->reportUnknownError();
      }
    } catch (...) {
      // e.g. an argument that cannot be converted to python or bad_alloc:
      // call() is noexcept and runs on lib60870 threads, so fail closed
      // instead of terminating the process
      this->reportUnknownError();
    }

    if (DEBUG_TEST(Debug::Callback)) {
      DEBUG_PRINT_CONDITION(true, Debug::Callback,
                            name + "] Stats | TOTAL " + TICTOCNOW(begin));
    }

    return result;
  }
};

/**
 * @brief The Callback class (no return type).
 *
 * This class is used for managing user-defined callback functions.
 * It allows assigning a function with well-known signature to be executed at a
 * specific point, and provides mechanisms for invoking the function securely
 * without receiving a return value.
 */
template <> class Callback<void> : public CallbackBase {
public:
  Callback(const std::string &cb_name, const std::string &cb_signature)
      : CallbackBase(cb_name, cb_signature) {}

  /**
   * @brief Calls the callback function with the given values.
   *
   * A callback that raises stays registered.
   *
   * @tparam Types The types of the values.
   * @param values The values to pass to the callback function.
   * @return bool Returns true if the callback function is called successfully,
   * false if no callback is set or the callback raised.
   */
  template <typename... Types> bool call(Types &&...values) noexcept(true) {
    auto const cb = this->snapshot();
    if (cb.is_none()) {
      return false;
    }

    // locals, not members: call() may run concurrently in free-threaded builds
    std::chrono::steady_clock::time_point begin;
    if (DEBUG_TEST(Debug::Callback)) {
      begin = std::chrono::steady_clock::now();
    }

    bool success = false;
    try {
      {
        CallbackScope const scope;
        cb(std::forward<Types>(values)...);
      }
      success = true;
    } catch (py::error_already_set &e) {
      this->reportException(cb, e);
    } catch (...) {
      // see Callback<T>::call(): never terminate from a noexcept call
      this->reportUnknownError();
    }

    if (DEBUG_TEST(Debug::Callback)) {
      DEBUG_PRINT_CONDITION(true, Debug::Callback,
                            name + "] Stats | TOTAL " + TICTOCNOW(begin));
    }

    return success;
  }
};

} // namespace Module

#endif // C104_MODULE_CALLBACK_H
