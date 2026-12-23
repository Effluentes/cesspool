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

## First run on the board (reported by the user)
- Pairing with nRF Connect and the provisioning command work. The network was not found (driver reason 201).
- `CESSPOOL_WIFI_COUNTRY` (default `PL`) added, because the default region of ESP-IDF excludes channels 12 and 13. Whether this was the cause is not confirmed: `build/` still contained the firmware from before the change when the user tested again.
- `WiFiStation` scans once after a network was not found and logs the number of visible networks and channel, signal and security of the requested one.
- Result on the board with channels 1 to 13: 9 networks visible, strongest -57 dBm on channel 1, the requested one not among them. The radio works and the channel range was not the cause; the network is not on the air under that name at that place.
- Afterwards the scan times were set back to the defaults, as the driver demands while Bluetooth is on (not built yet).
- The scan lists the names of the networks, on the serial console only (`ESP_LOGI`), never in uploaded logs (not built yet).
- Second result: the network is visible under the expected name (-56 dBm, channel 1, WPA/WPA2), but the comparison with the requested name fails and the driver still reports 201. The earlier conclusion "not on the air" was wrong. The scan now compares names only up to the first zero (not built yet).
- `WiFiStation::connect()` prints the name it received. `CESSPOOL_PRINT_WIFI_PASSWORD` (off by default, requested by the user, switched on only in the local `sdkconfig`) also prints the password. Both go to the serial console only, never to uploaded logs. Switch it off after the test.
