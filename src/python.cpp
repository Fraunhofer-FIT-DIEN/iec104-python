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
 * @file python.cpp
 * @brief python module and bindings
 *
 * @package iec104-python
 * @namespace
 *
 * @authors Martin Unkel <martin.unkel@fit.fraunhofer.de>
 *
 */

#include "bindings.h"

#ifdef VERSION_INFO
#define PY_MODULE(var) PYBIND11_MODULE(_c104, var, py::mod_gil_not_used())
#else
#define VERSION_INFO "embedded"
#include <pybind11/embed.h>
#define PY_MODULE(var)                                                         \
  PYBIND11_EMBEDDED_MODULE(c104, var, py::mod_gil_not_used())
#endif

using namespace pybind11::literals;

/**
 * @brief Generates a string representation of the raw bytes data from a Python
 * bytes object.
 *
 * This function interprets the contents of the provided Python bytes object as
 * a binary buffer, retrieves the data using a memory view, and formats it into
 * a string.
 *
 * @param obj A Python bytes object to be processed and explained.
 * @return std::string A formatted string representation of the raw byte data.
 */
std::string explain_bytes(std::string_view obj) {
  return Remote::rawMessageFormatter(
      reinterpret_cast<const unsigned char *>(obj.data()),
      static_cast<int>(obj.size()));
}

/**
 * @brief Converts a Python bytes object into a formatted dictionary explaining
 * its contents.
 *
 * This function takes a Python bytes object, creates a memory view for
 * accessing its internal buffer, and utilizes a formatter function to represent
 * the raw message contents as a Python dictionary. The dictionary provides a
 * structured explanation of the data within the bytes object.
 *
 * @param obj A Python bytes object containing the raw byte data to be
 * explained.
 * @return py::dict A Python dictionary representing the structured format of
 * the raw byte data.
 */
py::dict explain_bytes_dict(std::string_view obj) {
  return Remote::rawMessageDictionaryFormatter(
      reinterpret_cast<const unsigned char *>(obj.data()),
      static_cast<int>(obj.size()));
}

PY_MODULE(m) {
  enableUtf8ConsoleOutput();

  // Coordinated shutdown: atexit handlers run while the interpreter is still
  // fully alive (registered at import, so after the user's own handlers).
  // Mark the shutdown first, so lib60870 threads stop calling into python,
  // then stop live clients and servers, joining their threads before
  // finalization could leave them blocked in PyGILState_Ensure().
  py::module_::import("atexit").attr("register")(py::cpp_function([]() {
    Module::beginShutdown();
    Client::stopAllForShutdown();
    Server::stopAllForShutdown();
    Remote::TransportSecurity::flushEventsForShutdown();
  }));

  py::options options;
  options.disable_function_signatures();
  options.disable_enum_members_docstring();

  init_enums(m);

  init_numbers(m);

  init_date_time(m);

  init_protocol_parameters(m);

  init_transport_security(m);

  m.def("explain_bytes", &explain_bytes,
        R"def(explain_bytes(apdu: bytes) -> str

analyze protocol APDU bytes and convert it into a human-readable interpretation

Parameters
----------
apdu: bytes
    APDU protocol bytes

Returns
-------
str
    information about provided APDU in str representation

Example
-------
>>> def sv_on_receive_raw(server: c104.Server, data: bytes) -> None:
>>>    print("SV] -->| {1} [{0}] | SERVER {2}:{3}".format(data.hex(), c104.explain_bytes(apdu=data), server.ip, server.port))
)def",
        "apdu"_a, py::return_value_policy::copy);

  m.def("explain_bytes_dict", &explain_bytes_dict,
        R"def(explain_bytes_dict(apdu: bytes) -> dict[str, typing.Any]

analyze protocol APDU bytes and extract information into a dictionary

Parameters
----------
apdu: bytes
    APDU protocol bytes

Returns
-------
dict
    information about APDU in dictionary :code:`{"format":str, "type":str, "cot":str, "rx": Optional[int],
    "tx": Optional[int], "numberOfObjects": Optional[int], "sequence": Optional[bool], "negative": Optional[bool],
    "test": Optional[bool], "commonAddress": Optional[int], "originatorAddress": Optional[int],
    "firstInformationObjectAddress": Optional[int], "elements": Optional[str]}`

Example
-------
>>> def sv_on_receive_raw(server: c104.Server, data: bytes) -> None:
>>>    print("SV] -->| {1} [{0}] | SERVER {2}:{3}".format(data.hex(), c104.explain_bytes_dict(apdu=data), server.ip, server.port))
)def",
        "apdu"_a, py::return_value_policy::copy);

  m.def("set_debug_mode", &setDebug,
        R"def(set_debug_mode(mode: c104.Debug) -> None

set the debug mode

Parameters
----------
mode: c104.Debug
    debug mode bitset

Example
-------
>>> c104.set_debug_mode(mode=c104.Debug.Client|c104.Debug.Connection)
)def",
        "mode"_a);
  m.def("get_debug_mode", &getDebug, R"def(get_debug_mode() -> c104.Debug

get current debug mode

Returns
----------
c104.Debug
    debug mode bitset

Example
-------
>>> mode = c104.get_debug_mode()
)def",
        py::return_value_policy::copy);
  m.def("enable_debug", &enableDebug,
        R"def(enable_debug(mode: c104.Debug) -> None

enable additional debugging modes

Parameters
----------
mode: c104.Debug
    debug mode bitset

Example
-------
>>> c104.set_debug_mode(mode=c104.Debug.Client|c104.Debug.Connection)
>>> c104.enable_debug(mode=c104.Debug.Callback|c104.Debug.Gil)
>>> c104.get_debug_mode() == c104.Debug.Client|c104.Debug.Connection|c104.Debug.Callback|c104.Debug.Gil
)def",
        "mode"_a);
  m.def("disable_debug", &disableDebug,
        R"def(disable_debug(mode: c104.Debug) -> None

disable debugging modes

Parameters
----------
mode: c104.Debug
    debug mode bitset

Example
-------
>>> c104.set_debug_mode(mode=c104.Debug.Client|c104.Debug.Connection|c104.Debug.Callback|c104.Debug.Gil)
>>> c104.disable_debug(mode=c104.Debug.Callback|c104.Debug.Gil)
>>> c104.get_debug_mode() == c104.Debug.Client|c104.Debug.Connection
)def",
        "mode"_a);

  init_client(m);

  init_server(m);

  init_connection(m);

  init_station(m);

  init_data_point(m);

  init_information(m);

  init_incoming_message(m);

  init_batch(m);

  //*/

  m.attr("__version__") = VERSION_INFO;
}
