include_guard(GLOBAL)
include(FetchContent)

FetchContent_Declare(
  Catch2
  GIT_REPOSITORY https://github.com/catchorg/Catch2.git
  GIT_TAG v3.7.1)
FetchContent_MakeAvailable(Catch2)
list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
include(Catch)

# Creates a Catch2 test program and registers every TEST_CASE in CTest.
#
#   cesspool_add_tests(<target>
#     LEVEL <ut|mt|sct>       CTest label, see ADR-014
#     SOURCES <file>...
#     LIBRARIES <library>...)
function(cesspool_add_tests target)
  cmake_parse_arguments(PARSE_ARGV 1 arg "" "LEVEL" "SOURCES;LIBRARIES")
  if(DEFINED arg_UNPARSED_ARGUMENTS)
    message(FATAL_ERROR "${target}: unexpected arguments: ${arg_UNPARSED_ARGUMENTS}")
  endif()
  if(NOT arg_LEVEL MATCHES "^(ut|mt|sct)$")
    message(FATAL_ERROR "${target}: LEVEL must be ut, mt or sct")
  endif()

  add_executable(${target} ${arg_SOURCES})
  target_link_libraries(${target} PRIVATE cesspool::warnings ${arg_LIBRARIES} Catch2::Catch2WithMain)
  catch_discover_tests(${target} PROPERTIES LABELS ${arg_LEVEL})
  set_property(GLOBAL APPEND PROPERTY CESSPOOL_TESTS_${arg_LEVEL} ${target})
endfunction()

# Creates "check" for all tests and "check_<level>" for each level. Call it after the last
# cesspool_add_tests().
function(cesspool_add_check_targets)
  set(run_tests ${CMAKE_CTEST_COMMAND} --test-dir "${CMAKE_BINARY_DIR}" --output-on-failure)
  set(all_programs)
  foreach(level IN ITEMS ut mt sct)
    get_property(programs GLOBAL PROPERTY CESSPOOL_TESTS_${level})
    list(APPEND all_programs ${programs})
    add_custom_target(
      check_${level}
      COMMAND ${run_tests} -L "^${level}$"
      DEPENDS ${programs}
      COMMENT "Running host tests: ${level}"
      USES_TERMINAL VERBATIM)
  endforeach()

  add_custom_target(
    check
    COMMAND ${run_tests}
    DEPENDS ${all_programs}
    COMMENT "Running all host tests"
    USES_TERMINAL VERBATIM)
endfunction()
