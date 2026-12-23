# ESP32 firmware. Host tests are a separate project in tests/, because they need the PC compiler.
cmake_minimum_required(VERSION 3.25)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON) # For clangd and clang-tidy.
set(CESSPOOL_ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}")
set(CESSPOOL_NODE master CACHE STRING "Firmware to build: a directory in cesspool/")
if(CESSPOOL_NODE STREQUAL "master_linux"
   OR NOT EXISTS "${CESSPOOL_ROOT_DIR}/cesspool/${CESSPOOL_NODE}/CMakeLists.txt")
  message(FATAL_ERROR "Unknown CESSPOOL_NODE: ${CESSPOOL_NODE}")
endif()

# --------------------------------------------------------------------------------------------------
# ESP-IDF; it must know all components before project().
set(EXTRA_COMPONENT_DIRS
    "${CESSPOOL_ROOT_DIR}/cesspool/${CESSPOOL_NODE}"
    "${CESSPOOL_ROOT_DIR}/platforms/esp32/board"
    "${CESSPOOL_ROOT_DIR}/platforms/esp32/cloud/https_client"
    "${CESSPOOL_ROOT_DIR}/platforms/esp32/configuration/configuration_store"
    "${CESSPOOL_ROOT_DIR}/platforms/esp32/connectivity/ble_provisioning"
    "${CESSPOOL_ROOT_DIR}/platforms/esp32/connectivity/simulated_provisioning"
    "${CESSPOOL_ROOT_DIR}/platforms/esp32/connectivity/wifi_station"
    "${CESSPOOL_ROOT_DIR}/platforms/esp32/device"
    "${CESSPOOL_ROOT_DIR}/platforms/esp32/human_machine_interface/display"
    "${CESSPOOL_ROOT_DIR}/platforms/esp32/human_machine_interface/input"
    "${CESSPOOL_ROOT_DIR}/platforms/esp32/observability"
    "${CESSPOOL_ROOT_DIR}/platforms/esp32/security/radio_authenticator"
    "${CESSPOOL_ROOT_DIR}/platforms/esp32/security/secure_entropy")
# The bench nodes must not pull in the production adapters and their managed components.
if(NOT CESSPOOL_NODE STREQUAL "master")
  set(EXTRA_COMPONENT_DIRS
      "${CESSPOOL_ROOT_DIR}/cesspool/${CESSPOOL_NODE}"
      "${CESSPOOL_ROOT_DIR}/platforms/esp32/board"
      "${CESSPOOL_ROOT_DIR}/platforms/esp32/connectivity/bench_uart"
      "${CESSPOOL_ROOT_DIR}/platforms/esp32/device"
      "${CESSPOOL_ROOT_DIR}/platforms/esp32/measurement/ultrasonic"
      "${CESSPOOL_ROOT_DIR}/platforms/esp32/observability")
endif()
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(cesspool)
if(NOT CESSPOOL_NODE STREQUAL "master" AND NOT IDF_TARGET STREQUAL "esp32")
  message(FATAL_ERROR "${CESSPOOL_NODE} needs an ESP32: add -D IDF_TARGET=esp32, see docs/lab/wiring.md")
endif()

list(APPEND CMAKE_MODULE_PATH "${CESSPOOL_ROOT_DIR}/cmake")
include(CesspoolLibrary)
include(CompilerWarnings)
include(QpCpp)

# The generator of R&D flags needs PyYAML, which the Python of ESP-IDF has.
idf_build_get_property(Python3_EXECUTABLE PYTHON)

# --------------------------------------------------------------------------------------------------
cesspool_add_qpcpp(PORT_SOURCE ports/esp-idf/qf_port.cpp PORT_INCLUDE_DIR ports/esp-idf)
target_compile_options(
  qpcpp
  PRIVATE "SHELL:-include freertos/idf_additions.h"
  # The port includes the stdio.h of ESP-IDF, which uses ssize_t without defining it.
  INTERFACE "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include sys/types.h>")
target_link_libraries(qpcpp PUBLIC idf::freertos)

add_subdirectory(packages)
add_subdirectory(runtime)

# --------------------------------------------------------------------------------------------------
# idf.py host_tests: configures, builds and runs the host tests.
FetchContent_GetProperties(qpcpp SOURCE_DIR qpcpp_source_dir)
set(host_tests_dir "${CESSPOOL_ROOT_DIR}/build/host-tests")
add_custom_target(
  host_tests
  COMMAND
    ${CMAKE_COMMAND} -S "${CESSPOOL_ROOT_DIR}/tests" -B "${host_tests_dir}"
    "-DFETCHCONTENT_SOURCE_DIR_QPCPP=${qpcpp_source_dir}" "-DPython3_EXECUTABLE=${Python3_EXECUTABLE}"
  COMMAND ${CMAKE_COMMAND} --build "${host_tests_dir}" --parallel --target check
  USES_TERMINAL VERBATIM)
