cmake_minimum_required(VERSION 3.22)

# Generate build/compile_commands.json for clangd and clang-tidy.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")
include(composite_root)
include(add_package)
include(add_module)
include(add_component)

# --------------------------------------------------------------------------------------------------
include(FetchContent)
FetchContent_Declare(
  qpcpp
  GIT_REPOSITORY https://github.com/vChavezB/qpcpp.git
  GIT_TAG 435131fdb5ffe5cb383aa16b5cf596a1b462167a)
FetchContent_MakeAvailable(qpcpp)
set(QPCPP_src
    "${qpcpp_SOURCE_DIR}/src/qf/qep_hsm.cpp"
    "${qpcpp_SOURCE_DIR}/src/qf/qep_msm.cpp"
    "${qpcpp_SOURCE_DIR}/src/qf/qf_act.cpp"
    "${qpcpp_SOURCE_DIR}/src/qf/qf_actq.cpp"
    "${qpcpp_SOURCE_DIR}/src/qf/qf_defer.cpp"
    "${qpcpp_SOURCE_DIR}/src/qf/qf_dyn.cpp"
    "${qpcpp_SOURCE_DIR}/src/qf/qf_mem.cpp"
    "${qpcpp_SOURCE_DIR}/src/qf/qf_ps.cpp"
    "${qpcpp_SOURCE_DIR}/src/qf/qf_qact.cpp"
    "${qpcpp_SOURCE_DIR}/src/qf/qf_qeq.cpp"
    "${qpcpp_SOURCE_DIR}/src/qf/qf_qmact.cpp"
    "${qpcpp_SOURCE_DIR}/src/qf/qf_time.cpp"
    "${qpcpp_SOURCE_DIR}/ports/esp-idf/qf_port.cpp")
add_library(qpcpp STATIC ${QPCPP_src})

target_include_directories(
  qpcpp SYSTEM
  PUBLIC ${qpcpp_SOURCE_DIR}/include "${qpcpp_SOURCE_DIR}/src"
         ${qpcpp_SOURCE_DIR}/ports/esp-idf)
target_compile_definitions(qpcpp PRIVATE "PRO_CPU_NUM=0" "APP_CPU_NUM=1")
target_compile_options(qpcpp PRIVATE "-include" "freertos/idf_additions.h")

target_link_libraries(qpcpp PUBLIC idf::freertos)
# --------------------------------------------------------------------------------------------------

# todo(miekicki): change to real checking a platform and choose a right port for board/plaform
set(ESP_32 TRUE)
if(ESP_32)
  set(EXTRA_COMPONENT_DIRS
      ${MAIN_DIR}
      ${CMAKE_SOURCE_DIR}/platforms/esp32/configuration/configuration
      ${CMAKE_SOURCE_DIR}/platforms/esp32/observability
      ${CMAKE_SOURCE_DIR}/platforms/esp32/connectivity/ble_provisioning
      ${CMAKE_SOURCE_DIR}/platforms/esp32/connectivity/wifi_station
      ${CMAKE_SOURCE_DIR}/platforms/esp32/cloud/https_client
      ${CMAKE_SOURCE_DIR}/platforms/esp32/security/secure_entropy
      ${CMAKE_SOURCE_DIR}/platforms/esp32/human_machine_interface/display)
  include($ENV{IDF_PATH}/tools/cmake/project.cmake)
  project(cesspool)

else()
  message(FATAL_ERROR "This project is intended to be built for ESP32 only. Please set ESP_32 to true.")
endif()

include(gcc_flags)

add_subdirectory(${CMAKE_SOURCE_DIR}/packages)
add_subdirectory(${CMAKE_SOURCE_DIR}/runtime)
