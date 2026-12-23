# Cesspool — Project Memory (Single Source of Truth)

> Read this file FIRST at the start of any session. Keep it concise, factual, and synced with `HEAD`.
> Last synced: `2026-12-23` (first configuration stage 2 builds with `idf.py`; user-selected server and zero-trust identity added afterwards, NOT built; host tests and sandbox not run yet)

---

## 1. System Identity & Target Architecture
- **Domain:** IoT Cesspool Monitoring System (Master node on ESP32 + future Slave sensor nodes via CC1101 radio).
- **Language / Standard:** **C++26** (`-Werror -Wall -Wextra -Wpedantic -Weffc++ -Wconversion -Wsign-conversion -Wswitch-enum` via `cmake/gcc_flags.cmake`; `.clang-format`, `.clang-tidy`, `CMakeGraphVizOptions.cmake` at repo root).
- **Concurrency Model:** **QP/C++ Active Objects + HSM** (share-nothing, run-to-completion, zero mutexes in domain logic).
  - ESP-IDF: pinned to `v6.1.1` in `.devcontainer/` (newest stable 6.x; do not move to 7+). Green results so far come from 6.3-dev.
  - Pinned QP/C++ repo: `https://github.com/vChavezB/qpcpp.git` @ `435131fdb5ffe5cb383aa16b5cf596a1b462167a`.
  - Firmware port: `ports/esp-idf/qf_port.cpp` (FreeRTOS tasks).
  - Host test port: `ports/posix/qf_port.cpp` (deterministic tick-driven harness).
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
6. **Strict dependency direction:** `cesspool/master` -> `runtime/composite_root` -> `runtime/actors` -> `packages/*` <- `platforms/esp32/*`.
7. **English-only repository:** All source code, comments, identifiers, docs, ADRs, journal entries, and commit messages MUST be in English (device UI translations in `DisplayAO.cc` may include other languages like Polish).
8. **Type-safe QP signaling & units:** Use `bus::publish<Sig>` / `bus::post<Sig>` / `bus::subscribe<Sig>` (`EventBus.hh`), `toQpTicks(std::chrono::milliseconds)` (`TimeTicks.hh`), and `std::to_underlying(...)` instead of raw `Q_NEW` / `static_cast` / magic tick numbers.
9. **No unsolicited builds or test runs:** Do NOT run `idf.py`, `cmake`, `ctest`, `run_host_tests.sh`, or compilers unless the user explicitly asks in the current turn (saves tokens; user runs builds locally).
10. **External callbacks use `bus::tryPost`:** radio and network events are dropped under overload, never asserted; receivers recover by timeout.
11. **Timers are limited to 65535 ms** (16-bit QP counters on ESP32); split longer waits, see `CloudSyncAO::armPollTimer`.
12. **Zero trust (ADR-012):** authenticate every request, HTTPS only, validate all external input, never log or display secrets, never use the device ID as proof of identity, one credential per server.

---

## 3. Runtime Topology

### Active Object Priorities (`runtime/actors/common/include/runtime/actors/common/Priority.hh`)
| Prio | Enum | Actor | Queue | Stack | Status |
|---:|---|---|---:|---:|---|
| 0 | `RESERVE_PRIORITY` | — | — | — | Reserved by QP |
| 1 | `DISPLAY_AO_PRIORITY` | `DisplayAO` | 10 | 4096 B | Active (`operational` -> `interactive` \| `screensaver`) |
| 2 | `CLOUD_SYNC_AO_PRIORITY` | `CloudSyncAO` | 8 | 4096 B | Wired to `EspHttpsClient` |
| 3 | `NETWORK_AO_PRIORITY` | `WiFiAO` | 8 | 4096 B | Wired to `WiFiStation` |
| 4 | `PROVISIONING_AO_PRIORITY` | `ProvisioningAO` | 10 | 4096 B | Wired to `BleProvisioningTransport` |
| 5 | `SYSTEM_AO_PRIORITY` | `SystemAO` | 10 | 4096 B | Active; single configuration writer, commits verified Wi-Fi credentials |

### System Tick & Timers (`1 tick = 1 ms` via `esp_timer` `"qp_tick"` in `main.cc`)
- `SystemAO`: `configLoadTimer_` (1 ms), `retryTimer_` (2000 ms in `faulted`, 200 ms in `rebooting`), `operationalStableTimer_` (10000 ms).
- `DisplayAO`: `transitionTimer_` (3000 ms in `postSplash`), `inputTimer_` (10 ms poll), `screensaverTimer_` (60000 ms).

### Hardware Pinout (ESP32 DevKitC v4, `diagram.json` / `Display.cc`)
- SSD1306 128×64 OLED (I2C `0x3C`): `SDA=GPIO21`, `SCL=GPIO22`
- KY-040 Rotary Encoder: `CLK=GPIO16`, `DT=GPIO17`, `SW=GPIO18`
- Buttons (internal pull-up, 3-sample debounce): `HOME=GPIO26`, `BACK=GPIO27`

### NVS Schema v6 (`platforms/esp32/configuration/.../ConfigurationStore.cc`)
- Namespace: `"config"`, single atomic key `"cfg_blob"`.
- Binary `PersistedConfigurationBlob`: `{magic=0x4353504C, schemaVersion=6, language, screensaverScreen, homeScreen, ssidLength, passwordLength, serverUrlLength, ssid[32], password[64], serverUrl[128], deviceCredential[32], crc32}`; v5 is migrated on read.

---

## 4. Active Focus & Remaining Open Items (See `docs/backlog/improvements.md`)
- **Host tests (`P0-1`):** Migrated to **Catch2 v3.7.1** (`runtime/actors/system_ao/tests/CMakeLists.txt` + `run_host_tests.sh`, 17 `TEST_CASE`s including `ConfigurationCodec` and OpenTelemetry `RingSink`); 17/17 passing on host, and `idf.py build` is green (2026-12-23). Not yet run on hardware.
- **First configuration (`P2-2`, `P2-3`, `P2-7`, ADR-009/010/011/012):** actors, sandbox and ESP32 adapters written. Next: build, run host tests, test on hardware (Bluetooth is not simulated by Wokwi), then a real backend.
- **Build config:** required options are in `sdkconfig.defaults`; it does not override an existing `sdkconfig`. Flash is 4 MB (`partitions.csv`).
- **Other next stages:** PCNT/ISR encoder (`P1-5`), TWDT (`P2-6`).

---

## 5. File Map (Where Context Lives)
- `AGENTS.md` — Universal multi-agent entrypoint (< 40 lines).
- `.ai/MAP.md` — Compact 1-line-per-component file & symbol locator (read instead of running `Glob`).
- `docs/README.md` — Human-readable documentation index.
- `docs/architecture/01_overview_and_boot.md` .. `06_target_architecture_senior.md` — Modular architecture, HSM diagrams, NVS, and Staff/Principal target blueprint.
- `docs/backlog/improvements.md` — Prioritized technical backlog (P0–P3) with exact file/line references.
- `docs/adr/README.md` + `docs/adr/adr_NNN_<name>.md` — Individual Architectural Decision Records.
- `.ai/journal/README.md` + `.ai/journal/YYYY-MM-DD_<topic>.md` — Per-session chronological engineering journal.
