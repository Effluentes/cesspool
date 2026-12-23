cesspool_add_library(cloud::configuration_sync PUBLIC configuration::configuration configuration::rnd_flags foundation::core)

if(CESSPOOL_BUILD_TESTS)
  add_subdirectory(tests)
endif()
