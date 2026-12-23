# 2026-12-23 — First Configuration, Stage 2: ESP32 Adapters (uncommitted)

## Changes
- `BleProvisioningTransport` (NimBLE), `WiFiStation` (`esp_wifi`), `EspHttpsClient` (`esp_http_client`), `SecureEntropy`; null adapters removed from `cesspool/master`.
- `ProvisioningTransportListener::onTransportFailed()` and `PROVISIONING_TRANSPORT_FAILED_SIG` for late transport failures, two new sandbox tests.
- `partitions.csv` (4 MB, two slots), `sdkconfig.defaults`, `CONFIG_CESSPOOL_SERVER_URL`.
- ADR-009 and ADR-010 extended, ADR-011 added.

## Verification
- Stage 1: the user's `idf.py build` succeeded. Host tests and sandbox were not run.
- Stage 2: not built, not tested on hardware.

## Next step
- Move the old `sdkconfig` away, build, run the sandbox and host tests, then pair with nRF Connect on a real board.
- Decide on the per-device backend credential (NVS schema v6).
