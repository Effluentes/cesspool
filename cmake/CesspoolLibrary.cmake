include_guard(GLOBAL)

# Creates a library <package>_<module> with the alias <package>::<module>.
#
#   cesspool_add_library(<package>::<module>
#     [SOURCES <file>...]     header-only when omitted
#     [PUBLIC <library>...]   used in the headers of this library
#     [PRIVATE <library>...]) used only in its sources
#
# Public headers live in include/ next to the calling CMakeLists.txt.
function(cesspool_add_library name)
  cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "SOURCES;PUBLIC;PRIVATE")
  if(DEFINED arg_UNPARSED_ARGUMENTS)
    message(FATAL_ERROR "${name}: unexpected arguments: ${arg_UNPARSED_ARGUMENTS}")
  endif()
  if(NOT name MATCHES "^[a-z0-9_]+::[a-z0-9_]+$")
    message(FATAL_ERROR "Library name must look like package::module, got: ${name}")
  endif()
  string(REPLACE "::" "_" target "${name}")

  if(arg_SOURCES)
    set(scope PUBLIC)
    add_library(${target} STATIC ${arg_SOURCES})
    set_target_properties(${target} PROPERTIES CXX_STANDARD 26 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
    target_link_libraries(${target} PRIVATE cesspool::warnings ${arg_PRIVATE})
  else()
    if(arg_PRIVATE)
      message(FATAL_ERROR "${name}: a header-only library cannot have PRIVATE dependencies")
    endif()
    set(scope INTERFACE)
    add_library(${target} INTERFACE)
  endif()
  add_library(${name} ALIAS ${target})

  target_compile_features(${target} ${scope} cxx_std_26)
  target_include_directories(${target} ${scope} "${CMAKE_CURRENT_SOURCE_DIR}/include")
  target_link_libraries(${target} ${scope} ${arg_PUBLIC})
endfunction()
