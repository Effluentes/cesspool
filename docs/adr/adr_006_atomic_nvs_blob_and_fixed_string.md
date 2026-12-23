# ADR-006: Zero-Heap `FixedString`, `constexpr` CRC32 Codec & Atomic NVS v5 Blob

- **Status:** Accepted
- **Date:** 2026-12-23
- **Context:** Previous `Configuration` used `std::string`, and `ConfigurationStore` allocated `std::vector<char>` while writing 4 separate NVS keys without integrity checks and permanently caching NVS init errors in a `static const`.
- **Decision:**
  1. Introduce `configuration::FixedString<Capacity>` (`ssid` max 32 B, `password` max 64 B) — trivially copyable, zero heap.
  2. Extract platform-agnostic `configuration::codec` (`ConfigurationCodec.hh`) with `constexpr` IEEE 802.3 CRC-32 (`static_assert` verified against `"123456789" == 0xCBF43926U`), `encode()`, and `decode()`.
  3. Persist configuration in NVS under a single atomic key `"cfg_blob"` (`magic=0x4353504C`, `schemaVersion=5`, `crc32`).
  4. Validate all fields via `configuration::isValid(...)` (`ConfigWriterError::INVALID_ARGUMENT`) and retry `initializeNvs()` until `ESP_OK`.
- **Consequences:**
  - Zero heap allocations in the configuration path.
  - Full host unit-testability of binary serialization and CRC32 corruption detection in Catch2.
  - Migration note: devices storing legacy v4 keys (`"wifi"`) will enter `firstConfiguration` after upgrade.
