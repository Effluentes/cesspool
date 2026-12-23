idf_component_register(
  SRCS
    src/ConfigurationStore/ConfigurationStore.cc
  INCLUDE_DIRS
    include
    ${CMAKE_SOURCE_DIR}/packages/configuration/configuration/include
    ${CMAKE_SOURCE_DIR}/packages/observability/logs/include
  PRIV_REQUIRES nvs_flash)
