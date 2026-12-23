cesspool_add_library(
  actors::display_ao
  SOURCES src/DisplayAO.cc
  PUBLIC actors::messaging human_machine_interface::display human_machine_interface::input
  PRIVATE human_machine_interface::presentation)
