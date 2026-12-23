message(STATUS "ESP component: ${COMPONENT_NAME}")
set(SOURCE
    ./src/main.cc
)

idf_component_register(
  SRCS ${SOURCE}
  REQUIRES freertos
           esp_timer
           display
           configuration
           observability
           ble_provisioning
           wifi_station
           https_client
           secure_entropy)

add_dependencies(${COMPONENT_LIB} composite_root::app composite_root::system_orchestrator actors::system_ao qpcpp)
target_link_libraries(${COMPONENT_LIB} PRIVATE composite_root::app composite_root::system_orchestrator
                                               actors::system_ao qpcpp)
