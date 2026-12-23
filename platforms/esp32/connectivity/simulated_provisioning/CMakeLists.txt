# Without sources unless CESSPOOL_SIMULATOR is set, so device firmware cannot contain this code.
# REQUIRES must not depend on the option: ESP-IDF reads it before Kconfig is known.
if(CONFIG_CESSPOOL_SIMULATOR)
  set(sources src/SimulatedProvisioningTransport.cc)
  set(scope PUBLIC)
else()
  set(sources)
  set(scope INTERFACE)
endif()

idf_component_register(
  SRCS ${sources}
  INCLUDE_DIRS include
  REQUIRES esp_timer)
target_link_libraries(${COMPONENT_LIB} ${scope} connectivity::provisioning observability::logs)
