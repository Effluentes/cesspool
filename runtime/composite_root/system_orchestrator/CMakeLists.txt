cesspool_add_library(
  composite_root::system_orchestrator
  SOURCES src/SystemOrchestrator.cc
  PUBLIC actors::cloud_sync_ao
         actors::common
         actors::display_ao
         actors::provisioning_ao
         actors::system_ao
         actors::wifi_ao
         device::lifecycle
         human_machine_interface::input
         security::entropy)
