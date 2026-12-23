# Technical Improvements Backlog

> Synced: `2026-12-23`.

## P0 — Critical Bugs & Regressions

- **[DONE] P0-1. Migrate `SystemAOHostTests.cc` to Catch2 v3 & fix `configLoadTimer_` ticks**
  - *Files:* `runtime/actors/system_ao/tests/SystemAOHostTests.cc`, `CMakeLists.txt`, `run_host_tests.sh`
  - *Done:* 17 Catch2 v3 `TEST_CASE`s covering all 10 original scenarios + `firstConfiguration` lock, `screensaver` + `CONFIG_LOADED_SIG`, `SYSTEM_RESET_REQ_SIG`, `FixedString`/`isValid`, and `ConfigurationCodec` round-trip/corruption. Host run: 17/17 passed (2026-12-23).
- **[DONE] P0-2.** Blocked `BACK`/`HOME` escape from `DisplayAO::firstConfiguration`.
- **[DONE] P0-3.** Fixed `BACK` in `DisplayAO::homeScreenSettings` (now returns to `settings`).
- **[DONE] P0-4.** Split `DisplayAO::operational` into sibling `interactive` and `screensaver` states so `CONFIG_LOADED_SIG` no longer overwrites the active screensaver.

## P1 — Reliability, Memory, NVS & Architecture

- **[DONE] P1-1.** Full enum validation via `configuration::isValid(...)` + `ConfigWriterError::INVALID_ARGUMENT`.
- **[DONE] P1-2.** Removed permanent failure caching in `initializeNvs()`.
- **[DONE] P1-3.** Zero-heap `FixedString<32>`/`FixedString<64>`, `constexpr` CRC32 `ConfigurationCodec`, atomic NVS v5 blob, two static QP pools, `EventBus`, `TimeTicks`, and compile-time priority uniqueness in `SystemOrchestrator`.
- **[DONE] P1-4.** `DisplayAO::interactive::Q_INIT_SIG` respects configured `homeScreen_`.
- **[OPEN] P1-5.** KY-040 rotary encoder 10 ms polling (`DisplayAO.cc`, `Display.cc`) → migrate to ESP32 PCNT / ISR event-driven `InputPort`.
- **[DONE] P1-6.** Removed `std::make_unique<Impl>()` heap allocation from `esp32::human_machine_interface::Display`; moved GPIO/I2C hardware init to explicit `Display::init() -> std::expected<void, DisplayError>` called by `SystemOrchestrator::orchestrate()`.

## P2 — Missing Product Features

- **[PARTIAL] P2-1.** `SETTINGS` menu actions: `Reset` (`SYSTEM_RESET_REQ_SIG`) and `Factory reset` (`FACTORY_RESET_REQ_SIG` + `eraseConfiguration()`) are wired (**DONE**); `Update` (OTA) remains pending.
- **[PARTIAL] P2-2.** First configuration: protocol, actors, sandbox and ESP32 NimBLE adapter written; hardware test and a UI trigger for reconfiguration pending.
- **[PARTIAL] P2-3.** `WiFiAO` and the ESP32 `WiFiStation` adapter written; hardware test pending.
- **[PARTIAL] P2-7.** `CloudSyncAO`, binary protocol, HTTPS adapter, user-selected server and per-server device credential (ADR-012) written; hardware test, a real backend and certificate expiry checks (needs SNTP) pending.
- **[OPEN] P2-8.** Flash encryption and secure boot (burns eFuses, needs an explicit decision) and periodic credential rotation.
- **[OPEN] P2-4.** Sensor acquisition and `master ↔ slave` radio communication (`cc1101`, `cesspool/slave/`).
- **[DONE] P2-5.** Enabled OpenTelemetry-aligned `observability::logs` + `Esp32ConsoleSink`, eliminated all `std::printf` calls outside `Q_onAssert`, upgraded all targets to **C++26**, and added `.clang-format`, `.clang-tidy`, and `CMakeGraphVizOptions.cmake`.
- **[PARTIAL] P2-6.** Added `RTC_NOINIT_ATTR` crash breadcrumbs in `main.cc` (**DONE**); ESP-IDF Task Watchdog (TWDT) + AO heartbeats remain pending.

## P3 — Cleanup & Legacy Docs

- **[DONE] P3-1.** Cleaned up `DisplayAO` (removed duplicate handler in `menu`, redundant render in `languageSettings`, subscribed `DISPLAY_SHOW_MENU_SIG`, moved `homeScreenSelection_` init to `Q_ENTRY_SIG`, deduplicated `HOME` transitions) and deduplicated `Display.cc`.
- **[DONE] P3-2.** Fixed `<qpcpp.hpp>` include and removed dead `testProvisioning` state in `ProvisioningAO`.
- **[DONE] P3-3.** Removed unused `logTag` and `post()` in `SystemOrchestrator`.
- **[PARTIAL] P3-4.** Root `README.md` rewritten (**DONE**); outdated paths in legacy `docs/QPCPP_REFACTORING*.md` remain.
