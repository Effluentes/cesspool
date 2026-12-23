# 2026-12-23 — OpenTelemetry Observability Integration, C++26 Upgrade & Repo Tooling

## Changes
1. **Enabled & Refined OpenTelemetry Logging (`packages/observability/logs/`, `platforms/esp32/observability/`):**
   - Wired `packages/observability/CMakeLists.txt`, `logs/CMakeLists.txt`, `logs/src/CMakeLists.txt` (`observability::logs`), enabled `observability` in `packages/CMakeLists.txt`, root `CMakeLists.txt`, `cesspool/master/CMakeLists.txt`, and `runtime/actors/common/CMakeLists.txt`.
   - Translated all observability headers to English, added `Scopes.hh` (`InstrumentationScope` registry), extended `LogRecord` with static `format` + `scopeName` pointers (`sizeof <= 96 B`, trivially copyable) and zero-heap `renderMessage()`.
   - Replaced legacy heap/mutex `Esp32Logger` and deleted stale `interface/Logger.hh`; implemented zero-heap `Esp32MonotonicClock` + `Esp32ConsoleSink` (`ESP_LOG*`).
   - Replaced all `std::printf` calls across `SystemAO`, `DisplayAO`, `ProvisioningAO`, `App`, `ConfigurationStore`, and `main.cc` with constructor-injected `observability::logs::Logger` (keeping `std::fprintf(stderr, ...)` only in `Q_onAssert` panic path).
2. **Upgraded All Project Targets to C++26:**
   - Updated `CXX_STANDARD` to `26` across `packages/`, `runtime/`, and `SystemAOHostTests`; removed stale `platforms/esp32/.../controls/include` path from `system_orchestrator/src/CMakeLists.txt`.
3. **Added Repository Tooling Configs:**
   - `.clang-format` (C++26, Allman braces, 4-space indent, 110 cols)
   - `.clang-tidy` (strict embedded checks tailored for QP/C++ & C++26)
   - `CMakeGraphVizOptions.cmake` (architecture dependency graph filtering out ESP-IDF internals)
4. **Multi-Agent Token Optimization Layer:**
   - Added universal `AGENTS.md` (< 40 lines) and compact `.ai/MAP.md` (< 55 lines) to eliminate exploratory `Glob`/`Grep` round-trips across Cursor, Codex, Copilot, and Claude agents.
   - Split Cursor rules into minimal always-on `.cursor/rules/project-memory.mdc` plus lazy glob-scoped rules (`qp-actors.mdc`, `esp32-adapters.mdc`, `config-domain.mdc`).
   - Shortened skill descriptions and set `disable-model-invocation: true` on both skills to minimize per-turn system prompt overhead.
5. **Tests:**
   - Added Catch2 `TEST_CASE` for OpenTelemetry `RingSink`, `Logger`, `TraceContext`, `SeverityNumber`, `renderMessage`, and drop tracking (17 total `TEST_CASE`s).

## Verification
- Build and test execution skipped per prior instruction (`bash runtime/actors/system_ao/tests/run_host_tests.sh` and `idf.py build` ready).

## Next Step
- Run Catch2 host tests and ESP-IDF build, then continue with PCNT/ISR encoder (`P1-5`), Wi-Fi adapter (`P2-3`), or BLE provisioning (`P2-2`).
