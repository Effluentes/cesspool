# Cesspool — Project Memory (Single Source of Truth)

> Read this file FIRST at the start of any session. Keep it concise, factual, and synced with `HEAD`.
> Last synced: `2026-12-23` (master and simulator build for ESP32-C3, `master_lab` and `slave` for ESP32, with ESP-IDF 6.3-dev; host tests 176/176; in QEMU the C3 firmware starts all five actors up to the radio, which QEMU lacks; nothing run on hardware or in Wokwi yet)

---

## 1. System Identity & Target Architecture
- **Domain:** IoT Cesspool Monitoring System (Master node on ESP32 + future Slave sensor nodes via CC1101 radio).
- **Language / Standard:** **C++26** (`-Werror -Wall -Wextra -Wpedantic -Weffc++ -Wconversion -Wsign-conversion -Wswitch-enum` via `cmake/CompilerWarnings.cmake`; `.clang-format`, `.clang-tidy`, `CMakeGraphVizOptions.cmake` at repo root).
- **Concurrency Model:** **QP/C++ Active Objects + HSM** (share-nothing, run-to-completion, zero mutexes in domain logic).
  - ESP-IDF: pinned to `v6.1.1` in `.devcontainer/` (newest stable 6.x; do not move to 7+). Green results so far come from 6.3-dev.
  - Pinned QP/C++ repo: `https://github.com/vChavezB/qpcpp.git` @ `435131fdb5ffe5cb383aa16b5cf596a1b462167a`.
  - Firmware port: `ports/esp-idf/qf_port.cpp` (FreeRTOS tasks).
  - Host test port: `tests/qp_port/DeterministicPort.cc` with the `ports/posix` headers (no threads, tests drive ticks and dispatching; ADR-014).
- **Architectural Style:** **Hexagonal (Ports & Adapters)** + **Static Composition Root** (`cesspool/master/src/main.cc`).
  - `packages/` = pure platform-agnostic domain models & port interfaces (NO ESP-IDF / FreeRTOS / u8g2 headers allowed).
  - `runtime/` = QP/C++ Active Objects, events, signals, orchestrator (depends ONLY on `packages/` + `qpcpp`).
  - `platforms/esp32/` = concrete ESP-IDF hardware adapters implementing `packages/` interfaces.
  - `cesspool/master/` = Composition Root wiring adapters, `RTC_NOINIT_ATTR` crash breadcrumbs, `SystemOrchestrator`, and `App`.

---

## 2. Hard Architectural Invariants (NEVER VIOLATE)
1. **Zero heap in steady state:** Events come from two static pools in `App` (`smallPoolSto_`: `32 × QEvt`, `mediumPoolSto_`: `16 × LargestEvt`). `Configuration` uses `FixedString<32>` / `FixedString<64>` (trivially copyable & destructible).
2. **No blocking calls inside Active Object RTC steps:** Use `QP::QTimeEvt`.
3. **No self-`POST` in `Q_ENTRY_SIG` of initial startup states:** Use a 1-tick `QTimeEvt` (`SystemAO::configLoadTimer_`).
4. **Single Source of Truth for Configuration:** ONLY `SystemAO` reads/writes `ConfigurationStore`. Other AOs publish `CONFIG_CHANGED_SIG` and react to `CONFIG_LOADED_SIG`.
5. **Persisted enum stability:** `Language`, `ScreensaverScreen`, `HomeScreen` are persisted as `uint8_t` in NVS — **append only before `count`, never reorder**.
6. **Strict dependency direction:** `cesspool/master` -> `runtime/application` -> `runtime/actors` -> `packages/*` <- `platforms/esp32/*`.
7. **English-only repository:** All source code, comments, identifiers, docs, ADRs, journal entries, and commit messages MUST be in English (device UI translations in `DisplayAO.cc` may include other languages like Polish).
8. **Type-safe QP signaling & units:** Use `bus::publish<Sig>` / `bus::post<Sig>` / `bus::subscribe<Sig>` (`EventBus.hh`), `toQpTicks(std::chrono::milliseconds)` (`TimeTicks.hh`), and `std::to_underlying(...)` instead of raw `Q_NEW` / `static_cast` / magic tick numbers.
9. **No unsolicited builds or test runs:** Do NOT run `idf.py`, `cmake`, `ctest`, `idf.py host_tests`, or compilers unless the user explicitly asks in the current turn (saves tokens; user runs builds locally).
10. **External callbacks use `bus::tryPost`:** radio and network events are dropped under overload, never asserted; receivers recover by timeout.
11. **Timers are limited to 65535 ms** (16-bit QP counters on ESP32); split longer waits, see `CloudSyncAO::armPollTimer`.
12. **Zero trust (ADR-012):** authenticate every request, HTTPS only, validate all external input, never log or display secrets, never use the device ID as proof of identity, one credential per server.
13. **R&D flags (ADR-015):** define them only in `rnd_flags.yaml`; never reuse IDs or numbers; never make security a flag.
14. **Layers (ADR-016):** checked by `tools/check_architecture.py`; logic without QP belongs in `packages/`, hardware access in `platforms/`.
15. **Shared code and names (ADR-017):** helpers without a domain go to `packages/foundation/core`; user preferences travel as one `configuration::settings::UserPreferences`; enumerators are `camelCase`.
16. **Module names (ADR-019):** `packages/<package>/<module>/` uses namespace `<package>::<module>`; name a module after its content.

