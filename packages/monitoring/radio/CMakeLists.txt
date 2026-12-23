# Payloads exchanged with the sensor node. The radio itself is an adapter in platforms/.
cesspool_add_library(monitoring::radio PUBLIC monitoring::level security::entropy)

if(CESSPOOL_BUILD_TESTS)
  add_subdirectory(tests)
endif()
