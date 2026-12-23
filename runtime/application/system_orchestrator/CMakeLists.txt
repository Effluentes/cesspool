cesspool_add_library(
  application::system_orchestrator
  SOURCES src/SystemOrchestrator.cc
  PUBLIC actors::cloud_sync_ao
         actors::messaging
         actors::display_ao
         actors::provisioning_ao
         actors::system_ao
         actors::wifi_ao
         device::restart
         human_machine_interface::input
         security::entropy)
