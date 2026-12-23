idf_component_register(
  SRCS src/BenchUart.cc
  INCLUDE_DIRS include
  PRIV_REQUIRES esp_driver_uart)
target_link_libraries(${COMPONENT_LIB} PRIVATE foundation::core)
