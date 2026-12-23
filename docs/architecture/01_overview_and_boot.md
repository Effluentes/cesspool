# 01. Architecture Overview, Hardware & Boot Sequence

> Synced: `2026-12-23`.

## 1. Architectural Layers (Hexagonal / Ports & Adapters)

`cesspool` is an **ESP32 (ESP-IDF)** IoT firmware written in **C++26**, built on **QP/C++** Active Objects and Hierarchical State Machines (pinned commit `435131fdb5ffe5cb383aa16b5cf596a1b462167a`).

- `packages/` — platform-agnostic domain models, binary codecs, and port interfaces (no ESP-IDF / FreeRTOS / u8g2 headers):
  - `packages/foundation/core/` — `FixedString`, `crc32()`; small building blocks without a domain
  - `packages/configuration/settings/` — `Configuration`, `UserPreferences`, `ConfigurationCodec` (NVS record), `ConfigReader`, `ConfigWriter`, `ConfigurationStore`
  - `packages/human_machine_interface/display/` — `Display`, `DisplayScreen`, `DisplayContent`
  - `packages/human_machine_interface/input/` — `InputDevice`, `QuadratureDecoder`, `ButtonDebouncer`
  - `packages/human_machine_interface/presentation/` — screen texts, languages and menus
  - `packages/device/identity/` — device ID and the credential for the server
  - `packages/cloud/device_api/` — protocol between the device and its server
  - `packages/monitoring/{level,radio,bench}/` — level decisions and sensor payloads (lab only so far, ADR-018)
  - `packages/device/restart/`, `packages/security/entropy/` — `SystemRestart`, `EntropySource`
  - `packages/connectivity/wifi/` — asynchronous `WiFi` port
  - `packages/observability/` — OpenTelemetry-aligned `logs` package (`Logger`, `LogRecord`, `RingSink`, `LogUploadQueue`, `Scopes`)
- `platforms/esp32/` — concrete ESP-IDF hardware adapters:
  - `platforms/esp32/configuration/configuration_store/` — NVS v6 `ConfigurationStore`
  - `platforms/esp32/human_machine_interface/display/` — `Display` (`u8g2` SSD1306 I2C + GPIO)
  - `platforms/esp32/observability/` — `MonotonicClock`, `ConsoleSink` (`ESP_LOG*`), `CriticalSection`, `LogSink`
- `runtime/` — Active Objects, typed event bus (`EventBus.hh`), `TimeTicks.hh`, `SystemOrchestrator` (compile-time priority uniqueness & `ActiveObjectType` concept), `App` (two static QP event pools).
- `cesspool/master/` — Master node Composition Root (`src/main.cc`) and the QP/C++ callbacks (`src/QpHooks.cc`: 1 ms tick, assertion handler).

## 2. Hardware Pinout (section `pins` of `rnd_flags.yaml`)

Board: NodeMCU ESP-C3-32S-Kit (ESP32-C3). The pins of the ESP32 DevKitC V4 are in the same file.

| Peripheral | ESP32-C3 Pins | Notes |
|---|---|---|
| SH1106 128×64 OLED (I2C `0x3C`; SSD1306 in Wokwi) | `SDA = GPIO8`, `SCL = GPIO2` | 400 kHz |
| EC11 rotary encoder | `CLK = GPIO6`, `DT = GPIO7`, `SW = GPIO10` | Internal pull-up, GPIO interrupt; button sampled every 10 ms |
| `CONFIRM` button | `GPIO0` | Internal pull-up, 3-sample debounce (~30 ms) |
| `BACK` button | `GPIO1` | Internal pull-up, 3-sample debounce (~30 ms) |

## 3. Boot Sequence (Step by Step)

```text
app_main() [cesspool/master/src/main.cc]
  ├─ 1. Logs esp_reset_reason() and checks RTC_NOINIT_ATTR CrashBreadcrumb
  ├─ 2. Constructs static singletons:
  │     - esp32::configuration::ConfigurationStore
  │     - esp32::human_machine_interface::Display
  │     - esp32::device::SystemRestart (esp_restart())
  │     - SystemOrchestrator(configurationStore, display, systemRestart)
  │     - App(orchestrator)
  │
  ├─ 3. App::run() [runtime/application/app/src/App.cc]
  │     ├─ QP::QF::init()
  │     ├─ QP::QF::psInit(subscrSto_, MAX_SIG)
  │     ├─ QP::QF::poolInit(smallPoolSto_, 32 * sizeof(QEvt))
  │     ├─ QP::QF::poolInit(mediumPoolSto_, 16 * sizeof(LargestEvt))
  │     ├─ orchestrator_.orchestrate():
  │     │    ├─ displayAO_.start()       (prio 1, queue 10, stack 4096 B) -> SPLASH
  │     │    ├─ provisioningAO_.start()  (prio 4, queue 10, stack 4096 B) -> idle
  │     │    └─ systemAO_.start()        (prio 5, queue 10, stack 4096 B)
  │     │         └─ alive -> initializing -> readingConfig -> arms configLoadTimer_ (1 ms)
  │     └─ QP::QF::run()
  │          └─ QP::QF::onStartup() -> starts periodic esp_timer "qp_tick" at 1000 us (1 ms)
  │
  └─ 4. After 1 ms (first QP tick):
        configLoadTimer_ delivers CONFIG_LOAD_REQ_SIG to SystemAO -> configuration load begins.
```

## 4. Active Object Priorities (`Priority.hh`)

| Priority | Enum | Actor | Queue / Stack | Status |
|---:|---|---|---|---|
| `0` | `reserved` | — | — | Reserved by QP (enforced via `static_assert`) |
| `1` | `display` | `DisplayAO` | 10 / 4096 B | Active |
| `2` | `cloudSync` | `CloudSyncAO` | 8 / 4096 B | Active |
| `3` | `network` | `WiFiAO` | 8 / 4096 B | Active |
| `4` | `provisioning` | `ProvisioningAO` | 10 / 4096 B | Active |
| `5` | `system` | `SystemAO` | 10 / 4096 B | Active (highest priority) |
