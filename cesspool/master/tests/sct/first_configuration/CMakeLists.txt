# Component test of the master firmware, see ADR-014.

# The production composition root in a virtual environment. The QP callbacks are compiled into each
# program: only QP refers to them, so the linker would skip them in a static library.
add_library(first_configuration_world INTERFACE)
target_sources(first_configuration_world INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/src/QpHostHooks.cc")
target_include_directories(first_configuration_world INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(first_configuration_world INTERFACE composite_root::app)

cesspool_add_tests(
  FirstConfigurationTests
  LEVEL sct
  SOURCES tests/FirstConfigurationTests.cc
  LIBRARIES first_configuration_world)

# Prints the timeline of one scenario.
add_executable(first_configuration_scenarios src/main.cc)
target_link_libraries(first_configuration_scenarios PRIVATE cesspool::warnings first_configuration_world)
