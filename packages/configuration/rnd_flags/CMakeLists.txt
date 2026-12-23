include("${CESSPOOL_ROOT_DIR}/cmake/GeneratedHeader.cmake")

cesspool_add_library(configuration::rnd_flags)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
cesspool_generate_header(configuration_rnd_flags generate_rnd_flags.py configuration/rnd_flags/RndFlags.hh
                         "${Python3_EXECUTABLE}")

if(CESSPOOL_BUILD_TESTS)
  add_subdirectory(tests)
endif()
