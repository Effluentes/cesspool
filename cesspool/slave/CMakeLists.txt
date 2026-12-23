# Standalone wired bench node; no QP actors or production provisioning.
idf_component_register(
  SRCS src/main.cc
  PRIV_REQUIRES bench_uart esp_hw_support freertos ultrasonic)
target_link_libraries(${COMPONENT_LIB} PRIVATE foundation::core)
