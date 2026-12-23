# 2026-12-23 — Stage 1, Stage 2, Modern C++23 Guards & Catch2 v3 Migration

## Changes
1. **Zero-Heap Domain & Codec (`packages/configuration/configuration/`):**
   - Added `FixedString.hh` (`FixedString<Capacity>`, trivially copyable/destructible, zero heap).
   - Added `ConfigurationCodec.hh` (`constexpr` IEEE 802.3 CRC-32 with compile-time `static_assert`, `encode()`, `decode()` over `std::span<std::byte const>`).
   - Updated `Configuration.hh` (`FixedString<32>` / `FixedString<64>`, `isValid(...)`) and `ConfigWriter.hh` (`ConfigWriterError::INVALID_ARGUMENT`).
2. **Atomic NVS v5 Adapter (`platforms/esp32/configuration/.../ConfigurationStore.cc`):**
   - Delegated binary serialization/CRC32 to `configuration::codec`.
   - Replaced 4 keys + `std::vector` with single atomic `"cfg_blob"` key.
   - Removed permanent error caching in `initializeNvs()`.
3. **Modern C++23 Runtime Guards (`runtime/`):**
   - Added `runtime/actors/common/Events.hh`, `EventBus.hh` (compile-time `EventTraits<Signals>` + `bus::publish`/`post`/`subscribe` using `std::to_underlying`), and `TimeTicks.hh` (`consteval toQpTicks(std::chrono::milliseconds)`).
   - Upgraded `SystemOrchestrator.hh` with `ActiveObjectType` concept, configurable `QueueCapacity`/`StackSizeBytes` NTTPs, and `consteval arePrioritiesUnique<...>()`.
   - Upgraded `App.hh`/`App.cc` to two static QP pools (`smallPoolSto_` 32×`QEvt`, `mediumPoolSto_` 16×`LargestEvt`).
4. **HSM & Adapter Fixes:**
   - `DisplayAO`: locked `firstConfiguration` (**P0-2**), fixed `homeScreenSettings` `BACK` (**P0-3**), split `operational` into sibling `interactive` and `screensaver` (**P0-4**), respected `homeScreen_` on entry (**P1-4**), wired `Settings → Reset` (**P2-1**), deduplicated `HOME` transitions (`transitionToHomeScreen()`), subscribed `DISPLAY_SHOW_MENU_SIG`.
   - `SystemAO`: subscribed `SYSTEM_RESET_REQ_SIG`, switched to `bus::*` and `toQpTicks(...)`.
   - `WiFiAO`: switched `NET_LINK_UP/DOWN` to `bus::publish`.
   - `ProvisioningAO`: `<qpcpp.hpp>`, removed dead `testProvisioning` state.
   - `Display.cc`: deduplicated menu/centered message renderers.
   - `cesspool/master/src/main.cc`: added `RTC_NOINIT_ATTR CrashBreadcrumb` and `esp_reset_reason()` logging.
5. **Catch2 v3 Host Test Suite (`runtime/actors/system_ao/tests/`):**
   - Rewrote `SystemAOHostTests.cc` into 15 Catch2 v3 `TEST_CASE`s (including `ConfigurationCodec` round-trip/corruption tests).
   - Added standalone `CMakeLists.txt` (Catch2 v3.7.1 + `qpcpp` POSIX + CTest) and updated `run_host_tests.sh`.
6. **Zero-Heap `Display::init()` & End-to-End `Factory reset` (`P1-6`, `P2-1`):**
   - Added `DisplayError` + `Display::init() -> std::expected<void, DisplayError>` in `packages/human_machine_interface/display/`.
   - Removed `std::make_unique<Impl>()` and constructor `ESP_ERROR_CHECK` from `esp32::human_machine_interface::Display`; moved hardware state to static storage initialized in `Display::init()`, called by `SystemOrchestrator::orchestrate()` (returns `DisplayStartFailed` on error).
   - Added `FACTORY_RESET_REQ_SIG`, `ConfigWriter::eraseConfiguration()`, `ConfigurationStore::eraseConfiguration()`, `SystemAO` handler, `DisplayAO` Settings item 4, and Catch2 test (16 total `TEST_CASE`s).
7. **English-Only Repository Standardization:**
   - Translated all docs, ADRs, journal entries, and code comments to English (preserving `"Polski"` as a runtime UI translation entry in `DisplayAO.cc`).

## Verification
- Build and test execution skipped per user request (`bash runtime/actors/system_ao/tests/run_host_tests.sh` and `idf.py build` ready to run).

## Next Step
- Run `bash runtime/actors/system_ao/tests/run_host_tests.sh` and `idf.py build`, then proceed to Stage 3 (PCNT/ISR encoder, zero-heap `Display::init()`, TWDT, `observability`).
