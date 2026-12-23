# 06. Target Architecture (Staff / Principal Embedded Blueprint)

> Target roadmap for `cesspool` (ESP32 + QP/C++ + C++23/26).

## 1. Target Layering (Zero Dependency Leaks)

```text
cesspool/
  master/           # Master Composition Root (static objects, wiring, crash breadcrumbs, main)
  slave/            # Slave Composition Root (CC1101 + sensors + deep sleep)
packages/           # Pure C++23 domain models, codecs, port interfaces (zero QP, zero ESP-IDF, zero heap)
runtime/
  actors/common/    # Signals, Events, EventBus (compile-time payload binding), TimeTicks, Priority
  actors/*_ao/      # Thin QP/C++ Active Objects (SystemAO, DisplayAO, WiFiAO, ProvisioningAO, SensorAO)
  application/      # App (2 static QP event pools) + SystemOrchestrator (compile-time priority uniqueness)
platforms/esp32/    # Concrete BSP adapters (NVS, SSD1306, PCNT/ISR Input, WiFi, BLE Prov, TWDT, Logger)
```

**Dependency rule:** `cesspool/*` → `runtime/*` → `packages/*` ← `platforms/esp32/*`.

## 2. Six Production Pillars

1. **Zero Heap After Boot + Atomic CRC32 NVS (`[DONE]`):** `FixedString<32>`/`FixedString<64>`, `constexpr` `ConfigurationCodec` with IEEE 802.3 CRC32 self-test, single atomic NVS blob, retryable `initializeNvs()`.
2. **Single Source of Truth (`SystemAO`) + Clean Presenter (`DisplayAO`) (`[DONE]`):** `operational` split into sibling `interactive` and `screensaver` states, locked `firstConfiguration`, `homeScreen_` respected on boot, `Settings → Reset` wired.
3. **Compile-Time Safety in Modern C++23 (`[DONE]`):** `EventBus.hh` binding `Signals` to payload types, `toQpTicks(std::chrono::milliseconds)`, `ActiveObjectType` concept + `consteval arePrioritiesUnique`, two static QP pools (`smallPoolSto_` + `mediumPoolSto_`).
4. **Event-Driven HMI Input (`[DONE]`, ADR-016):** Split `DisplayPort` from `InputPort`; decode KY-040 via ESP32 PCNT / ISR (Gray-code); remove `std::unique_ptr<Impl>` and move hardware init to explicit `Display::init()`.
5. **Resilience & Observability (`[PARTIAL]`):** `RTC_NOINIT_ATTR` crash breadcrumbs (`[DONE]`), ESP-IDF Task Watchdog (TWDT) with AO heartbeats (`[OPEN]`), compile-time filtered `observability` logger replacing `std::printf` (`[OPEN]`).
6. **Host-First Testing Pyramid (`[PARTIAL]`):** Catch2 v3 + CTest suite for `SystemAO`, `DisplayAO`, `FixedString`, and `ConfigurationCodec` (`[DONE]`); unify presets via `CMakePresets.json` (`host-tests` with ASan/UBSan, `esp32-master`, `esp32-slave`) (`[OPEN]`).

## 3. Execution Roadmap

| Stage | Scope | Status |
|---|---|---|
| **Stage 1 (P0 Quick Wins)** | Fix host tests (`tick(1U)` + Catch2 v3), lock `firstConfiguration`, fix `BACK` in `homeScreenSettings`, fix `CONFIG_LOADED_SIG` in `screensaver`, full NVS validation, retryable `initializeNvs()`. | **DONE** (pending host/IDF build run) |
| **Stage 2 (Core C++23 Refactor)** | `FixedString`, `constexpr` CRC32 `ConfigurationCodec`, atomic NVS v5 blob, `interactive`/`screensaver` split, `EventBus`, `TimeTicks`, `ManagedActor` compile-time priority checks, 2 QP pools, `Display.cc` deduplication. | **DONE** (pending host/IDF build run) |
| **Stage 3 (Hardware & Resilience)** | PCNT/ISR encoder, `DisplayPort`/`InputPort` split, zero-heap `Display::init()`, TWDT + heartbeat, enable `observability` logger. | **IN PROGRESS** (`RTC_NOINIT_ATTR` done) |
| **Stage 4 (Connectivity & Domain)** | ESP32 `WiFi` adapter + `WiFiAO` wiring, `ProvisioningAO` (BLE/SoftAP), `Factory reset` / `Update`, `SensorAO` / `cc1101` / `cesspool/slave`. | **PENDING** |
