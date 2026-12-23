cesspool_add_library(
  composite_root::app
  SOURCES src/App.cc
  PUBLIC actors::system_ao composite_root::system_orchestrator)
