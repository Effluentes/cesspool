# ADR-010: Server Configuration Sync over HTTPS with Decorated Payload Formats

- **Status:** Accepted
- **Date:** 2026-12-23
- **Context:** After joining Wi-Fi the device pulls the configuration the user edits on the server. The first format is binary, and more formats must be easy to add. The phone sends only Wi-Fi credentials, so the server needs another way to learn who owns the device.
- **Decision:**
  1. `CloudSyncAO` polls over HTTPS. The `HttpsClient` port moves bytes only; all protocol logic is platform-neutral.
  2. `PayloadCodec` is the format port and `BinaryPayloadCodec` the innermost implementation. Another response format is a `ResponseFormatDecorator`: it handles its own content type, becomes the preferred format, and forwards everything else to the wrapped codec.
  3. Ownership uses a claim code, similar to the OAuth 2.0 device authorization grant (RFC 8628): the server issues a short code, the display shows it, and the user enters it in their account.
  4. Settings are proposed through `CONFIG_CHANGED_SIG`. A revision counts as applied only after `SystemAO` confirms persistence with `CONFIG_LOADED_SIG`.
  5. Failures use exponential backoff with jitter (2 s to 5 min) and never affect Wi-Fi or local operation.
- **Wire format v1 (little-endian, `application/vnd.cesspool.config.v1`), extended by v2 in [ADR-015](./adr_015_rnd_flags_and_log_upload.md):**
  - Frame: `'C' 'S' version(1) type(1) payload crc32(4)`
  - Request: `knownRevision(4) deviceIdLength(1) deviceId`
  - Response: `kind(1) revision(4) pollSeconds(2) language(1) screensaverScreen(1) homeScreen(1) claimCodeLength(1) claimCode`
  - Server revisions start at 1. CRC-32 detects corruption only; authenticity comes from TLS.
- **Consequences:** The server is authoritative. Changes made on the device are not uploaded, and because the revision is not persisted, the server configuration is applied again after every boot.
- **ESP32 adapter:** `EspHttpsClient` runs `esp_http_client` on a private task, verifies the server with the built-in CA bundle, and refuses redirects and anything but `https://`. Certificate expiry is not checked, because the device has no trusted time yet.
- **Device authentication and server selection:** see [ADR-012](./adr_012_zero_trust_identity_and_user_server.md).
