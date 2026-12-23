# 05. Configuration Persistence (ESP32 NVS v6 & Codec)

> Synced: `2026-12-23` (see [ADR-006](../adr/adr_006_atomic_nvs_blob_and_fixed_string.md) and [ADR-012](../adr/adr_012_zero_trust_identity_and_user_server.md)).

Files:
- Domain & codec: `packages/configuration/configuration/include/configuration/configuration/` (`Configuration.hh`, `ConfigurationCodec.hh`, `interface/ConfigReader.hh`, `interface/ConfigWriter.hh`, `interface/ConfigurationStore.hh`)
- ESP32 NVS adapter: `platforms/esp32/configuration/configuration/src/ConfigurationStore/ConfigurationStore.cc`

## NVS v6 Schema (Zero-Heap Atomic Blob + Compile-Time Verified CRC32)
- **Namespace:** `"config"`
- **Key:** `"cfg_blob"` (single atomic `nvs_set_blob` + `nvs_commit`)
- **`PersistedConfigurationBlob` layout (zero padding, trivially copyable):**
  - `magic = 0x4353504CU` (`"CSPL"`)
  - `schemaVersion = 6U`
  - `language` (`uint8_t`: `0=english`, `1=polish`)
  - `screensaverScreen` (`uint8_t`: `0=disabled`, `1=sensors`, `2=tankLevel`)
  - `homeScreen` (`uint8_t`: `0=mainMenu` (default), `1=sensors`, `2=tankLevel`)
  - `ssidLength` (`<= 32`), `passwordLength` (`<= 64`), `serverUrlLength` (`<= 128`)
  - `ssid[32]`, `password[64]`, `serverUrl[128]`, `deviceCredential[32]`
  - `crc32` (IEEE 802.3 CRC-32 over `payload`; `foundation::crc32`, checked against the reference value in a unit test)

> **Migration:** a valid v5 record (112 bytes) is accepted on read and saved as v6 on the next write.
>
> **Compatibility rule:** `Language`, `ScreensaverScreen`, and `HomeScreen` are persisted as numeric values — append new enumerators only before `count`, never reorder existing ones.

## Error Handling
- **Write (`writeConfiguration`):**
  - Invalid enum values (`!configuration::isValid(...)`) → `ConfigWriterError::invalidArgument`.
  - NVS open/write/commit failure → `ConfigWriterError::storageError`.
- **Read (`readConfiguration`):**
  - Missing namespace or `"cfg_blob"` key → `ConfigReaderError::configurationNotFound` (`SystemAO` → `firstConfiguration`).
  - Size/magic/version/CRC32/bounds mismatch → `ConfigReaderError::invalidFormat` (`SystemAO` → `firstConfiguration`).
  - Other NVS error → `ConfigReaderError::storageError` (`SystemAO` → `faulted` with retry; `initializeNvs()` retries until `ESP_OK`).
