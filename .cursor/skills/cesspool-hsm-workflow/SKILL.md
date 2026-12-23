---
name: cesspool-hsm-workflow
description: Modify and test QP/C++ Active Objects, EventBus signals, timers, and NVS configuration in cesspool under C++26 and Catch2 v3.
disable-model-invocation: true
---

# Cesspool QP/C++ HSM Workflow

## Pre-Flight
1. Read `.ai/MEMORY.md` and `.ai/MAP.md`.
2. Read only the relevant doc in `docs/architecture/` (`02_system_ao.md`, `03_display_ao.md`, `04_provisioning_and_wifi.md`, `05_configuration_nvs.md`).

## Mandatory Invariants
- **Hexagonal boundaries:** `packages/` must never include QP/C++, FreeRTOS, or ESP-IDF headers.
- **Type-safe signaling & ticks:** Use `bus::publish<Sig>` / `bus::post<Sig>` / `bus::subscribe<Sig>` (`EventBus.hh`), `toQpTicks(...)` (`TimeTicks.hh`), and `std::to_underlying`.
- **Event pool safety:** Register payload events in `EventTraits<Signals>` and `LargestEvt` with `static_assert(std::is_trivially_destructible_v<T>)`.
- **Startup & timers:** Never self-`POST` in startup `Q_ENTRY_SIG` (use 1 ms `QTimeEvt`). Disarm every timer in matching `Q_EXIT_SIG`.
- **Logging:** Use injected `observability::logs::Logger` (`Scopes.hh`); never add `std::printf`.
- **NVS & C++26:** Append persisted enums only before `count`; keep warning-clean under C++26 + `cmake/CompilerWarnings.cmake` (`-Werror`).

## Verification
1. Update/add Catch2 `TEST_CASE`s: actors in `runtime/actors/system_ao/tests/SystemAOHostTests.cc`, domain code in `packages/*/*/tests/`.
2. **Only when explicitly requested by the user**, run targeted Catch2 tags (`./build/host-tests/bin/SystemAOHostTests "[tag]"`) or `idf.py host_tests` / `idf.py build`. Never run builds/tests unprompted.
3. Sync memory via `cesspool-context-sync` and explicitly note if build/tests were not run.
