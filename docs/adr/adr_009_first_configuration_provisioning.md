# ADR-009: First Configuration over Bluetooth LE with Two-Phase Credential Commit

- **Status:** Accepted
- **Date:** 2026-12-23
- **Context:** A new device has no Wi-Fi credentials. The user enters SSID, password and optionally a server address in a phone application. The solution must be portable to STM32 and other platforms, and a wrong password must not put the device into a fault or reboot loop.
- **Decision:**
  1. Use a project-owned GATT payload format (`ProvisioningProtocol.hh`) and standard LE Secure Connections passkey pairing. The six-digit passkey is random, shown on the display, and replaced after every failed pairing and after five unused minutes. No new dependency.
  2. Separate the command model (`ConfigureWifiCommand`) from the read model (`ProvisioningStatus`), exposed as separate characteristics.
  3. Commit in two phases: `WiFiAO` proves the credentials with a real connection, then `SystemAO` persists them (`WIFI_CREDENTIALS_VERIFIED_SIG` -> `WIFI_CREDENTIALS_STORED_SIG`). `SystemAO` remains the single writer (ADR-003).
  4. Provisioning errors return to credential entry. First configuration never raises a fault and never gives up.
  5. Events from radio and network callbacks use `bus::tryPost`, which drops instead of asserting. Actors recover through their own timeouts, so a remote peer cannot crash the device by flooding it.
  6. `toQpTicks` rejects durations above 65535 ms at compile time: the ESP32 QP port uses 16-bit time-event counters, the POSIX port 32-bit ones.
  7. The ESP32 adapter (`BleProvisioningTransport`) uses NimBLE with Secure Connections only, no bonding and one connection. A private worker task runs the blocking stack start and stop, and the stack is shut down 500 ms after a session ends to free memory for TLS. Late failures arrive through `onTransportFailed()`.
  8. `SecureEntropy` takes a 256-bit seed from the ADC noise source at boot, before any radio runs, because `esp_random()` alone is not guaranteed to be random at that point. Output is SHA-256 over seed, counter and `esp_random()`.
  9. `WiFiStation` never persists credentials in the driver and requires at least WPA2 for protected networks.
- **GATT attributes:** `7d2f00XX-5c1b-4e6a-9b0e-3a64c1f0b7e5` with `01` service, `02` command (write), `03` status (read, notify). All require an encrypted, authenticated link. After pairing the phone must read the status once, then subscribe.
- **Wire format (lengths in bytes):**
  - Command: superseded by protocol v2, see [ADR-012](./adr_012_zero_trust_identity_and_user_server.md)
  - Status: `version(1) phase(1) error(1) requestId(1) attempt(1)`
- **Consequences:** A new platform implements `ProvisioningTransport`, `WiFi` and `EntropySource` only. The phone application must implement this protocol; Espressif's ready-made application is not compatible. NVS schema v6 is defined in ADR-012.
- **Known limits:** Wi-Fi credentials are stored unencrypted in NVS. The first `WiFiStation::start()` blocks the `WiFiAO` task (not the other actors) while the driver initializes. Networks that offer only WEP or WPA are reported as not found.
