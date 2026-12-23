# 02. `SystemAO` State Machine

Files: `runtime/actors/system_ao/include/runtime/actors/system_ao/SystemAO.hh`, `runtime/actors/system_ao/src/SystemAO.cc`.

- **Subscriptions:** `CONFIG_CHANGED_SIG`, `SYSTEM_RESET_REQ_SIG`, `FACTORY_RESET_REQ_SIG`, `WIFI_CREDENTIALS_VERIFIED_SIG`, `PROVISIONING_DONE_SIG`, `PROVISIONING_FAILED_SIG`, `PROVISIONING_CANCELLED_SIG`
- **Timers (`toQpTicks`, `1 tick = 1 ms`):**
  - `configLoadTimer_` — `1ms` (`CONFIG_LOAD_REQ_SIG`)
  - `retryTimer_` — `2s` in `faulted`, `200ms` in `rebooting` (`RETRY_TIMEOUT_SIG`)
  - `operationalStableTimer_` — `10s` in `operational` (`OPERATIONAL_STABLE_SIG`)

## State Transition Diagram

```mermaid
stateDiagram-v2
    [*] --> alive

    state alive {
        [*] --> initializing

        state initializing {
            [*] --> readingConfig
            readingConfig --> operational : CONFIG_LOAD_REQ_SIG [activated] / publish CONFIG_LOADED_SIG
            readingConfig --> firstConfiguration : CONFIG_LOAD_REQ_SIG [unavailable / empty SSID]
            firstConfiguration --> operational : PROVISIONING_DONE_SIG [activated] / publish CONFIG_LOADED_SIG
        }

        operational --> operational : CONFIG_CHANGED_SIG [valid & write OK] / write NVS, publish CONFIG_LOADED_SIG
        operational --> operational : OPERATIONAL_STABLE_SIG (10s) / retryAttempts_=0, warning=false
    }

    alive --> faulted : FAULT_RAISED_SIG [Critical]
    alive --> rebooting : SYSTEM_RESET_REQ_SIG

    faulted --> alive : RETRY_TIMEOUT_SIG (2s) [recoverable && retryAttempts_ < 3] / ++retryAttempts_
    faulted --> rebooting : SYSTEM_RESET_REQ_SIG [unrecoverable || retryAttempts_ >= 3]

    rebooting --> [*] : RETRY_TIMEOUT_SIG (200ms) / systemRestart_.restart()
```

## Transition Table

| State | Superstate | Event / Guard | Action | Target State |
|---|---|---|---|---|
| `initial` | — | startup | subscribe `CONFIG_CHANGED_SIG`, `SYSTEM_RESET_REQ_SIG` | `alive` |
| `alive` | `top` | `Q_INIT_SIG` | — | `initializing` |
| `alive` | `top` | `FAULT_RAISED_SIG` (`Warning`) | `warningFaultActive_ = true` | `alive` |
| `alive` | `top` | `FAULT_RAISED_SIG` (`Critical`) | store `faultCode_`, `faultRecoverable_` | `faulted` |
| `alive` | `top` | `SYSTEM_RESET_REQ_SIG` | — | `rebooting` |
| `initializing` | `alive` | `Q_INIT_SIG` | — | `readingConfig` |
| `readingConfig` | `initializing` | `Q_ENTRY_SIG` | arm `configLoadTimer_` (`1ms`) | — |
| `readingConfig` | `initializing` | `CONFIG_LOAD_REQ_SIG` → OK & `!ssid.empty()` | `bus::publish<CONFIG_LOADED_SIG>`, `bus::post<WIFI_CONNECT_REQ_SIG>` | `operational` |
| `readingConfig` | `initializing` | `CONFIG_LOAD_REQ_SIG` → missing / invalid / empty SSID | log | `firstConfiguration` |
| `readingConfig` | `initializing` | `CONFIG_LOAD_REQ_SIG` → `STORAGE_ERROR` | `raiseCriticalFault(0x1003, true)` | (→ `faulted`) |
| `alive` | `top` | `WIFI_CREDENTIALS_VERIFIED_SIG` | persist Wi-Fi, reply `WIFI_CREDENTIALS_STORED_SIG` or `WIFI_CREDENTIALS_STORE_FAILED_SIG` | — |
| `firstConfiguration` | `initializing` | `Q_ENTRY_SIG` | `bus::publish<DISPLAY_SHOW_FIRST_CONFIGURATION_SIG>`, `bus::post<CONFIGURATION_MISSING_SIG>` | — |
| `firstConfiguration` | `initializing` | `PROVISIONING_DONE_SIG` → OK | `bus::publish<CONFIG_LOADED_SIG>` | `operational` |
| `firstConfiguration` | `initializing` | `PROVISIONING_DONE_SIG` → error | `raiseCriticalFault(0x1001/0x1003, true)` | (→ `faulted`) |
| `firstConfiguration` | `initializing` | `PROVISIONING_FAILED/CANCELLED_SIG` | `raiseCriticalFault(0x1002, true)` | (→ `faulted`) |
| `operational` | `alive` | `Q_ENTRY_SIG` | arm `operationalStableTimer_` (`10s`) | — |
| `operational` | `alive` | `OPERATIONAL_STABLE_SIG` | `retryAttempts_ = 0`, `warningFaultActive_ = false` | `operational` |
| `operational` | `alive` | `CONFIG_CHANGED_SIG` → valid & write OK | persist NVS + `bus::publish<CONFIG_LOADED_SIG>` | `operational` |
| `operational` | `alive` | `CONFIG_CHANGED_SIG` → write fail | `raiseCriticalFault(0x1003, true)` | (→ `faulted`) |
| `operational` | `alive` | `CONFIG_CHANGED_SIG` → unchanged | `bus::publish<CONFIG_LOADED_SIG>` without a flash write | `operational` |
| `operational` | `alive` | `RECONFIGURE_REQ_SIG` | `bus::post<PROVISIONING_RECONFIGURE_SIG>` | `operational` |
| `operational` | `alive` | `PROVISIONING_FAILED/CANCELLED_SIG` | `bus::post<WIFI_CONNECT_REQ_SIG>` with stored credentials | `operational` |
| `faulted` | `top` | `Q_ENTRY_SIG` (`recoverable && retry < 3`) | arm `retryTimer_` (`2s`) | — |
| `faulted` | `top` | `Q_ENTRY_SIG` (otherwise) | `bus::post<SYSTEM_RESET_REQ_SIG>` | (→ `rebooting`) |
| `faulted` | `top` | `RETRY_TIMEOUT_SIG` | `++retryAttempts_` | `alive` |
| `rebooting` | `top` | `Q_ENTRY_SIG` | arm `retryTimer_` (`200ms`) | — |
| `rebooting` | `top` | `RETRY_TIMEOUT_SIG` | `systemRestart_.restart()` | MCU reset |
