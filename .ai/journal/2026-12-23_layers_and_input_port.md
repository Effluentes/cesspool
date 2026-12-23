# 2026-12-23 — Layer Rules, Presentation Package & Input Port (uncommitted, on top of `f6f41f8`)

## Changes
- Architecture check as a unit test; ports and hardware code moved to the right layers (ADR-016).
- New packages: `device/lifecycle`, `security/entropy`, `connectivity/backoff`, `human_machine_interface/{input,presentation}`; new ESP32 components `device` and `input`.
- `DisplayAO` is event-driven and contains navigation only (1375 -> 830 lines).

## Verification
- Before this change the user confirmed that the firmware builds after the CMake cleanup.
- `check_architecture.py` passes and detects violations injected into each layer.
- C++ sources were checked with clangd only. Firmware, host tests and simulator were not built after this change.

## Next step
- Build everything, then check knob direction, buttons and screensaver in Wokwi and on hardware.
