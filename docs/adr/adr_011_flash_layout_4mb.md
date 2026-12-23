# ADR-011: 4 MB Flash Layout with Two OTA Slots and Versioned `sdkconfig.defaults`

- **Status:** Accepted
- **Date:** 2026-12-23
- **Context:** Bluetooth, Wi-Fi and TLS are not expected to fit the previous 1 MB application partition. `sdkconfig` is not versioned, so required options were not reproducible.
- **Decision:**
  1. `partitions.csv`: two 1.875 MB slots (`ota_0`, `ota_1`) and `otadata` at the end of flash.
  2. `nvs` and `phy_init` keep their previous offsets and sizes, so stored configuration survives the migration.
  3. Required options live in `sdkconfig.defaults`.
- **Consequences:** Boards need at least 4 MB of flash. `sdkconfig.defaults` does not override an existing `sdkconfig`; move the old file away once after pulling this change. OTA itself is not implemented.
