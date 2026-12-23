idf_component_register(
  SRCS src/BenchUart.cc
  INCLUDE_DIRS include
  PRIV_REQUIRES board esp_driver_gpio esp_driver_uart)
