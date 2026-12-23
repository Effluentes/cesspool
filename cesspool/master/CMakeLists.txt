# Composition root of the master node: the only place that knows concrete platform types.
idf_component_register(
  SRCS src/main.cc src/QpHooks.cc
  PRIV_INCLUDE_DIRS include
  REQUIRES ble_provisioning
           configuration_store
           device
           display
           esp_timer
           freertos
           https_client
           input
           observability
           secure_entropy
           simulated_provisioning
           wifi_station)
target_link_libraries(
  ${COMPONENT_LIB}
  PRIVATE application::app
          application::system_orchestrator
          cloud::device_api
          device::identity
          observability::logs
          qpcpp)
if(CESSPOOL_ACTOR_WATCHDOG)
  target_sources(${COMPONENT_LIB} PRIVATE src/ActorWatchdog.cc)
endif()
# Only the QP/C++ library, linked later, refers to QpHooks.cc: without this the linker skips it.
target_link_options(${COMPONENT_LIB} INTERFACE "SHELL:-u Q_onAssert")
