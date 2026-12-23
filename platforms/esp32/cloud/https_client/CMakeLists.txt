idf_component_register(
  SRCS src/EspHttpsClient.cc
  INCLUDE_DIRS include
  REQUIRES freertos
  PRIV_REQUIRES esp_http_client mbedtls)
target_link_libraries(${COMPONENT_LIB} PUBLIC cloud::device_api observability::logs)
