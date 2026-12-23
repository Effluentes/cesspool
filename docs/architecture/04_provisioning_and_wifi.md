# 04. First Configuration, `WiFiAO`, `CloudSyncAO` & Type-Safe Event Bus

> Synced: `2026-12-23`. Decisions: [ADR-009](../adr/adr_009_first_configuration_provisioning.md), [ADR-010](../adr/adr_010_cloud_configuration_sync.md), [ADR-012](../adr/adr_012_zero_trust_identity_and_user_server.md).

**Status:** Actors, protocols, a component test and ESP32 adapters are written; not tested on hardware yet. Without a server address the device runs locally only.

## 1. End-to-End Flow

```mermaid
sequenceDiagram
    participant Phone
    participant Prov as ProvisioningAO
    participant WiFi as WiFiAO
    participant Sys as SystemAO
    participant Cloud as CloudSyncAO
    participant Server

    Sys->>Prov: CONFIGURATION_MISSING_SIG
    Prov->>Phone: advertise, passkey on display
    Phone->>Prov: pair, send SSID, password and optional server
    Prov->>WiFi: WIFI_CONNECT_REQ_SIG (verification)
    WiFi-->>Prov: WIFI_VERIFICATION_RESULT_SIG
    Prov->>Sys: WIFI_CREDENTIALS_VERIFIED_SIG
    Sys-->>Prov: WIFI_CREDENTIALS_STORED_SIG
    Prov-->>Phone: status completed, then Bluetooth off
    Prov->>Sys: PROVISIONING_DONE_SIG
    Sys->>Cloud: SERVER_SELECTED_SIG, then CONFIG_LOADED_SIG
    Cloud->>Server: HTTPS request with device credential
    Server-->>Cloud: claim code, later settings
    Cloud->>Sys: CONFIG_CHANGED_SIG
```

## 2. `ProvisioningAO`

```mermaid
stateDiagram-v2
    [*] --> idle
    idle --> active : CONFIGURATION_MISSING / RECONFIGURE
    state active {
        [*] --> advertising
        [*] --> unavailable : transport start failed
        advertising --> awaitingCredentials : peer paired
        awaitingCredentials --> verifying : command
        verifying --> saving : link verified
        verifying --> awaitingCredentials : failed
        saving --> completing : stored
        saving --> awaitingCredentials : storage failure
    }
    active --> unavailable : transport failed
    unavailable --> active : 10 s
    active --> active : pairing failed or 5 min window (new passkey)
    completing --> idle : 2 s / publish PROVISIONING_DONE
```

- Losing Bluetooth during `verifying` or `saving` does not abort the attempt.
- In a reconfiguration session the expired window publishes `PROVISIONING_CANCELLED_SIG`, and `SystemAO` restores the stored network. No UI triggers `RECONFIGURE_REQ_SIG` yet.

## 3. `WiFiAO`

States: `operational { off, stationMode { connecting, backoff, connected } }`.

- `verification` mode: two attempts, then `WIFI_VERIFICATION_RESULT_SIG` and `off`. Success switches to `persistent`.
- `persistent` mode: reconnects forever, backoff 1 s to 60 s with jitter.
- `connected` publishes `NET_LINK_UP_SIG` on entry and `NET_LINK_DOWN_SIG` on exit.

## 4. `CloudSyncAO`

States: `supervising { offline, online { fetching, waiting } }`. Goes `online` when the link is up, a configuration is loaded, and both a server address and a device credential exist. The server sets the poll interval (clamped to 2 s..1 h).

## 5. Type-Safe Event Bus (`EventBus.hh` & `Events.hh`)

`EventTraits<Sig>` binds every signal to its payload type at compile time:
- `bus::publish<Sig>`, `bus::post<Sig>`, `bus::subscribe<Sig>` for events inside the actor system.
- `bus::tryPost<Sig>` for driver callbacks: drops the event instead of asserting.

