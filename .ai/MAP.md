# Codebase File & Symbol Map

> Read this instead of running broad `Glob` or `explore` searches.

## Composition Root & Build
- `CMakeLists.txt` — Root ESP-IDF + `qpcpp` (`FetchContent`) build
- `cmake/CesspoolLibrary.cmake` — `cesspool_add_library()`, used by every library in `packages/` and `runtime/`
- `cmake/CompilerWarnings.cmake` — `cesspool::warnings` (strict `-Werror` flags)
- `cmake/QpCpp.cmake` — Pinned QP/C++ commit, `cesspool_add_qpcpp()`
- `cmake/HostTesting.cmake` — Catch2, `cesspool_add_tests()`, `check*` targets
- `CMakeGraphVizOptions.cmake` — Clean `--graphviz` dependency graph config
- `.clang-format` / `.clang-tidy` — C++26 formatting & static analysis configs
- `cesspool/master/src/main.cc` — `app_main`, wiring only
- `cesspool/master/src/QpHooks.cc` — 1 ms `qp_tick`, `Q_onAssert`
- `cesspool/master/Kconfig` — `CESSPOOL_SERVER_URL` (default server address), `CESSPOOL_SIMULATOR`
- `partitions.csv` / `sdkconfig.defaults` / `sdkconfig.defaults.esp32` — 4 MB dual-slot layout, required Bluetooth / Wi-Fi options
- `.devcontainer/` — Dev container image, editor setup and `post-create.sh`
- `diagram.json` / `wokwi.toml` — Wokwi ESP32-C3 + SSD1306 + KY-040 + buttons wiring
- `sdkconfig.simulator` / `platforms/esp32/simulator/build_firmware.sh` — Wokwi firmware variant in `build/simulator`

## Domain & Port Interfaces (`packages/`, zero QP/ESP-IDF)
- `packages/foundation/core/include/foundation/core/` — `FixedString.hh`, `Crc32.hh`, `SpscQueue.hh`, `ExponentialBackoff.hh`, `LibraryFeatures.hh`
- `packages/configuration/settings/include/configuration/settings/Configuration.hh` — `Configuration`, `UserPreferences`, enums, `isValid()`, `isValidServerUrl()`
- `packages/configuration/settings/include/configuration/settings/ConfigurationCodec.hh` — NVS record, `encode()`, `decode()`
- `packages/configuration/settings/include/configuration/settings/interface/` — `ConfigReader.hh`, `ConfigWriter.hh`, `ConfigurationStore.hh`
- `packages/human_machine_interface/display/include/human_machine_interface/display/interface/Display.hh` — `Display`, `DisplayError`, `DisplayScreen`, `DisplayContent`
- `packages/human_machine_interface/input/` — `interface/InputDevice.hh`, `QuadratureDecoder.hh`, `ButtonDebouncer.hh`
- `packages/human_machine_interface/presentation/` — `Menu.hh`, `ScreenContent.hh` (texts, languages, menu rules)
- `packages/device/restart/` — `interface/SystemRestart.hh`; `packages/security/entropy/` — `interface/EntropySource.hh`
- `packages/device/identity/` — `DeviceId.hh`, `DeviceCredential.hh`, `DeviceCredentialGenerator.hh`
- `rnd_flags.yaml` — R&D flags and board pins; generators `tools/generate_rnd_flags.py`, `tools/generate_pins.py`, called by `cmake/GeneratedHeader.cmake`
- `packages/configuration/rnd_flags/` — `DeviceFlags.hh`, `FlagStore.hh`, `FlagOverrides.hh`, `FlagDefinition.hh`; generated `RndFlags.hh` is in the build directory
- `packages/connectivity/wifi/include/connectivity/wifi/interface/WiFi.hh` — asynchronous `WiFi` port + `WiFiListener`
- `packages/connectivity/provisioning/include/connectivity/provisioning/` — `ProvisioningProtocol.hh` (GATT payloads), `PairingPasskey.hh`, `interface/ProvisioningTransport.hh`
- `packages/cloud/device_api/include/cloud/device_api/` — `Messages.hh`, `Endpoint.hh`, `Authorization.hh`, `BinaryPayloadCodec.hh`, `PayloadCodecDecorator.hh`, `interface/{HttpsClient,PayloadCodec}.hh`
- `packages/observability/logs/include/observability/logs/` — `Severity.hh`, `Format.hh`, `LogRecord.hh`, `Concepts.hh`, `Emitter.hh`, `Logger.hh`, `RingSink.hh`, `Scopes.hh`, `LevelControl.hh` (shared level), `CaptureSink.hh`, `LogBatch.hh`, `LogUploadQueue.hh`, `interface/LogSource.hh`

