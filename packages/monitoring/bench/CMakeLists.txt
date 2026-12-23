# Text lines of the wired test bench; not a radio or storage format.
cesspool_add_library(monitoring::bench PUBLIC monitoring::level)

if(CESSPOOL_BUILD_TESTS)
  add_subdirectory(tests)
endif()
