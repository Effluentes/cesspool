# Q4 release evidence lab

Run from the repository root in the project's activated ESP-IDF 6.1.1 environment.
Use a fresh trusted checkout, the existing C++26 host toolchain, Git, CMake/CTest
and the IDF Python environment. The collector uses the standard library and the
existing tools; it does not install software, sign, flash, publish or submit reports.
FetchContent may need network access on the first build. Do not use production
credentials in tests. Choose a **new** output directory under ignored `build/`
or outside the checkout for every invocation.

## CI entry points

For a host-only job:

```sh
python tools/release_evidence.py host --out build/evidence/host
```

This configures `tests/`, builds the host programs and runs all registered CTest
cases (UT, MT, SCT and architecture checks). `host.xml` is JUnit evidence.
The collector requires a nonempty level telemetry regression and checks every
`LevelTests` case and named telemetry/replay case against the passing results.
It also requires layering, log retry and loss accounting, upload opt-in and
configuration sync after a refused upload. If a required case is renamed,
review its replacement before updating the names in `host_checks`.

For a release job, first build the real master firmware in a clean build directory
and obtain its **signed application** from the approved signing process. The
default development configuration is not proof of signing. Supply an independently
trusted public PEM, never a signing key. For example, after signing externally:

```sh
python tools/release_evidence.py release \
  --build-dir build \
  --signed-app /artifacts/cesspool-signed.bin \
  --public-key /trusted/firmware-public.pem \
  --out build/evidence/candidate
(cd build/evidence/candidate && sha256sum -c SHA256SUMS)
```

Omit `--signed-app` only when the IDF app binary itself is signed. The default
signature version is 2; use `--signature-version 1` only for a matching product.
For external signing, the payload must match the built app byte-for-byte except
for standard v2 sector padding. `espsecure verify-signature` checks the actual
archived binary. Check the recorded PEM digest against the approved key inventory.
This is not evidence that secure boot, device provisioning or OTA rollback works.

`release` repeats the host gate, then requires the IDF project description, CMake
metadata, SDK configuration, dependency lock, ELF, map, app, partition CSV and
clean QP/C++ Git checkout. It rejects simulator and slave builds. It runs `idf.py sbom-create`
and `idf.py size --format json2`; these actions may trigger an IDF rebuild.
If the hashed inputs or build outputs change, rebuild, sign and collect again.
Missing tools, missing/empty artifacts, signature failures and over-budget images
fail the job. Publish the output directory only on exit zero; keep failed job logs
private. No workflow or artifact store is configured by this script.

## Review and retain

- Match `manifest.json` to the approved source commit, version and target. It
  records UTC collection time, initial Git dirty state (including untracked files),
  tool and compiler versions, input digests, test count and signing evidence.
  A dirty checkout is recorded for lab work, **not** acceptable for promotion.
  Check the exact SDK and build configuration against the release policy.
- Keep `cesspool.spdx` **and** `qpcpp.json` together. IDF component discovery
  can miss FetchContent. The supplement always records the repository and full
  commit from `cmake/QpCpp.cmake` after checking the actual checkout, even if
  SPDX already mentions QP/C++. Review inventory completeness and license
  obligations separately; generation does not establish either.
- `firmware.sha256` covers `cesspool-signed.bin`, including padding and signature.
  The budget is the smallest OTA app slot in `partitions.csv`, not total flash.
  Both slots currently specify `0x1E0000` (1,966,080 bytes). The manifest reports
  actual signed bytes and remaining space, not a predicted image size.
- For the first accepted baseline retain `size.json`, the manifest and its
  checksums. On the next run add `--baseline /archive/previous/manifest.json`
  after verifying the previous bundle. Compare like-for-like SDK, flags, board
  and signing scheme. `delta_bytes` is candidate minus baseline for signed
  flash, static DRAM and IRAM. Review increases explicitly. No measurements or
  RAM thresholds are assumed; static layout cannot establish heap or stack
  headroom. Record those separately under representative hardware load.
- Archive the bundle, CI run identifier, review decision and signing provenance
  in access-controlled immutable storage. Retain the matching ELF and map for
  diagnostics by digest. `SHA256SUMS` detects changes but cannot authenticate
  itself. Protect the manifest/checksum set separately; inspect logs and SBOM
  for sensitive details before sharing.

## CRA support and reporting exercise

Use a simulated event and a private exercise log, not a live reporting portal.
Confirm product scope, applicable dates and responsibilities with the compliance
owner against [Regulation (EU) 2024/2847](https://eur-lex.europa.eu/eli/reg/2024/2847/oj),
especially Articles 13, 14 and 71. Article 14 applies from 11 September 2026;
general application starts 11 December 2027. This lab is not a conformity assessment.

1. Name the product owner, incident lead, deputy and monitored disclosure
   contact. Record affected models/regions, expected use, support start, end
   month/year and rationale. Plan at least five years unless expected use is
   shorter; document how customers learn the end date and receive fixes.
   Keep each security update available for at least ten years after issue or
   the remainder of the support period, whichever is longer.
2. Inject a fictional report at a recorded UTC awareness time. Retrieve the
   exact release by signed digest and component revision; list affected and
   unaffected versions with evidence. Decide separately whether this is an
   actively exploited vulnerability and/or a severe security incident.
3. Rehearse notifying the coordinating CSIRT and ENISA via the single
   reporting platform without undue delay. For each applicable category,
   draft the early warning within 24 hours and notification within 72 hours
   of awareness. Include impact, affected markets, mitigations and uncertainties.
   Draft user guidance and a safe update path without undue delay.
4. For active exploitation, schedule the final report within 14 days after
   a corrective or mitigating measure is available. For a severe incident,
   schedule it within one month after the incident notification. Record the
   cause, impact, response and remaining actions. Preserve mock timestamps,
   approvers, missed deadlines, owners and a retest date. Mark every draft
   **EXERCISE**; do not report a drill as a real event.
