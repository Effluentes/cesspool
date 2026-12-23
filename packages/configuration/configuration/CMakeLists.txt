cesspool_add_library(configuration::configuration PUBLIC foundation::core security::entropy)

if(CESSPOOL_BUILD_TESTS)
  add_subdirectory(tests)
endif()
