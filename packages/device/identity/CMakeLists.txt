# Who the device is: a public ID and the secret that proves its identity to a server.
cesspool_add_library(device::identity PUBLIC foundation::core security::entropy)

if(CESSPOOL_BUILD_TESTS)
  add_subdirectory(tests)
endif()
