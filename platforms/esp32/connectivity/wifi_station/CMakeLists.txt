idf_component_register(
  SRCS src/WiFiStation.cc
  INCLUDE_DIRS
    include
    ${CMAKE_SOURCE_DIR}/packages/connectivity/wifi/include
    ${CMAKE_SOURCE_DIR}/packages/observability/logs/include
  REQUIRES esp_event esp_netif freertos
  PRIV_REQUIRES esp_timer esp_wifi)
