# Technical Improvements Backlog

> Synced: `2026-12-23`.

## P0 — Critical Bugs & Regressions

- **[DONE] P0-1. Migrate `SystemAOHostTests.cc` to Catch2 v3 & fix `configLoadTimer_` ticks**
  - *Files:* `runtime/actors/system_ao/tests/SystemAOHostTests.cc`, `tests/CMakeLists.txt`
  - *Done:* 17 Catch2 v3 `TEST_CASE`s covering all 10 original scenarios + `firstConfiguration` lock, `screensaver` + `CONFIG_LOADED_SIG`, `SYSTEM_RESET_REQ_SIG`, `FixedString`/`isValid`, and `ConfigurationCodec` round-trip/corruption. Host run: 17/17 passed (2026-12-23).
- **[DONE] P0-2.** Blocked `BACK`/`HOME` escape from `DisplayAO::firstConfiguration`.
- **[DONE] P0-3.** Fixed `BACK` in `DisplayAO::homeScreenSettings` (now returns to `settings`).
- **[DONE] P0-4.** Split `DisplayAO::operational` into sibling `interactive` and `screensaver` states so `CONFIG_LOADED_SIG` no longer overwrites the active screensaver.

## P1 — Reliability, Memory, NVS & Architecture

- **[DONE] P1-1.** Full enum validation via `configuration::settings::isValid(...)` + `ConfigWriterError::invalidArgument`.
- **[DONE] P1-2.** Removed permanent failure caching in `initializeNvs()`.
- **[DONE] P1-3.** Zero-heap `FixedString<32>`/`FixedString<64>`, `constexpr` CRC32 `ConfigurationCodec`, atomic NVS v5 blob, two static QP pools, `EventBus`, `TimeTicks`, and compile-time priority uniqueness in `SystemOrchestrator`.
- **[DONE] P1-4.** `DisplayAO::interactive::Q_INIT_SIG` respects configured `homeScreen_`.
- **[DONE] P1-5.** Separate event-driven `InputDevice`; KY-040 decoded in a GPIO interrupt (ADR-016). Hardware test pending.
- **[DONE] P1-6.** Removed `std::make_unique<Impl>()` heap allocation from `esp32::human_machine_interface::Display`; moved GPIO/I2C hardware init to explicit `Display::init() -> std::expected<void, DisplayError>` called by `SystemOrchestrator::orchestrate()`.

## P2 — Missing Product Features

- **[PARTIAL] P2-1.** Reset and factory reset are wired. [Signed OTA bench](../lab/ota.md) and local startup checks written; hardware rollback exercise and production `Update` menu integration pending.
- **[PARTIAL] P2-2.** First configuration: protocol, actors, component test and ESP32 NimBLE adapter written; hardware test and a UI trigger for reconfiguration pending.
- **[PARTIAL] P2-3.** `WiFiAO` and the ESP32 `WiFiStation` adapter written; hardware test pending.
- **[PARTIAL] P2-7.** `CloudSyncAO`, binary protocol, HTTPS adapter, user-selected server and per-server device credential (ADR-012) written; hardware test, a real backend and certificate expiry checks (needs SNTP) pending.
- **[OPEN] P2-8.** Flash encryption and secure boot (burns eFuses, needs an explicit decision) and periodic credential rotation.
- **[OPEN] P2-10.** Find pins for the CC1101 on the ESP32-C3 master, which has none left (ADR-021).
- **[PARTIAL] P2-4.** [Wired telemetry lab](../lab/README.md): isolated ESP32 master and slave, optional ultrasonic input, Linux master and replay. Radio v1 codec and PSA adapter written (ADR-018). Pending: hardware selection, pair-key provisioning, CC1101 driver and RF validation, 24-hour measurements, production integration.
- **[DONE] P2-5.** Enabled OpenTelemetry-aligned `observability::logs` + `Esp32ConsoleSink`, eliminated all `std::printf` calls outside `Q_onAssert`, upgraded all targets to **C++26**, and added `.clang-format`, `.clang-tidy`, and `CMakeGraphVizOptions.cmake`.
- **[PARTIAL] P2-6.** Crash breadcrumbs and opt-in [TWDT actor probes](../lab/watchdog.md) written; idle, stall and reboot hardware checks pending.
- **[OPEN] P2-9.** Collect first [release evidence](../lab/release.md), establish target memory and latency baselines and exercise incident response. Optional follow-ups after measurements: Zephyr/STM32 master, Rust decoder, TinyML and ML-DSA provider comparisons.

## P3 — Cleanup & Legacy Docs

- **[DONE] P3-1.** Cleaned up `DisplayAO` (removed duplicate handler in `menu`, redundant render in `languageSettings`, subscribed `DISPLAY_SHOW_MENU_SIG`, moved `homeScreenSelection_` init to `Q_ENTRY_SIG`, deduplicated `HOME` transitions) and deduplicated `Display.cc`.
- **[DONE] P3-2.** Fixed `<qpcpp.hpp>` include and removed dead `testProvisioning` state in `ProvisioningAO`.
- **[DONE] P3-3.** Removed unused `logTag` and `post()` in `SystemOrchestrator`.
- **[DONE] P3-5.** Split mixed responsibilities, removed unused code, unified naming and includes (ADR-017).
- **[OPEN] P3-6.** `SECURITY` is still the GitHub template; it needs real versions and a contact address.
- **[OPEN] P3-7.** `runtime/` and QP/C++ are compiled for the ESP32 without an optimization flag; decide on `-Og` or `-Os`.
- **[PARTIAL] P3-4.** Root `README.md` rewritten (**DONE**); outdated paths in legacy `docs/QPCPP_REFACTORING*.md` remain.