## Runtime & Active Objects (`runtime/`, QP/C++ + C++26)
- `runtime/actors/messaging/include/runtime/actors/messaging/` — `Signals.hh`, `Priority.hh`, `Events.hh` (`LargestEvt`, `FaultRaisedEvt`), `ConnectivityEvts.hh`, `PreferencesEvt.hh`, `EventBus.hh` (`publish`, `post`, `tryPost`), `TimeTicks.hh`, `InputEvt.hh`
- `runtime/actors/system_ao/{include,src}/` — `SystemAO` (lifecycle, config single-writer, fault retry, reset/factory reset)
- `runtime/actors/display_ao/{include,src}/` — `DisplayAO` (`splash`, `postSplash`, `firstConfiguration`, `error`, `operational -> interactive | screensaver`)
- `runtime/actors/provisioning_ao/{include,src}/` — `ProvisioningAO` (pairing, verification, commit)
- `runtime/actors/wifi_ao/{include,src}/` — `WiFiAO` (connect, verify, reconnect with backoff)
- `runtime/actors/cloud_sync_ao/{include,src}/` — `CloudSyncAO` (server configuration polling, claim code, R&D flags, log upload)
- `runtime/application/system_orchestrator/{include,src}/` — `SystemOrchestrator` (`ManagedActor`, `arePrioritiesUnique`, `display_.init()`)
- `runtime/application/app/{include,src}/` — `App` (`smallPoolSto_` 32×`QEvt` + `mediumPoolSto_` 16×`LargestEvt`)

## ESP32 Hardware Adapters (`platforms/esp32/`)
- `platforms/esp32/board/` — pin constants; `esp32/board/Pins.hh` is generated in the build directory
- `platforms/esp32/configuration/configuration_store/` — Atomic NVS v6 `"cfg_blob"` store
- `platforms/esp32/human_machine_interface/display/{include,src}/` — Zero-heap SSD1306 I2C + GPIO `Display`
- `platforms/esp32/observability/{include,src}/` — `MonotonicClock`, `ConsoleSink` (`ESP_LOG*`), `CriticalSection`, `LogSink`
- `platforms/esp32/device/` — `SystemRestart`, `readHardwareAddress()`, `CrashRecord.hh`
- `platforms/esp32/human_machine_interface/input/` — `EncoderAndButtons`
- `platforms/esp32/connectivity/ble_provisioning/` — `BleProvisioningTransport` (NimBLE GATT server)
- `platforms/esp32/connectivity/simulated_provisioning/` — `SimulatedProvisioningTransport` (Wokwi builds only)
- `platforms/esp32/connectivity/wifi_station/` — `WiFiStation` (`esp_wifi`)
- `platforms/esp32/cloud/https_client/` — `EspHttpsClient`
- `platforms/esp32/security/secure_entropy/` — `SecureEntropy` (boot-seeded passkey randomness)

- `tools/check_architecture.py` — Layer rules, runs in `check_ut`

## Host Tests (Catch2 v3 + QP/C++ without threads, `tests/qp_port/DeterministicPort.cc`)
- `runtime/actors/system_ao/tests/SystemAOHostTests.cc` — `SystemAO` / `DisplayAO` tests
- `packages/{foundation/core,configuration/settings,device/identity,configuration/rnd_flags,connectivity/provisioning,cloud/device_api,observability/logs}/tests/` — Package unit tests
- `tests/CMakeLists.txt` — Host test project (targets `check`, `check_ut`, `check_mt`, `check_sct`); `idf.py host_tests` runs it
- `cesspool/master/tests/sct/first_configuration/` — Component test (SCT) of the master: `include/sct/{World,VirtualDevices,VirtualClock}.hh`, `tests/FirstConfigurationTests.cc`, scenario CLI `src/main.cc`

## Embedded Lab (ADR-018)
- `packages/monitoring/level/` — `Level.hh` decision policy, `Recorder.hh`, `SampleWindow.hh`, `interface/TelemetryPort.hh`; `LevelTests`
- `packages/monitoring/bench/` — `BenchText.hh` text lines of the wired bench; `BenchTests`
- `packages/monitoring/radio/` — `RadioV1.hh` payloads, `interface/Authenticator.hh`; `RadioTests`
- `runtime/actors/telemetry_ao/` — `TelemetryAO`; `runtime/application/telemetry_app/` — `TelemetryApp` (bench and tests only)
- `cesspool/master/tests/sct/telemetry/` — virtual clock, golden fixtures, `TelemetryTests`, `telemetry_queues`
- `cesspool/{master_lab,slave}/` — ESP32 bench nodes; `cesspool/master_linux/` + `platforms/linux/` (`posix/BenchSerial.hh`) — replay, shadow comparison, live serial
- `platforms/esp32/connectivity/bench_uart/` — `BenchUart`; `platforms/esp32/measurement/ultrasonic/` — `Ultrasonic` (HC-SR04)
- `platforms/esp32/security/radio_authenticator/` — `RadioAuthenticator` (PSA HMAC); no RF driver or pair keys
- `platforms/esp32/device/` — `ProgressWatchdog`, `BootHealth`, `BenchOta.cc`; opt-in, off by default
- `cesspool/master/include/master/` — `StartupProbe.hh`, `ActorWatchdog.hh`; `runtime/actors/messaging/.../ProgressSignal.hh`
- `docs/lab/README.md`, `tools/bench_pair.py`, `tools/bench_report.py`, `tools/release_evidence.py` — bench guide, two-process UART exercise, capture analysis and release CI.

## Docs, ADRs & Memory
- `AGENTS.md` / `.ai/MEMORY.md` / `.ai/MAP.md` / `.ai/journal/README.md`
- `docs/README.md` / `docs/architecture/01..06` / `docs/backlog/improvements.md` / `docs/adr/README.md`
