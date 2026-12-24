cmake_minimum_required(VERSION 3.15)
project(c104 LANGUAGES CXX)

# ##############################################################################
# COMPILE FLAGS
# ##############################################################################

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_VERBOSE_MAKEFILE ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

message(STATUS "Processor: ${CMAKE_SYSTEM_PROCESSOR}")
message(STATUS "ModulePath: ${CMAKE_MODULE_PATH}")

if(DEFINED ENV{TOOLCHAIN})
  message(STATUS "TOOLCHAIN: $ENV{TOOLCHAIN}")
endif()

list(APPEND c104_PRIVATE_DEFINITIONS VERSION_INFO=\"${C104_VERSION_INFO}\")

# ##############################################################################
# pybind11 and Python3
# ##############################################################################

message(STATUS "Add Pybind11")

# A free threaded Python for Windows has the import library python3XXt.lib.
# FindPython of CMake below 3.30 looks for python3XX.lib only: it takes the one
# of another installation or none, and the linker misses python3XXt.lib. The
# interpreter knows where its own library is.
if(WIN32
   AND DEFINED Python_EXECUTABLE
   AND NOT DEFINED Python_LIBRARY)
  execute_process(
    COMMAND
      "${Python_EXECUTABLE}" -c
      "import os, sys, sysconfig; print(os.path.join(sys.base_prefix, 'libs', 'python%d%dt.lib' % sys.version_info[:2]).replace(os.sep, '/') if sysconfig.get_config_var('Py_GIL_DISABLED') else '')"
    OUTPUT_VARIABLE _FREE_THREADED_PYTHON_LIBRARY
    OUTPUT_STRIP_TRAILING_WHITESPACE)
  if(_FREE_THREADED_PYTHON_LIBRARY AND EXISTS
                                       "${_FREE_THREADED_PYTHON_LIBRARY}")
    message(
      STATUS "Free threaded Python library: ${_FREE_THREADED_PYTHON_LIBRARY}")
    set(Python_LIBRARY
        "${_FREE_THREADED_PYTHON_LIBRARY}"
        CACHE FILEPATH "Path to Python library")
  endif()
endif()

set(Python_FIND_STRATEGY "LOCATION")
set(Python_FIND_REGISTRY "LAST")
set(PYBIND11_FINDPYTHON ON)
add_subdirectory(depends/pybind11)
list(APPEND c104_tests_PRIVATE_LIBRARIES pybind11::embed)
if(WIN32)
  list(APPEND c104_tests_PRIVATE_LIBRARIES pybind11::windows_extras)
endif()

# Run Python to check for GIL status
execute_process(
  COMMAND
    ${Python_EXECUTABLE} -c
    "import sysconfig; print(bool(sysconfig.get_config_var('Py_GIL_DISABLED')) and 1 or 0)"
  OUTPUT_VARIABLE PYTHON_FREE_THREADED
  OUTPUT_STRIP_TRAILING_WHITESPACE)
if(PYTHON_FREE_THREADED)
  # set Py_GIL_DISABLED=1 to build pybind11 for free threaded python
  list(APPEND c104_PRIVATE_DEFINITIONS Py_GIL_DISABLED=1)
  message(STATUS "Python is running without GIL (free threaded)")

  # fix library path on windows
  if(WIN32 AND DEFINED Python_LIBRARY)
    get_filename_component(_PYTHON_LIB_DIR "${Python_LIBRARY}" DIRECTORY)
    get_filename_component(_PYTHON_LIB_NAME "${Python_LIBRARY}" NAME_WE)
    get_filename_component(_PYTHON_LIB_EXT "${Python_LIBRARY}" EXT)

    # Check if library name already has 't' suffix
    if(NOT _PYTHON_LIB_NAME MATCHES "t$")
      set(_PYTHON_LIB_NAME "${_PYTHON_LIB_NAME}t")
      set(_CORRECTED_PYTHON_LIBRARY
          "${_PYTHON_LIB_DIR}/${_PYTHON_LIB_NAME}${_PYTHON_LIB_EXT}")

      message(STATUS "Hotfix free-threaded Python library path:")
      message(STATUS "  Original: ${Python_LIBRARY}")
      message(STATUS "  Corrected: ${_CORRECTED_PYTHON_LIBRARY}")

      # Verify the corrected library exists
      if(EXISTS "${_CORRECTED_PYTHON_LIBRARY}")
        set(Python_LIBRARY
            "${_CORRECTED_PYTHON_LIBRARY}"
            CACHE STRING "Path to Python library" FORCE)
        set(Python_LIBRARIES
            "${_CORRECTED_PYTHON_LIBRARY}"
            CACHE STRING "Python libraries" FORCE)
      else()
        message(
          WARNING
            "Corrected Python library file not found: ${_CORRECTED_PYTHON_LIBRARY}"
        )
      endif()
    endif()

  endif()
else()
  message(STATUS "Python is running with GIL (classic)")
endif()

# ##############################################################################
# atomic
# ##############################################################################

set(ATOMIC_TEST_SOURCE
    "
        #include <atomic>
        int main() { std::atomic<int64_t> i(0); i++; return 0; }
    ")
check_cxx_source_compiles("${ATOMIC_TEST_SOURCE}" ATOMIC_INT64_IS_BUILTIN)
if(NOT ATOMIC_INT64_IS_BUILTIN)
  set(CMAKE_REQUIRED_LIBRARIES atomic)
  check_cxx_source_compiles("${ATOMIC_TEST_SOURCE}"
                            ATOMIC_INT64_REQUIRES_LIBATOMIC)
  if(ATOMIC_INT64_REQUIRES_LIBATOMIC)
    list(APPEND c104_PRIVATE_LIBRARIES atomic)
    list(APPEND c104_tests_PRIVATE_LIBRARIES atomic)
  endif()
  unset(CMAKE_REQUIRED_LIBRARIES)
endif()

# ##############################################################################
# lib60870-C 2.3.3
# ##############################################################################
message(STATUS "Add lib60870")
set(BUILD_COMMON
    ON
    CACHE BOOL "Build the platform abstraction layer (HAL)")
set(BUILD_HAL
    ON
    CACHE BOOL
          "Build common code (shared with other libraries - e.g. libiec61850)")
set(BUILD_EXAMPLES
    OFF
    CACHE BOOL "Build the examples")
set(BUILD_TESTS
    OFF
    CACHE BOOL "Build the tests")
if(EXISTS "${PROJECT_SOURCE_DIR}/depends/mbedtls/library")
  message(STATUS "> copy mbedtls")
  file(
    MAKE_DIRECTORY
    "${PROJECT_SOURCE_DIR}/depends/lib60870/lib60870-C/dependencies/mbedtls-3.6"
  )
  file(
    COPY depends/mbedtls/library depends/mbedtls/include
         depends/mbedtls/CMakeLists.txt
    DESTINATION
      "${PROJECT_SOURCE_DIR}/depends/lib60870/lib60870-C/dependencies/mbedtls-3.6"
  )
else()
  if(EXISTS
     "${PROJECT_SOURCE_DIR}/depends/lib60870/lib60870-C/dependencies/mbedtls-3.6/library"
  )
    message(STATUS " > Use existing copy of mbedtls")
  else()
    message(FATAL_ERROR "> mbedtls not found")
  endif()
endif()
# mbedtls with mutexes: every TLS connection has its own thread, and all of them
# share the PSA key store, the session cache and the random number generator.
# The settings are added to the default configuration of mbedtls, the mutex
# functions come from src/mbedtls/Threading.cpp.
include_directories(src/mbedtls)
add_definitions(-DMBEDTLS_USER_CONFIG_FILE="c104_mbedtls_config.h")
add_subdirectory(depends/lib60870/lib60870-C)
list(APPEND c104_PRIVATE_LIBRARIES lib60870)
list(APPEND c104_tests_PRIVATE_LIBRARIES lib60870)

# ##############################################################################
# c104
# ##############################################################################

include_directories(
  src depends/lib60870/lib60870-C/src/inc/api
  depends/lib60870/lib60870-C/src/hal/inc
  depends/lib60870/lib60870-C/src/common/inc depends/mbedtls/include)

set(c104_SOURCES
    src/numbers.h
    src/bitflag.h
    src/constants.h
    src/debug.h
    src/debug.cpp
    src/enums.h
    src/enums.cpp
    src/types.cpp
    src/types.h
    src/ProtocolParameters.cpp
    src/ProtocolParameters.h
    src/module/Callback.h
    src/module/ScopedGilAcquire.h
    src/module/ScopedGilRelease.h
    src/module/ThreadOwner.h
    src/module/Shutdown.h
    src/module/Tuple.h
    src/module/TaskLimiter.h
    src/module/GilAwareMutex.h
    src/module/GilState.h
    src/object/DateTime.cpp
    src/object/DateTime.h
    src/object/DateTimeCaster.h
    src/object/Information.h
    src/object/information/Information.h
    src/object/information/Command.h
    src/object/information/ClockSyncInfo.h
    src/object/information/SingleInfo.h
    src/object/information/SingleCmd.h
    src/object/information/DoubleInfo.h
    src/object/information/DoubleCmd.h
    src/object/information/StepInfo.h
    src/object/information/StepCmd.h
    src/object/information/BinaryInfo.h
    src/object/information/BinaryCmd.h
    src/object/information/NormalizedInfo.h
    src/object/information/NormalizedValueInfo.h
    src/object/information/NormalizedCmd.h
    src/object/information/ScaledInfo.h
    src/object/information/ScaledCmd.h
    src/object/information/ShortInfo.h
    src/object/information/ShortCmd.h
    src/object/information/BinaryCounterInfo.h
    src/object/information/ProtectionEquipmentEventInfo.h
    src/object/information/ProtectionEquipmentStartEventsInfo.h
    src/object/information/ProtectionEquipmentOutputCircuitInfo.h
    src/object/information/StatusWithChangeDetection.h
    src/object/information/Parameter.h
    src/object/DataPoint.h
    src/object/Station.h
    src/remote/Helper.h
    src/remote/Peer.h
    src/remote/Helper.cpp
    src/mbedtls/c104_mbedtls_config.h
    src/mbedtls/threading_alt.h
    src/mbedtls/Threading.cpp
    src/remote/TransportSecurity.cpp
    src/remote/TransportSecurity.h
    src/remote/Connection.cpp
    src/remote/ConnectionFile.cpp
    src/remote/ConnectionRedundancy.cpp
    src/remote/FileTransferError.h
    src/remote/Connection.h
    src/remote/message/IMessageInterface.h
    src/remote/message/IncomingMessage.cpp
    src/remote/message/IncomingMessage.h
    src/remote/message/OutgoingMessage.cpp
    src/remote/message/OutgoingMessage.h
    src/transformer/Information.cpp
    src/transformer/Information.h
    src/transformer/Type.cpp
    src/transformer/Type.h
    src/remote/message/Batch.cpp
    src/remote/message/Batch.h
    src/Client.cpp
    src/Client.h
    src/Server.cpp
    src/Server.h
    src/ServerFile.cpp
    src/object/FileInfo.h
    src/object/information/Information.cpp
    src/object/information/Command.cpp
    src/object/information/ClockSyncInfo.cpp
    src/object/information/SingleInfo.cpp
    src/object/information/SingleCmd.cpp
    src/object/information/DoubleInfo.cpp
    src/object/information/DoubleCmd.cpp
    src/object/information/StepInfo.cpp
    src/object/information/StepCmd.cpp
    src/object/information/BinaryInfo.cpp
    src/object/information/BinaryCmd.cpp
    src/object/information/NormalizedInfo.cpp
    src/object/information/NormalizedCmd.cpp
    src/object/information/ScaledInfo.cpp
    src/object/information/ScaledCmd.cpp
    src/object/information/ShortInfo.cpp
    src/object/information/ShortCmd.cpp
    src/object/information/BinaryCounterInfo.cpp
    src/object/information/ProtectionEquipmentEventInfo.cpp
    src/object/information/ProtectionEquipmentStartEventsInfo.cpp
    src/object/information/ProtectionEquipmentOutputCircuitInfo.cpp
    src/object/information/StatusWithChangeDetection.cpp
    src/object/information/Parameter.cpp
    src/object/DataPoint.cpp
    src/object/Station.cpp
    src/bindings.h
    src/enumsPy.cpp
    src/numbersPy.cpp
    src/ProtocolParametersPy.cpp
    src/remote/TransportSecurityPy.cpp
    src/ClientPy.cpp
    src/ServerPy.cpp
    src/remote/ConnectionPy.cpp
    src/object/DateTimePy.cpp
    src/object/StationPy.cpp
    src/object/DataPointPy.cpp
    src/object/InformationPy.cpp
    src/remote/message/IncomingMessagePy.cpp
    src/remote/message/BatchPy.cpp
    src/python.cpp)

pybind11_add_module(_c104 MODULE OPT_SIZE ${c104_SOURCES})

if(c104_PRIVATE_LIBRARIES)
  target_link_libraries(_c104 PRIVATE ${c104_PRIVATE_LIBRARIES})
endif()

target_compile_definitions(_c104 PRIVATE ${c104_PRIVATE_DEFINITIONS})

# ##############################################################################
# Tests with Catch2
# ##############################################################################

if(EXISTS "${PROJECT_SOURCE_DIR}/depends/catch/src"
   AND EXISTS "${PROJECT_SOURCE_DIR}/tests/main.cpp")
  message(STATUS "Add catch2 and tests")

  add_executable(
    c104_tests
    ${c104_SOURCES}
    tests/test_object_datapoint.cpp
    tests/test_object_station.cpp
    tests/test_remote_message_batch.cpp
    tests/test_remote_message_helper.cpp
    tests/test_server_interrogation.cpp
    tests/test_enums_types.cpp
    tests/test_message.cpp
    tests/test_transport_security.cpp
    tests/test_object.cpp
    tests/test_server.cpp
    tests/test_connection_client.cpp
    tests/test_loopback.cpp
    tests/test_server_file.cpp
    tests/test_server_redundancy.cpp
    tests/test_client_file.cpp
    tests/test_client_redundancy.cpp
    tests/test_api_gaps.cpp
    tests/test_protocol_parameters.cpp
    tests/test_module_functions.cpp
    tests/test_callback_signature.cpp
    tests/test_point_logic.cpp
    tests/test_enum_sweep.cpp
    tests/test_teardown.cpp
    tests/test_security_low.cpp
    tests/test_security_reaudit.cpp
    tests/test_gil_state.cpp
    tests/test_object_datetime.cpp
    tests/test_object_information.cpp
    tests/test_transformer.cpp
    tests/test_point_info.cpp
    tests/test_info_validation.cpp
    tests/test_groups.cpp
    tests/test_interrogation_groups.cpp
    tests/test_counter_freeze.cpp
    tests/main.cpp)

  if(TARGET c104_tests)
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION OFF)

    add_subdirectory(depends/catch)
    list(APPEND c104_tests_PRIVATE_LIBRARIES Catch2::Catch2)

    if(c104_tests_PRIVATE_LIBRARIES)
      target_link_libraries(c104_tests PRIVATE ${c104_tests_PRIVATE_LIBRARIES})
    endif()

    include(CTest)
    include(Catch)
    catch_discover_tests(c104_tests)

  endif()

  add_executable(c104_test_client ${c104_SOURCES} src/main_client.cpp)

  if(c104_tests_PRIVATE_LIBRARIES)
    target_link_libraries(c104_test_client
                          PRIVATE ${c104_tests_PRIVATE_LIBRARIES})
  endif()

  add_executable(c104_test_server ${c104_SOURCES} src/main_server.cpp)

  if(c104_tests_PRIVATE_LIBRARIES)
    target_link_libraries(c104_test_server
                          PRIVATE ${c104_tests_PRIVATE_LIBRARIES})
  endif()
else()
  message(STATUS "Skip catch2 and tests")
endif()
