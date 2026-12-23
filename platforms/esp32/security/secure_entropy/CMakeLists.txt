idf_component_register(
  SRCS src/SecureEntropy.cc
  INCLUDE_DIRS
    include
    ${CMAKE_SOURCE_DIR}/packages/configuration/configuration/include
    ${CMAKE_SOURCE_DIR}/packages/connectivity/provisioning/include
  PRIV_REQUIRES bootloader_support esp_hw_support mbedtls)
