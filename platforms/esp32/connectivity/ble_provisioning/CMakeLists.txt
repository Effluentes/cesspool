idf_component_register(
  SRCS src/BleProvisioningTransport.cc
  INCLUDE_DIRS
    include
    ${CMAKE_SOURCE_DIR}/packages/configuration/configuration/include
    ${CMAKE_SOURCE_DIR}/packages/connectivity/provisioning/include
    ${CMAKE_SOURCE_DIR}/packages/observability/logs/include
  REQUIRES freertos
  PRIV_REQUIRES bt)
