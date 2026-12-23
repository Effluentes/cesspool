add_subdirectory(cloud_sync_ao)
add_subdirectory(display_ao)
add_subdirectory(messaging)
add_subdirectory(provisioning_ao)
add_subdirectory(system_ao)
add_subdirectory(wifi_ao)

# Bench only, never part of the production firmware.
if(CESSPOOL_BUILD_TESTS OR CESSPOOL_NODE STREQUAL "master_lab")
  add_subdirectory(telemetry_ao)
endif()
