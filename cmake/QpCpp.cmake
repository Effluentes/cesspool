include_guard(GLOBAL)
include(FetchContent)

# The only place that pins QP/C++. The repository has no CMake project of its own.
FetchContent_Declare(
  qpcpp
  GIT_REPOSITORY https://github.com/vChavezB/qpcpp.git
  GIT_TAG 435131fdb5ffe5cb383aa16b5cf596a1b462167a)

# Creates the target qpcpp from the framework and one port.
#
#   cesspool_add_qpcpp(
#     PORT_SOURCE <file>            absolute, or relative to the QP/C++ sources
#     PORT_INCLUDE_DIR <directory>) relative to the QP/C++ sources
function(cesspool_add_qpcpp)
  cmake_parse_arguments(PARSE_ARGV 0 arg "" "PORT_SOURCE;PORT_INCLUDE_DIR" "")
  if(NOT arg_PORT_SOURCE OR NOT arg_PORT_INCLUDE_DIR)
    message(FATAL_ERROR "cesspool_add_qpcpp needs PORT_SOURCE and PORT_INCLUDE_DIR")
  endif()

  FetchContent_MakeAvailable(qpcpp)
  cmake_path(ABSOLUTE_PATH arg_PORT_SOURCE BASE_DIRECTORY "${qpcpp_SOURCE_DIR}")

  set(framework
      qep_hsm
      qep_msm
      qf_act
      qf_actq
      qf_defer
      qf_dyn
      qf_mem
      qf_ps
      qf_qact
      qf_qeq
      qf_qmact
      qf_time)
  list(TRANSFORM framework PREPEND "${qpcpp_SOURCE_DIR}/src/qf/")
  list(TRANSFORM framework APPEND ".cpp")

  add_library(qpcpp STATIC ${framework} "${arg_PORT_SOURCE}")
  # SYSTEM: warnings in QP/C++ headers are not ours to fix.
  target_include_directories(
    qpcpp SYSTEM PUBLIC "${qpcpp_SOURCE_DIR}/include" "${qpcpp_SOURCE_DIR}/src"
                        "${qpcpp_SOURCE_DIR}/${arg_PORT_INCLUDE_DIR}")
endfunction()
