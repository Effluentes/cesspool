idf_component_register(
  SRCS src/ConfigurationStore.cc
  INCLUDE_DIRS include
  PRIV_REQUIRES nvs_flash)
target_link_libraries(${COMPONENT_LIB} PUBLIC configuration::settings observability::logs)
