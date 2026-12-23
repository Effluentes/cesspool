idf_component_register(
  SRCS src/RadioAuthenticator.cc
  INCLUDE_DIRS include
  REQUIRES mbedtls)
target_link_libraries(${COMPONENT_LIB} PUBLIC monitoring::radio)
