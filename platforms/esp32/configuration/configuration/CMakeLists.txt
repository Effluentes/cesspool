idf_component_register(
  SRCS
    src/ConfigurationStore/ConfigurationStore.cc
  INCLUDE_DIRS include ${CMAKE_SOURCE_DIR}/packages/configuration/configuration/include
  PRIV_REQUIRES nvs_flash)
