# Small building blocks without a domain of their own. Nothing else belongs here.
cesspool_add_library(foundation::core)

if(CESSPOOL_BUILD_TESTS)
  add_subdirectory(tests)
endif()
