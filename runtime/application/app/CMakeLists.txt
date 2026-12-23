cesspool_add_library(
  application::app
  SOURCES src/App.cc
  PUBLIC actors::system_ao application::system_orchestrator)
