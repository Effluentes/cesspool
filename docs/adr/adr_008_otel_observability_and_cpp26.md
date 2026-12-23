# ADR-008: OpenTelemetry-Aligned Zero-Heap Observability, C++26 & Repo Tooling

- **Status:** Accepted
- **Date:** 2026-12-23
- **Context:** Runtime actors and ESP32 adapters logged via raw `std::printf`, `packages/observability` was commented out in CMake, and the legacy `Esp32Logger` used `std::string`, `std::mutex`, and `std::unordered_map`.
- **Decision:**
  1. Enable `packages/observability/logs` (header-only `INTERFACE` library `observability::logs`) and `platforms/esp32/observability` (`Esp32MonotonicClock` + `Esp32ConsoleSink`).
  2. Use OpenTelemetry Logs Data Model semantics (`SeverityNumber` 1/5/9/13/17/21, `TraceContext` W3C `traceId`/`spanId`/`flags`, `ModuleScope` `InstrumentationScope` registry in `Scopes.hh`, compile-time `Fmt<Args...>` with FNV-1a token hashing + local zero-heap `renderMessage`).
  3. Inject `observability::logs::LogEmitter` via constructors (no globals, no singletons); eliminate all `std::printf` from `runtime/`, `platforms/`, and normal startup paths in `main.cc` (keeping raw `std::fprintf(stderr, ...)` only inside `Q_onAssert` panic handler).
  4. Standardize all project CMake targets on **C++26** (`CXX_STANDARD 26`) and add `.clang-format`, `.clang-tidy`, and `CMakeGraphVizOptions.cmake`.
- **Consequences:** Zero heap allocations for logging, compile-time format validation and dead-code severity stripping (`OBS_MIN_SEVERITY`), full OTLP wire compatibility via tokenized records, and consistent formatting/linting/architecture graphs.