| Signal | Sender | Receiver | Payload |
|---|---|---|---|
| `CONFIG_LOAD_REQ_SIG` | `SystemAO::configLoadTimer_` | `SystemAO` | `QP::QEvt` |
| `CONFIG_LOADED_SIG` | `SystemAO` | `DisplayAO`, `CloudSyncAO` | `PreferencesEvt` |
| `CONFIG_CHANGED_SIG` | `DisplayAO`, `CloudSyncAO` | `SystemAO` | `PreferencesEvt` |
| `CONFIGURATION_MISSING_SIG`, `PROVISIONING_RECONFIGURE_SIG` | `SystemAO` | `ProvisioningAO` | `QP::QEvt` |
| `PROVISIONING_DONE_SIG`, `PROVISIONING_CANCELLED_SIG` | `ProvisioningAO` | `SystemAO` | `QP::QEvt` |
| `PROVISIONING_COMMAND_SIG` | transport callback | `ProvisioningAO` | `ProvisioningCommandEvt` |
| `PROVISIONING_COMMAND_REJECTED_SIG` | transport callback | `ProvisioningAO` | `ProvisioningRejectedEvt` |
| `WIFI_CREDENTIALS_VERIFIED_SIG` | `ProvisioningAO` | `SystemAO` | `ProvisionedNetworkEvt` |
| `SERVER_SELECTED_SIG` | `SystemAO` | `CloudSyncAO` | `ServerSelectedEvt` |
| `WIFI_CREDENTIALS_STORED_SIG`, `WIFI_CREDENTIALS_STORE_FAILED_SIG` | `SystemAO` | `ProvisioningAO` | `QP::QEvt` |
| `WIFI_CONNECT_REQ_SIG` | `SystemAO`, `ProvisioningAO` | `WiFiAO` | `WifiConnectEvt` |
| `WIFI_LINK_LOST_SIG` | driver callback | `WiFiAO` | `WifiLinkLostEvt` |
| `WIFI_VERIFICATION_RESULT_SIG` | `WiFiAO` | `ProvisioningAO` | `WifiVerificationEvt` |
| `NET_LINK_UP_SIG`, `NET_LINK_DOWN_SIG` | `WiFiAO` | `CloudSyncAO` | `QP::QEvt` |
| `CLOUD_RESPONSE_SIG` | network callback | `CloudSyncAO` | `CloudResponseEvt` |
| `DISPLAY_PROVISIONING_STATUS_SIG` | `ProvisioningAO` | `DisplayAO` | `ProvisioningViewEvt` |
| `DISPLAY_DEVICE_CLAIM_SIG` | `CloudSyncAO` | `DisplayAO` | `DeviceClaimEvt` |
| `DISPLAY_DEVICE_CLAIMED_SIG` | `CloudSyncAO` | `DisplayAO` | `QP::QEvt` |
| `FAULT_RAISED_SIG` | `SystemAO` | `SystemAO` | `FaultRaisedEvt` |
| `SYSTEM_RESET_REQ_SIG`, `FACTORY_RESET_REQ_SIG` | `DisplayAO`, `SystemAO` | `SystemAO` | `QP::QEvt` |

Static QP event pools in `App.hh`: `32 × sizeof(QP::QEvt)` and `16 × sizeof(LargestEvt)`.

## 6. ESP32 Adapters (`platforms/esp32/`)

| Component | Port | Threads |
|---|---|---|
| `connectivity/ble_provisioning` | `ProvisioningTransport` | worker task for stack start/stop, NimBLE host task for callbacks |
| `connectivity/simulated_provisioning` | `ProvisioningTransport` | simulated phone on the `esp_timer` task; Wokwi builds only (ADR-013) |
| `connectivity/wifi_station` | `WiFi` | calls from `WiFiAO`, results from the system event task |
| `cloud/https_client` | `HttpsClient` | worker task for the blocking exchange |
| `device` | `SystemRestart`, hardware address, crash record | caller |
| `human_machine_interface/input` | `InputDevice` | GPIO interrupt for the encoder, listener on the `esp_timer` task |
| `security/secure_entropy` | `EntropySource` | any task; `init()` once before radios start |

## 7. Component Test (`cesspool/master/tests/sct/first_configuration/`)

Runs the production `App`, `SystemOrchestrator` and all actors on a PC against a virtual phone, access point, server and storage in deterministic virtual time. Only `main.cc` and `platforms/` are replaced (ADR-014).

- `idf.py host_tests` runs it together with the other host tests; `cmake --build build/host-tests --target check_sct` runs only this level.
- `./build/host-tests/bin/first_configuration_scenarios wrong-password` prints the timeline of one scenario. Others: `happy-path`, `bluetooth-drop`, `server-outage`, `corrupted-response`. Build it with `cmake --build build/host-tests --target first_configuration_scenarios`.
- QP keeps process-wide state: one `World` per process.
