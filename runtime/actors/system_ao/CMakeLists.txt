cesspool_add_library(
  actors::system_ao
  SOURCES src/SystemAO.cc
  PUBLIC actors::common device::lifecycle security::entropy)

if(CESSPOOL_BUILD_TESTS)
  add_subdirectory(tests)
endif()
