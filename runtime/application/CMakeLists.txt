add_subdirectory(app)
add_subdirectory(system_orchestrator)

# Bench only, never part of the production firmware.
if(CESSPOOL_BUILD_TESTS OR CESSPOOL_NODE STREQUAL "master_lab")
  add_subdirectory(telemetry_app)
endif()
