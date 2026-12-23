# 2026-12-23 — User-Selected Server & Zero-Trust Device Identity (uncommitted)

## Changes
- Optional server address in the provisioning command (protocol v2), validated by `configuration::isValidServerUrl`.
- NVS schema v6 with `serverUrl` and `deviceCredential`; v5 records are migrated.
- `SystemAO` generates a credential per server and publishes `SERVER_SELECTED_SIG`; `CloudSyncAO` sends it as `Authorization: Bearer`.
- `CESSPOOL_SERVER_URL` moved to `cesspool/master/Kconfig` and is now only the default.
- Sandbox server authenticates by credential; new tests for server selection, impostors, credential lifetime and schema migration.
- ADR-012.

## Verification
- Stage 2, before this change: the user's `idf.py build` succeeded (`cesspool.bin` 1,067,408 bytes).
- This change: not built, not tested. Host tests and sandbox have not been run yet.

## Next step
- Build, run host tests and sandbox, test on hardware.
- Decide on flash encryption and secure boot.
