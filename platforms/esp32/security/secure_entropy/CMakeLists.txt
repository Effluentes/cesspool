idf_component_register(
  SRCS src/SecureEntropy.cc
  INCLUDE_DIRS include
  PRIV_REQUIRES bootloader_support esp_hw_support mbedtls)
target_link_libraries(${COMPONENT_LIB} PUBLIC security::entropy)
