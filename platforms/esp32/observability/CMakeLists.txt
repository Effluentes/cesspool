idf_component_register(
  SRCS src/ConsoleSink.cc src/MonotonicClock.cc
  INCLUDE_DIRS include
  REQUIRES esp_timer freertos log)
target_link_libraries(${COMPONENT_LIB} PUBLIC observability::logs)
