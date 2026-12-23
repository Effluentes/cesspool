# Wired bench master: TelemetryAO alone, see docs/lab/README.md.
idf_component_register(
  SRCS src/main.cc ../master/src/QpHooks.cc
  REQUIRES bench_uart device esp_timer freertos observability)
target_link_libraries(
  ${COMPONENT_LIB} PRIVATE application::telemetry_app foundation::core monitoring::bench monitoring::level observability::logs
                           qpcpp)
# Only the QP/C++ library, linked later, refers to QpHooks.cc: without this the linker skips it.
target_link_options(${COMPONENT_LIB} INTERFACE "SHELL:-u Q_onAssert")
