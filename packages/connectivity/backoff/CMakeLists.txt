cesspool_add_library(connectivity::backoff)

if(CESSPOOL_BUILD_TESTS)
  add_subdirectory(tests)
endif()
