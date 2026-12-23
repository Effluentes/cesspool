# Master OTA bench — ESP32, ESP-IDF 6.1.1

Use a **provisioned, recoverable lab board**, serial console and stable power. Keep a known-good
signed image and its matching bootloader and partition table for serial recovery. Do not use Wokwi,
a field device or a board whose security settings would need to change. No eFuse operations are
part of this procedure. Do not turn off security features on an existing device.

The downloader is **off by default**. No remote command, provisioning message, R&D flag, cloud URL
or Settings menu item can activate it. Rollback support and the bench downloader are separate:
the candidate needs rollback support, **not** the downloader.

## Prepare two images

1. Use the master target, the existing 4 MB `partitions.csv` and separate build directories/configs
   for the installer and candidate. Each **signed** app must fit one `0x1E0000` slot. Keep both
   images compatible with the same board, bootloader, storage and configuration. Do not migrate or
   erase NVS during the exercise: rollback changes the app slot, not stored data.
2. For **both** images, verify the effective `sdkconfig`, not just defaults:
   - `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y` (6.1.1). On SDKs with a confirmation choice,
     select `CONFIG_BOOTLOADER_APP_ROLLBACK_CONFIRM_BY_APP`, never automatic startup confirmation.
   - `CONFIG_SECURE_SIGNED_APPS_NO_SECURE_BOOT=y` and
     `CONFIG_SECURE_SIGNED_ON_UPDATE_NO_SECURE_BOOT=y`; verify `CONFIG_SECURE_SIGNED_ON_UPDATE=y`.
     Use the same authorized signing identity and chip-compatible signing scheme for both apps.
     Sign offline using the ESP-IDF signing procedure. Keep private keys outside this repository,
     build caches and firmware. Use only public verification material on the board.
   - Use a lab board without hardware Secure Boot, flash encryption or eFuse anti-rollback.
     Software signature checks protect updates, not physical flash access or version downgrades.
   - Require HTTPS, the ESP-IDF CA bundle and normal hostname verification. No insecure TLS options.
     Certificate date checks follow `CONFIG_MBEDTLS_HAVE_TIME_DATE`; 6.1.1 defaults to no date
     checks. This feature supplies no trusted clock. Where date checks are required, provide
     trusted time before downloading; do not bypass failures.
3. Build and sign the **candidate first**, with `CESSPOOL_BENCH_OTA=OFF`. Verify its target,
   signing identity, rollback configuration and version independently. Obtain the SHA-256 of the
   **complete signed app binary**, including padding and signature, from that trusted local artifact.
   Never take the expected digest from the download server. The app descriptor only checks project
   name and a different ELF digest; it cannot prove board compatibility or a newer version.
4. Host those exact bytes at a public `https://host/path` (port 443, at most 255 characters).
   Use a static HTTP 200 response with `Content-Length`, no redirects, chunked encoding, compression,
   credentials or query parameters. This public artifact fetch never uses device credentials.
5. Configure the **installer only** with these additional CMake arguments. Substitute the real public
   URL and trusted 64-digit hexadecimal digest:

   ```text
   -DCESSPOOL_BENCH_OTA=ON
   -DCESSPOOL_BENCH_OTA_URL=https://updates.example.org/master.bin
   -DCESSPOOL_BENCH_OTA_SHA256=<signed-app-sha256>
   ```

   Build and sign the installer. Serial-flash the matching rollback-enabled bootloader, partition
   table, initial OTA metadata and signed installer in `ota_0` using the IDF-generated offsets.
   An app-only flash does not enable bootloader rollback. Verify the running and selected slot
   agree and its state is `VALID`. Provision normally if needed, then reboot.

## Exercise the update

- Wait for Wi-Fi and `BENCH OTA armed` about ten seconds after startup. Press and release the
  physical **HOME** button three times within the 60-second window. There is one attempt per boot;
  no automatic retry. Only a confirmed installer can arm. Without the presses there is no fetch.
- A static worker verifies the current image as a rollback target, streams the inactive slot,
  checks the pinned digest and requires IDF signature verification before selection and restart.
  Measure RAM and stack margins: the worker reserves 12 KiB for the installer or 6 KiB for
  confirmation alone. TLS and IDF OTA allocate temporary resources outside actor steps.
  A failed transfer can overwrite the inactive slot; it must not select it.
- Expect `OTA pending local startup verification`, then `OTA image confirmed by local startup`.
  At ten seconds the worker requires successful input startup (last orchestration step), completion
  of a home-screen render after deferred configuration loading and the three-second QP transition,
  and no displayed error. Splash and first configuration alone do not qualify. The display port
  cannot prove that pixels lit up. Neither Wi-Fi connectivity nor a cloud response is required.
  Verify `VALID` and reboot again to check persistence.

## Negative checks and recovery

- Repeat with a redirect, invalid certificate, truncated body or wrong digest. The installer
  should remain selected. To isolate signature rejection, pin a deliberately wrong-signer test
  artifact's own digest on a separate installer; IDF must still reject the image.
- Reset during download: expect the installer. Reset **after** the candidate reports pending but
  **before** confirmation: expect bootloader rollback. With a candidate that fails local startup,
  expect explicit rejection and reboot to the known-good slot. Repeat with the access point
  switched off after selection to verify that local startup alone can confirm the candidate.
- On unreadable or inconsistent OTA metadata the app does not mark either slot. If IDF cannot
  roll back, the pending image is not force-confirmed and the worker does not loop resets.
  A hard hang still needs an external or watchdog reset. Inspect serial output and OTA metadata;
  recover via the known-good serial image set if necessary.
- Retire the installer after the exercise. Use a fresh build directory or explicitly set
  `CESSPOOL_BENCH_OTA=OFF`; CMake caches the opt-in and artifact settings.
