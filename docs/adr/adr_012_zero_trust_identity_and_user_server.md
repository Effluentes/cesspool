# ADR-012: Zero-Trust Device Identity and User-Selected Server

- **Status:** Accepted
- **Date:** 2026-12-23
- **Context:** The project is open source, so every user may run a different server. The device ID is derived from the MAC address and is public, so it cannot prove identity. The owner requires a zero-trust policy: no network, server, phone or device is trusted because of where it is or what it claims to be.
- **Decision:**
  1. The phone may send a server address with the Wi-Fi credentials. An empty field selects `CONFIG_CESSPOOL_SERVER_URL`, which may be empty too; the device then works without a server. Users enter the base address, and the device appends `/api/v1/device/configuration`.
  2. The device generates its own 256-bit credential instead of receiving one. A token issued by the server would go to whoever first polls with a known device ID, which includes an impostor.
  3. The credential is replaced whenever the configured server address changes, so one server cannot impersonate the device at another. Changing only Wi-Fi keeps it. Factory reset erases it.
  4. The credential and address are persisted together with the Wi-Fi credentials in one atomic record (NVS schema v6). Without a stored credential the device never contacts a server.
  5. Provisioning protocol v2 adds `serverUrlLength` and `serverUrl`. Version 1 frames are rejected.

## Policy

| Boundary | Rule |
|---|---|
| Phone to device | LE Secure Connections with a random single-use passkey; every command is validated |
| Device to server | HTTPS only, server certificate verified, no redirects |
| Server to device | Every request is authenticated by the credential; no session is trusted |
| Server data | Size, CRC and value ranges are checked before `SystemAO` persists anything |
| Failure | Fail closed for the server, keep working locally |
| Secrets | Never logged, never shown, never sent to another host |

## Contract for server implementations

- `POST <base>/api/v1/device/configuration` with `Authorization: Bearer <64 lowercase hex digits>` and the body from ADR-010.
- Identify the device by the credential only. Store its SHA-256 hash, not the value. Treat `deviceId` as a display label.
- An unknown credential is a new unclaimed device: answer `awaitingClaim` with a random, expiring claim code bound to that credential hash. Limit the rate of claim attempts.
- Bind the account to the credential hash when the user enters the code. Revoking a device means forgetting its hash; it then shows a new claim code.
- Answer anything invalid with a non-200 status. The device backs off and retries.

## Wire and storage formats

- **Provisioning command v2:** `version(1)=2 opcode(1)=1 requestId(1) ssidLength(1) passwordLength(1) serverUrlLength(1) ssid password serverUrl`
- **NVS v6:** the v5 payload, with the reserved byte now `serverUrlLength`, followed by `serverUrl[128]` and `deviceCredential[32]`, then CRC-32. A valid v5 record is migrated on read; `SystemAO` then generates and stores the missing credential.

- **Consequences:** Self-hosted servers need a certificate from a public CA, for example Let's Encrypt. Self-signed certificates and plain HTTP do not work. Changing the server requires claiming the device again.
- **Not covered yet:**
  - NVS is not encrypted, so someone with physical access can read Wi-Fi credentials and the device credential. Flash encryption and secure boot close this gap but burn eFuses permanently, so they need a separate decision.
  - Certificate expiry is not checked until the device has trusted time.
  - The credential is not rotated periodically.
