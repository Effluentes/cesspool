idf_component_register(
  SRCS src/WiFiStation.cc
  INCLUDE_DIRS include
  REQUIRES esp_event esp_netif freertos
  PRIV_REQUIRES esp_timer esp_wifi)
target_link_libraries(${COMPONENT_LIB} PUBLIC connectivity::wifi observability::logs)
