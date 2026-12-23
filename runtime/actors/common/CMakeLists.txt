cesspool_add_library(
  actors::common
  PUBLIC cloud::configuration_sync
         configuration::configuration
         connectivity::provisioning
         connectivity::wifi
         human_machine_interface::input
         monitoring::level
         observability::logs
         qpcpp)

option(CESSPOOL_ACTOR_WATCHDOG "Supervise the active objects with the task watchdog" OFF)
if(CESSPOOL_ACTOR_WATCHDOG)
  if(NOT CESSPOOL_NODE STREQUAL "master")
    message(FATAL_ERROR "CESSPOOL_ACTOR_WATCHDOG needs the firmware of the master node")
  endif()
  # Queue sizes and the margin of external callbacks must agree, so everybody gets the definition.
  target_compile_definitions(actors_common INTERFACE CESSPOOL_ACTOR_WATCHDOG=1)
endif()
