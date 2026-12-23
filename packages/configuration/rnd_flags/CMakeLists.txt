cesspool_add_library(configuration::rnd_flags)

# RndFlags.hh is generated while configuring; editing rnd_flags.yaml configures the build again.
set(definition "${CESSPOOL_ROOT_DIR}/rnd_flags.yaml")
set(generator "${CESSPOOL_ROOT_DIR}/tools/generate_rnd_flags.py")
set(generated_include_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")

find_package(Python3 REQUIRED COMPONENTS Interpreter)
execute_process(
  COMMAND "${Python3_EXECUTABLE}" "${generator}" "${definition}"
          "${generated_include_dir}/configuration/rnd_flags/RndFlags.hh"
  RESULT_VARIABLE result
  ERROR_VARIABLE error)
if(NOT result EQUAL 0)
  message(FATAL_ERROR "R&D flags were not generated: ${error}")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${definition}" "${generator}")
target_include_directories(configuration_rnd_flags INTERFACE "${generated_include_dir}")

if(CESSPOOL_BUILD_TESTS)
  add_subdirectory(tests)
endif()
