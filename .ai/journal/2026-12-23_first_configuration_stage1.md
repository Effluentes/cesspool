# 2026-12-23 — First Configuration, Stage 1: Logic, Actors & Sandbox (uncommitted)

## Changes
- `packages/connectivity/provisioning`: GATT payload protocol, passkey, transport and entropy ports.
- `packages/connectivity/wifi`: asynchronous `WiFiListener`.
- `packages/cloud/configuration_sync`: `HttpsClient` and `PayloadCodec` ports, `BinaryPayloadCodec`, `ResponseFormatDecorator`.
- `ProvisioningAO` and `WiFiAO` implemented, `CloudSyncAO` added, all wired in `SystemOrchestrator` through `ConnectivityPorts`.
- `SystemAO`: two-phase credential commit, connects Wi-Fi on boot, skips flash writes for unchanged settings.
- `DisplayAO`: live setup status with passkey, new `deviceClaim` state.
- `bus::tryPost`, `ExponentialBackoff`, compile-time timer range check in `toQpTicks`.
- `sandbox/first_configuration`: virtual devices, five scenarios, Catch2 suite.
- `main.cc` uses null connectivity adapters until stage 2.
- ADR-009 and ADR-010.

## Verification
- Not built and not run (repository rule: no unsolicited builds). `ReadLints` reported no errors, which does not replace a compilation.

## Next step
- Run `sandbox/first_configuration/run_sandbox.sh`, `runtime/actors/system_ao/tests/run_host_tests.sh` and `idf.py build`.
- Stage 2: NimBLE, `esp_wifi` and `esp_http_client` adapters, 4 MB partition table, `sdkconfig.defaults`, secure entropy before pairing, device credential for the backend.
