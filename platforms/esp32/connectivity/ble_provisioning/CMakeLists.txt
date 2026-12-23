idf_component_register(
  SRCS src/BleProvisioningTransport.cc
  INCLUDE_DIRS include
  REQUIRES freertos
  PRIV_REQUIRES bt)
target_link_libraries(${COMPONENT_LIB} PUBLIC connectivity::provisioning observability::logs)
