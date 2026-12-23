# Host tests: production code compiled for the PC. Run them with "idf.py host_tests", or directly:
#   cmake -S tests -B build/host-tests
#   cmake --build build/host-tests --parallel --target check
#
# One level only (also a CTest label, for example ctest -L sct):
#   check_ut   unit tests of packages/
#   check_mt   module tests of single actors
#   check_sct  component tests of the whole master firmware on virtual hardware
cmake_minimum_required(VERSION 3.25)
project(cesspool_host_tests LANGUAGES CXX)

cmake_path(SET CESSPOOL_ROOT_DIR NORMALIZE "${CMAKE_CURRENT_LIST_DIR}/..")
set(CESSPOOL_BUILD_TESTS ON)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
# Also for Catch2: it must be built with the same standard as the tests.
set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# The strict set targets the 32-bit firmware; 64-bit integer types would add false alarms.
set(CESSPOOL_STRICT_WARNINGS OFF)

enable_testing()
list(APPEND CMAKE_MODULE_PATH "${CESSPOOL_ROOT_DIR}/cmake")
include(CesspoolLibrary)
include(CompilerWarnings)
include(HostTesting)
include(QpCpp)

# --------------------------------------------------------------------------------------------------
find_package(Threads REQUIRED)
cesspool_add_qpcpp(
  PORT_SOURCE "${CMAKE_CURRENT_LIST_DIR}/qp_port/DeterministicPort.cc"
  PORT_INCLUDE_DIR ports/posix)
target_link_libraries(qpcpp PUBLIC Threads::Threads)

add_subdirectory("${CESSPOOL_ROOT_DIR}/packages" packages)
add_subdirectory("${CESSPOOL_ROOT_DIR}/runtime" runtime)
# Added from here because cesspool/master itself is an ESP-IDF component.
add_subdirectory("${CESSPOOL_ROOT_DIR}/cesspool/master/tests/sct/first_configuration" sct/first_configuration)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  add_subdirectory("${CESSPOOL_ROOT_DIR}/cesspool/master_linux" master_linux)
endif()
add_subdirectory("${CESSPOOL_ROOT_DIR}/cesspool/master/tests/sct/telemetry" sct/telemetry)

# --------------------------------------------------------------------------------------------------
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME "Layers include only what they may depend on"
         COMMAND "${Python3_EXECUTABLE}" "${CESSPOOL_ROOT_DIR}/tools/check_architecture.py" "${CESSPOOL_ROOT_DIR}")
set_tests_properties("Layers include only what they may depend on" PROPERTIES LABELS ut)

cesspool_add_check_targets()
