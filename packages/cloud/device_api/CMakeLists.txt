# Protocol between the device and its server.
cesspool_add_library(
  cloud::device_api
  PUBLIC configuration::rnd_flags
         configuration::settings
         device::identity
         foundation::core)

if(CESSPOOL_BUILD_TESTS)
  add_subdirectory(tests)
endif()
