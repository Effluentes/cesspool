idf_component_register(
  SRCS src/CrashRecord.cc src/HardwareAddress.cc src/SystemRestart.cc
  INCLUDE_DIRS include
  PRIV_REQUIRES app_update esp_http_client esp_hw_support esp_system freertos mbedtls)
target_link_libraries(${COMPONENT_LIB} PUBLIC device::lifecycle observability::logs)

# IDF 6.1.1 uses ROLLBACK_ENABLE. Newer 6.x also has a pre-app_main auto-confirm mode.
set(boot_health_enabled FALSE)
if((CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE OR CONFIG_BOOTLOADER_APP_ROLLBACK_CONFIRM_BY_APP)
   AND NOT CONFIG_BOOTLOADER_APP_ROLLBACK_CONFIRM_ON_STARTUP
   AND NOT CONFIG_CESSPOOL_SIMULATOR AND CESSPOOL_NODE STREQUAL "master")
  if(CONFIG_BOOTLOADER_APP_ANTI_ROLLBACK)
    message(FATAL_ERROR "OTA confirmation may update eFuses with anti-rollback; unsupported on this bench")
  endif()
  target_sources(${COMPONENT_LIB} PRIVATE src/BootHealth.cc)
  target_compile_definitions(${COMPONENT_LIB} PUBLIC CESSPOOL_BOOT_HEALTH=1)
  set(boot_health_enabled TRUE)
endif()

option(CESSPOOL_BENCH_OTA "Enable the physical bench-only OTA trigger" OFF)
if(CESSPOOL_BENCH_OTA)
  if(NOT boot_health_enabled OR NOT CONFIG_SECURE_SIGNED_ON_UPDATE_NO_SECURE_BOOT
     OR NOT CONFIG_SECURE_SIGNED_ON_UPDATE OR CONFIG_SECURE_BOOT OR CONFIG_SECURE_FLASH_ENC_ENABLED
     OR NOT CONFIG_ESP_HTTP_CLIENT_ENABLE_HTTPS OR NOT CONFIG_MBEDTLS_CERTIFICATE_BUNDLE
     OR CONFIG_ESP_TLS_INSECURE OR CONFIG_ESP_TLS_SKIP_SERVER_CERT_VERIFY)
    message(FATAL_ERROR "Bench OTA needs manual rollback, signed updates and verified HTTPS; see docs/lab/ota.md")
  endif()
  if(NOT "${CESSPOOL_BENCH_OTA_URL}" MATCHES "^https://[A-Za-z0-9][A-Za-z0-9.-]*/[A-Za-z0-9_./-]+$")
    message(FATAL_ERROR "Use a public https://host/path with no userinfo, query, port or fragment")
  endif()
  string(LENGTH "${CESSPOOL_BENCH_OTA_SHA256}" digest_length)
  if(NOT digest_length EQUAL 64 OR NOT "${CESSPOOL_BENCH_OTA_SHA256}" MATCHES "^[0-9A-Fa-f]+$")
    message(FATAL_ERROR "Pin the exact signed app binary with CESSPOOL_BENCH_OTA_SHA256")
  endif()
  string(REGEX REPLACE "(..)" "0x\\1," digest_bytes "${CESSPOOL_BENCH_OTA_SHA256}")
  target_sources(${COMPONENT_LIB} PRIVATE src/BenchOta.cc)
  target_compile_definitions(
    ${COMPONENT_LIB}
    PUBLIC CESSPOOL_BENCH_OTA=1
    PRIVATE "CESSPOOL_OTA_URL=\"${CESSPOOL_BENCH_OTA_URL}\"" "CESSPOOL_OTA_DIGEST=${digest_bytes}")
endif()
