idf_component_register(
  SRCS src/Display.cc
  INCLUDE_DIRS include
  # u8g2 does not export the headers of its ESP32 port.
  PRIV_INCLUDE_DIRS "${CMAKE_SOURCE_DIR}/managed_components/nixy4__u8g2/src/port"
  REQUIRES u8g2 esp_driver_i2c
  PRIV_REQUIRES board esp_driver_gpio)
target_link_libraries(${COMPONENT_LIB} PUBLIC human_machine_interface::display)
