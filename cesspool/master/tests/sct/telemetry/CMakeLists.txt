cesspool_add_tests(
  TelemetryTests
  LEVEL sct
  SOURCES TelemetryTests.cc ../first_configuration/src/QpHostHooks.cc
  LIBRARIES application::telemetry_app monitoring::bench)
target_include_directories(TelemetryTests PRIVATE ../first_configuration/include)

add_executable(telemetry_queues EXCLUDE_FROM_ALL QueueComparison.cc ../first_configuration/src/QpHostHooks.cc)
target_link_libraries(telemetry_queues PRIVATE application::telemetry_app foundation::core cesspool::warnings)

if(TARGET master_linux)
  add_dependencies(TelemetryTests master_linux)
  add_test(NAME telemetry_golden_trace COMMAND master_linux --verify "${CMAKE_CURRENT_SOURCE_DIR}/incident.trace")
  add_test(NAME telemetry_incomplete_trace COMMAND master_linux --verify "${CMAKE_CURRENT_SOURCE_DIR}/incident.inputs")
  set_tests_properties(telemetry_golden_trace telemetry_incomplete_trace PROPERTIES LABELS sct)
  set_tests_properties(telemetry_incomplete_trace PROPERTIES WILL_FAIL TRUE)
endif()
