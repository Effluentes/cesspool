cesspool_add_library(observability::logs)

if(CESSPOOL_BUILD_TESTS)
  add_subdirectory(tests)
endif()