---

## 3. Runtime Topology

### Active Object Priorities (`runtime/actors/messaging/include/runtime/actors/messaging/Priority.hh`)
| Prio | Enum | Actor | Queue | Stack | Status |
|---:|---|---|---:|---:|---|
| 0 | `reserved` | — | — | — | Reserved by QP |
| 1 | `display` | `DisplayAO` | 10 | 4096 B | Active (`operational` -> `interactive` \| `screensaver`) |
| 2 | `cloudSync` | `CloudSyncAO` | 8 | 4096 B | Wired to `EspHttpsClient` |
| 3 | `network` | `WiFiAO` | 8 | 4096 B | Wired to `WiFiStation` |
| 4 | `provisioning` | `ProvisioningAO` | 10 | 4096 B | Wired to `BleProvisioningTransport` |
| 5 | `system` | `SystemAO` | 10 | 4096 B | Active; single configuration writer, commits verified Wi-Fi credentials |

### System Tick & Timers (`1 tick = 1 ms` via `esp_timer` `"qp_tick"` in `QpHooks.cc`)
- `SystemAO`: `configLoadTimer_` (1 ms), `retryTimer_` (2000 ms in `faulted`, 200 ms in `rebooting`), `operationalStableTimer_` (10000 ms).
- `DisplayAO`: `transitionTimer_` (3000 ms in `postSplash`) (input arrives as `DISPLAY_INPUT_SIG`, no polling), `screensaverTimer_` (60000 ms).

### Hardware Pinout of the master, NodeMCU ESP-C3-32S-Kit (section `pins` of `rnd_flags.yaml`, fixed at build time; keep `diagram.json` in step)
- SH1106 128×64 OLED (I2C `0x3C`; `CESSPOOL_DISPLAY_SH1106`, off in the simulator): `SDA=GPIO8`, `SCL=GPIO2`
- EC11 rotary encoder: `CLK=GPIO6`, `DT=GPIO7`, `SW=GPIO10`
- Buttons (internal pull-up, 3-sample debounce): `CONFIRM=GPIO0` (same as the knob), `BACK=GPIO1`; there is no HOME button

### NVS Schema v6 (`platforms/esp32/configuration/.../ConfigurationStore.cc`)
- Namespace: `"config"`, single atomic key `"cfg_blob"`.
- Binary `PersistedConfigurationBlob`: `{magic=0x4353504C, schemaVersion=6, language, screensaverScreen, homeScreen, ssidLength, passwordLength, serverUrlLength, ssid[32], password[64], serverUrl[128], deviceCredential[32], crc32}`; v5 is migrated on read.

---

## 4. Active Focus & Remaining Open Items (See `docs/backlog/improvements.md`)
- **Host tests (`P0-1`):** Migrated to **Catch2 v3.7.1** (host project `tests/CMakeLists.txt`, run with `idf.py host_tests` or its `check` target; package tests live in `packages/*/*/tests`). 176/176 passed on 2026-12-23. Not yet run on hardware.
- **First configuration (`P2-2`, `P2-3`, `P2-7`, ADR-009/010/011/012):** actors, component test (SCT) and ESP32 adapters written. Next: build, run host tests, test on hardware (Wokwi has no Bluetooth: use `platforms/esp32/simulator/build_firmware.sh`, ADR-013; never flash that build), then a real backend.
- **Chips (ADR-021):** master and simulator use ESP32-C3; `master_lab` and `slave` stay on ESP32 (`-D IDF_TARGET=esp32`). The C3 has one core and no atomic instructions.
- **Build config:** required options are in `sdkconfig.defaults`; it does not override an existing `sdkconfig`. Flash is 4 MB (`partitions.csv`).
- **Embedded lab (ADR-018):** `master_lab` + `slave` use isolated bench UART; `master_linux` replays or polls over USB–UART. See `docs/lab/README.md`. Radio schema v1 approved, no RF or key provisioning enabled. NVS and cloud formats unchanged.
- **Other next stages:** target validation of opt-in actor TWDT (`P2-6`), signed bench OTA (`P2-1`), sensor soak (`P2-4`) and release evidence (`P2-9`).

---

## 5. File Map (Where Context Lives)
- `AGENTS.md` — Universal multi-agent entrypoint (< 40 lines).
- `.ai/MAP.md` — Compact 1-line-per-component file & symbol locator (read instead of running `Glob`).
- `docs/README.md` — Human-readable documentation index.
- `docs/architecture/01_overview_and_boot.md` .. `06_target_architecture_senior.md` — Modular architecture, HSM diagrams, NVS, and Staff/Principal target blueprint.
- `docs/backlog/improvements.md` — Prioritized technical backlog (P0–P3) with exact file/line references.
- `docs/adr/README.md` + `docs/adr/adr_NNN_<name>.md` — Individual Architectural Decision Records.
- `.ai/journal/README.md` + `.ai/journal/YYYY-MM-DD_<topic>.md` — Per-session chronological engineering journal.
