# Codebase File & Symbol Map

> Read this instead of running broad `Glob` or `explore` searches.

## Composition Root & Build
- `CMakeLists.txt` — Root ESP-IDF + `qpcpp` (`FetchContent`) build
- `cmake/gcc_flags.cmake` — Strict `-Werror` GCC flags
- `CMakeGraphVizOptions.cmake` — Clean `--graphviz` dependency graph config
- `.clang-format` / `.clang-tidy` — C++26 formatting & static analysis configs
- `cesspool/master/src/main.cc` — `app_main`, `Esp32ConsoleSink`, `RTC_NOINIT_ATTR CrashBreadcrumb`, 1 ms `qp_tick`, `Q_onAssert`
- `.devcontainer/` — Dev container image, editor setup and `post-create.sh`
- `diagram.json` / `wokwi.toml` — Wokwi ESP32 + SSD1306 + KY-040 + buttons wiring

## Domain & Port Interfaces (`packages/`, zero QP/ESP-IDF)
- `packages/configuration/configuration/include/configuration/configuration/FixedString.hh` — Zero-heap `FixedString<N>`
- `packages/configuration/configuration/include/configuration/configuration/Configuration.hh` — `Configuration`, enums, `isValid()`
- `packages/configuration/configuration/include/configuration/configuration/ConfigurationCodec.hh` — `constexpr` CRC32, `encode()`, `decode()`
- `packages/configuration/configuration/include/configuration/configuration/interface/` — `ConfigReader.hh`, `ConfigWriter.hh`, `ConfigurationStore.hh`
- `packages/human_machine_interface/display/include/human_machine_interface/display/interface/Display.hh` — `Display`, `DisplayError`, `DisplayScreen`, `DisplayInput`
- `packages/connectivity/wifi/include/connectivity/wifi/interface/WiFi.hh` — `WiFi` interface (ESP32 adapter pending)
- `packages/observability/logs/include/observability/logs/` — `Severity.hh`, `Format.hh`, `LogRecord.hh`, `Concepts.hh`, `Emitter.hh`, `Logger.hh`, `RingSink.hh`, `Scopes.hh`

## Runtime & Active Objects (`runtime/`, QP/C++ + C++26)
- `runtime/actors/common/include/runtime/actors/common/` — `Signals.hh`, `Priority.hh`, `Events.hh` (`LargestEvt`, `FaultRaisedEvt`), `ConfigurationSettingsEvt.hh`, `EventBus.hh`, `TimeTicks.hh`, `interface/SystemRestart.hh`
- `runtime/actors/system_ao/{include,src}/` — `SystemAO` (lifecycle, config single-writer, fault retry, reset/factory reset)
- `runtime/actors/display_ao/{include,src}/` — `DisplayAO` (`splash`, `postSplash`, `firstConfiguration`, `error`, `operational -> interactive | screensaver`)
- `runtime/actors/provisioning_ao/{include,src}/` — `ProvisioningAO` (stub)
- `runtime/actors/wifi_ao/{include,src}/` — `WiFiAO` (HSM skeleton, unwired)
- `runtime/composite_root/system_orchestrator/{include,src}/` — `SystemOrchestrator` (`ManagedActor`, `arePrioritiesUnique`, `display_.init()`)
- `runtime/composite_root/app/{include,src}/` — `App` (`smallPoolSto_` 32×`QEvt` + `mediumPoolSto_` 16×`LargestEvt`)

## ESP32 Hardware Adapters (`platforms/esp32/`)
- `platforms/esp32/configuration/configuration/{include,src}/ConfigurationStore/` — Atomic NVS v5 `"cfg_blob"` store
- `platforms/esp32/human_machine_interface/display/{include,src}/` — Zero-heap SSD1306 I2C + GPIO `Display`
- `platforms/esp32/observability/{include,src}/` — `Esp32MonotonicClock`, `Esp32ConsoleSink` (`ESP_LOG*`)

## Host Tests (Catch2 v3 + POSIX QP/C++)
- `runtime/actors/system_ao/tests/SystemAOHostTests.cc` — 17 Catch2 `TEST_CASE`s
- `runtime/actors/system_ao/tests/CMakeLists.txt` + `run_host_tests.sh` — Standalone CMake + CTest runner

## Docs, ADRs & Memory
- `AGENTS.md` / `.ai/MEMORY.md` / `.ai/MAP.md` / `.ai/journal/README.md`
- `docs/README.md` / `docs/architecture/01..06` / `docs/backlog/improvements.md` / `docs/adr/README.md`
