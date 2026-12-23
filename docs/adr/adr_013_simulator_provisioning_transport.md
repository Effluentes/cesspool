# ADR-013: Separate Simulator Firmware with a Simulated Provisioning Transport

- **Status:** Accepted
- **Date:** 2026-12-23
- **Context:** The Wokwi simulator does not emulate the Bluetooth radio. The controller start-up in ROM (`r_rwbt_init` -> `r_ld_read_clock`) waits without a timeout for a baseband register bit that never clears, so CPU 0 hangs, the task watchdog fires and first configuration cannot be completed.
- **Decision:** `CONFIG_CESSPOOL_SIMULATOR` (off by default) makes `main.cc` inject `SimulatedProvisioningTransport` instead of `BleProvisioningTransport`. It implements the same port and plays a phone that sends the open `Wokwi-GUEST` network as a regular protocol frame. `platforms/esp32/simulator/build_firmware.sh` builds this variant in `build/simulator` with its own `sdkconfig`, and `wokwi.toml` points there.
- **Consequences:** Actors, protocol decoding, Wi-Fi and NVS run unchanged in the simulator. Pairing, encryption and Bluetooth / Wi-Fi coexistence are still tested on hardware only. Simulator firmware accepts credentials without pairing, so it must never be flashed to a device; it logs a warning at boot, and its transport is not compiled into device firmware.
