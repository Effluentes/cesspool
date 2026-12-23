# Decides what the screens say; how they are drawn is up to the display adapter.
cesspool_add_library(
  human_machine_interface::presentation
  SOURCES src/Menu.cc src/ScreenContent.cc
  PUBLIC configuration::configuration connectivity::provisioning human_machine_interface::display)

if(CESSPOOL_BUILD_TESTS)
  add_subdirectory(tests)
endif()
