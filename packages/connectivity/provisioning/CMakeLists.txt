cesspool_add_library(connectivity::provisioning PUBLIC configuration::configuration foundation::core security::entropy)

if(CESSPOOL_BUILD_TESTS)
  add_subdirectory(tests)
endif()
