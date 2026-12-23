idf_component_register(
  SRCS src/Ultrasonic.cc
  INCLUDE_DIRS include
  PRIV_REQUIRES esp_driver_gpio esp_rom esp_timer)
