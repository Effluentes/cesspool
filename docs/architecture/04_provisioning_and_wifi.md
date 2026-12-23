# 04. `ProvisioningAO`, `WiFiAO` & Type-Safe Event Bus

## 1. `ProvisioningAO` (Stub)
- Files: `runtime/actors/provisioning_ao/`
- Started in `SystemOrchestrator` (priority `3`, queue `8`, stack `2048 B`), not yet triggered (BLE calls in `SystemAO.cc` are commented TODOs).
- States: `initial -> idle`, on `CONFIGURATION_MISSING_SIG` / `PROVISIONING_RECONFIGURE_SIG` → `provisioning`.

## 2. `WiFiAO` (HSM Skeleton, Not Yet Wired)
- Files: `runtime/actors/wifi_ao/`
- Compiled as a module, not yet instantiated in `SystemOrchestrator`.
- State hierarchy:
  - `operational`:
    - `off` (initial) → `WIFI_INITIALIZE_SIG` → `initializing`
    - `initializing` → `stationMode` | `provisioning` | `off` (timeout)
    - `provisioning` → `stationMode` (`WIFI_CREDENTIALS_RECEIVED_SIG`) | `off` (timeout)
    - `stationMode`:
      - `disconnected` → `WIFI_RETRY_TIMEOUT_SIG` → `connecting`
      - `connecting` (`scanning` → `associating` → `acquiringIp`)
      - `connected` (`Q_ENTRY`: `bus::publish<NET_LINK_UP_SIG>`, `Q_EXIT`: `bus::publish<NET_LINK_DOWN_SIG>`) → `healthy <-> degraded`
- Missing: timers and an ESP32 adapter implementing `connectivity::interface::WiFi`.

## 3. Type-Safe Event Bus (`EventBus.hh` & `Events.hh`)

`runtime/actors/common/include/runtime/actors/common/EventBus.hh` binds every `Signals` enumerator to its exact event payload type via `EventTraits<Sig>`, preventing mismatched `Q_EVT_CAST` undefined behavior at compile time:
- `bus::publish<Sig>(sender)` / `bus::publish<Sig>(sender, initializer)`
- `bus::post<Sig>(target, sender)` / `bus::post<Sig>(target, sender, initializer)`
- `bus::subscribe<Sig>(actor)`

| Signal | Sender | Delivery | Subscribers / Target | Payload Type |
|---|---|---|---|---|
| `CONFIG_LOAD_REQ_SIG` | `SystemAO::configLoadTimer_` | `QTimeEvt` | `SystemAO` | `QP::QEvt` |
| `CONFIG_LOADED_SIG` | `SystemAO` | `bus::publish` | `DisplayAO` | `ConfigurationSettingsEvt` |
| `CONFIG_CHANGED_SIG` | `DisplayAO` | `bus::publish` | `SystemAO` | `ConfigurationSettingsEvt` |
| `DISPLAY_SHOW_FIRST_CONFIGURATION_SIG` | `SystemAO` | `bus::publish` | `DisplayAO` | `QP::QEvt` |
| `DISPLAY_SHOW_ERROR_SIG` | `SystemAO` | `bus::publish` | `DisplayAO` | `QP::QEvt` |
| `DISPLAY_SHOW_MENU_SIG` | — | `bus::publish` | `DisplayAO` | `QP::QEvt` |
| `FAULT_RAISED_SIG` | `SystemAO` | `bus::post` | `SystemAO` | `FaultRaisedEvt` |
| `SYSTEM_RESET_REQ_SIG` | `SystemAO` / `DisplayAO` | `bus::post` / `bus::publish` | `SystemAO` | `QP::QEvt` |
| `RETRY_TIMEOUT_SIG` | `SystemAO::retryTimer_` | `QTimeEvt` | `SystemAO` | `QP::QEvt` |
| `OPERATIONAL_STABLE_SIG` | `SystemAO::operationalStableTimer_` | `QTimeEvt` | `SystemAO` | `QP::QEvt` |
| `TRANSITION_TIMEOUT_SIG` | `DisplayAO::transitionTimer_` | `QTimeEvt` | `DisplayAO` | `QP::QEvt` |
| `DISPLAY_INPUT_POLL_SIG` | `DisplayAO::inputTimer_` | `QTimeEvt` | `DisplayAO` | `QP::QEvt` |
| `SCREENSAVER_TIMEOUT_SIG` | `DisplayAO::screensaverTimer_` | `QTimeEvt` | `DisplayAO` | `QP::QEvt` |
| `NET_LINK_UP_SIG` / `NET_LINK_DOWN_SIG` | `WiFiAO` (unwired) | `bus::publish` | none | `QP::QEvt` |

Static QP event pools in `App.hh`:
- `smallPoolSto_`: `32 × sizeof(QP::QEvt)`
- `mediumPoolSto_`: `16 × sizeof(LargestEvt)`
