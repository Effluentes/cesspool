# 2026-12-23 — Responsibility Cleanup (uncommitted, on top of `f6f41f8`)

## Changes
- New package `foundation/core`, type `UserPreferences`, class `LogUploadQueue`, file `QpHooks.cc` (ADR-017).
- Removed: signals `DISPLAY_SHOW_MENU_SIG` and `PROVISIONING_FAILED_SIG`, unused error codes and `SystemAO` members, `toHomeScreen()`, nine empty directories in `packages/observability`.
- One naming style for enumerators and one include order.
- Fixed: a non-numeric or out-of-range port in the server address was accepted; the main menu did not react when the server selected it while another home screen was open or the screensaver was active.
- Removed the `PRO_CPU_NUM` / `APP_CPU_NUM` definitions for QP/C++, which caused a redefinition warning; ESP-IDF defines both.
- New tests: CRC-32 and `FixedString` in `foundation`, `LogUploadQueue`, port validation, two component tests for the home screen.

## Verification
- `check_architecture.py` passes. All C++ sources were checked with clangd for the PC and the ESP32.
- Firmware, host tests and simulator were NOT built or run after this change.

## Next step
- Build the firmware, run `idf.py host_tests`, build the simulator, commit.
