# 2026-12-23 — Board Pins in `rnd_flags.yaml` & ESP32-C3 Master (uncommitted, on top of `bb85083`)

## Changes
- Section `pins` in `rnd_flags.yaml`, generator, component `board`; all adapters use the generated constants (ADR-020).
- The master and the simulator moved to the ESP32-C3 (NodeMCU ESP-C3-32S-Kit) with new pins (ADR-021). Lab nodes stay on the ESP32.
- Support for the display module with SH1106, EC11, `CONFIRM` and `BACK`; the `home` input was removed, `BACK` in the main menu opens the home screen.
- `cmake/GeneratedHeader.cmake` is shared by both generators.
- `diagram.json`: ESP32-C3 board, wires rearranged.
- I2C timeout of the display reduced from 1 s to 50 ms: without an answering display the startup was blocked for 17 s.
- `tools/release_evidence.py` reports one RAM figure, because data and code share the RAM of the ESP32-C3.

## Verification
- `idf.py set-target esp32c3` done; the previous `sdkconfig` had only default values.
- Built with ESP-IDF 6.3-dev: master, master with actor watchdog and simulator for ESP32-C3; `master_lab` and `slave` for ESP32. `slave` for the C3 is refused as intended.
- Host tests: 176/176 passed.
- QEMU (`qemu-system-riscv32 -M esp32c3`): both C3 variants start and run all actors. They stop when Bluetooth or Wi-Fi is switched on, because QEMU does not emulate the radio.
- Not run on hardware or in Wokwi; `release_evidence.py` was not run.

## Next step
- Commit, try Wokwi, then the board: display, direction of the knob, buttons, pairing, Wi-Fi, free heap during HTTPS.
