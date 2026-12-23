idf_component_register(
  SRCS src/EspHttpsClient.cc
  INCLUDE_DIRS
    include
    ${CMAKE_SOURCE_DIR}/packages/cloud/configuration_sync/include
    ${CMAKE_SOURCE_DIR}/packages/configuration/configuration/include
    ${CMAKE_SOURCE_DIR}/packages/observability/logs/include
  REQUIRES freertos
  PRIV_REQUIRES esp_http_client mbedtls)
