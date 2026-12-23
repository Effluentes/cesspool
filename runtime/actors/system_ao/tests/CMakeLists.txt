cmake_minimum_required(VERSION 3.22)
project(cesspool_system_ao_host_tests LANGUAGES CXX)

include(FetchContent)
include(CTest)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(ROOT_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../..")
set(QP_SOURCE_DIR "${ROOT_DIR}/build/_deps/qpcpp-src" CACHE PATH "Path to qpcpp source tree")

if(NOT EXISTS "${QP_SOURCE_DIR}/ports/posix/qf_port.cpp")
  FetchContent_Declare(
    qpcpp
    GIT_REPOSITORY https://github.com/vChavezB/qpcpp.git
    GIT_TAG 435131fdb5ffe5cb383aa16b5cf596a1b462167a)
  FetchContent_MakeAvailable(qpcpp)
  set(QP_SOURCE_DIR "${qpcpp_SOURCE_DIR}")
endif()

FetchContent_Declare(
  Catch2
  GIT_REPOSITORY https://github.com/catchorg/Catch2.git
  GIT_TAG v3.7.1)
FetchContent_MakeAvailable(Catch2)

add_library(
  qpcpp_posix STATIC
  "${QP_SOURCE_DIR}/src/qf/qep_hsm.cpp"
  "${QP_SOURCE_DIR}/src/qf/qep_msm.cpp"
  "${QP_SOURCE_DIR}/src/qf/qf_act.cpp"
  "${QP_SOURCE_DIR}/src/qf/qf_actq.cpp"
  "${QP_SOURCE_DIR}/src/qf/qf_defer.cpp"
  "${QP_SOURCE_DIR}/src/qf/qf_dyn.cpp"
  "${QP_SOURCE_DIR}/src/qf/qf_mem.cpp"
  "${QP_SOURCE_DIR}/src/qf/qf_ps.cpp"
  "${QP_SOURCE_DIR}/src/qf/qf_qact.cpp"
  "${QP_SOURCE_DIR}/src/qf/qf_qeq.cpp"
  "${QP_SOURCE_DIR}/src/qf/qf_qmact.cpp"
  "${QP_SOURCE_DIR}/src/qf/qf_time.cpp"
  "${QP_SOURCE_DIR}/ports/posix/qf_port.cpp")

target_include_directories(
  qpcpp_posix SYSTEM
  PUBLIC "${QP_SOURCE_DIR}/include" "${QP_SOURCE_DIR}/src" "${QP_SOURCE_DIR}/ports/posix")
target_compile_options(qpcpp_posix PUBLIC -pthread)
target_link_options(qpcpp_posix PUBLIC -pthread)

add_executable(
  SystemAOHostTests
  "${CMAKE_CURRENT_LIST_DIR}/SystemAOHostTests.cc"
  "${ROOT_DIR}/runtime/actors/system_ao/src/SystemAO.cc"
  "${ROOT_DIR}/runtime/actors/display_ao/src/DisplayAO.cc")

target_include_directories(
  SystemAOHostTests
  PRIVATE
    "${ROOT_DIR}/runtime/actors/system_ao/include"
    "${ROOT_DIR}/runtime/actors/display_ao/include"
    "${ROOT_DIR}/runtime/actors/common/include"
    "${ROOT_DIR}/packages/configuration/configuration/include"
    "${ROOT_DIR}/packages/connectivity/wifi/include"
    "${ROOT_DIR}/packages/connectivity/provisioning/include"
    "${ROOT_DIR}/packages/cloud/configuration_sync/include"
    "${ROOT_DIR}/packages/human_machine_interface/display/include"
    "${ROOT_DIR}/packages/observability/logs/include")

target_compile_options(SystemAOHostTests PRIVATE -Wall -Wextra -Wpedantic -Werror)
target_link_libraries(SystemAOHostTests PRIVATE qpcpp_posix Catch2::Catch2WithMain)

list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
include(Catch)
catch_discover_tests(SystemAOHostTests)
