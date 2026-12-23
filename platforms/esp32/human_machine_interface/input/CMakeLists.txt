idf_component_register(
  SRCS src/EncoderAndButtons.cc
  INCLUDE_DIRS include
  REQUIRES board esp_driver_gpio esp_timer)
target_link_libraries(${COMPONENT_LIB} PUBLIC human_machine_interface::input)
