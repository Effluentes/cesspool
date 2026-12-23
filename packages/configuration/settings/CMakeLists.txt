cesspool_add_library(configuration::settings PUBLIC device::identity foundation::core)

if(CESSPOOL_BUILD_TESTS)
  add_subdirectory(tests)
endif()
