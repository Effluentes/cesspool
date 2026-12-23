# ADR-019: Module Names Describe Their Content

- **Status:** Accepted
- **Date:** 2026-12-23
- **Context:** The layers were clear, but several directory names were not: `configuration/configuration` repeated itself, `cloud/configuration_sync` also contained claiming, flags and the log endpoint, `actors/common` could contain anything, and `composite_root` was not the composition root. The device ID and the device credential lived in two packages. Namespaces followed the directories only sometimes.
- **Decision:**

  | Before | Now |
  |---|---|
  | `packages/configuration/configuration` | `packages/configuration/settings` |
  | `packages/cloud/configuration_sync` | `packages/cloud/device_api` |
  | device ID in `cloud`, credential in `configuration` | `packages/device/identity` |
  | `packages/device/lifecycle` | `packages/device/restart` |
  | `packages/connectivity/backoff` | `packages/foundation/core` |
  | `BenchText.hh` in `packages/monitoring/level` | `packages/monitoring/bench` |
  | `runtime/actors/common` | `runtime/actors/messaging` |
  | `runtime/composite_root` | `runtime/application` |
  | `platforms/esp32/configuration/configuration` | `platforms/esp32/configuration/configuration_store` |

  - Code in `packages/<package>/<module>/` lives in namespace `<package>::<module>`. `tools/check_architecture.py` checks it.
  - `runtime/` keeps two namespaces, `runtime::actors` and `runtime::application`, because an actor library contains a single class. Adapters keep `esp32::<package>`.
- **Consequences:** Names only: behavior, wire formats and the NVS record are unchanged. Older ADRs and journal entries keep the old paths.
