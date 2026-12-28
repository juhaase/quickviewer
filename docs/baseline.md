# Windows baseline

Use the [verification commands](verification.md) from the repository root.
Keep the ignored build directories with their run records. All identifiers
below are relative to `build/`. The observations are from 2026-12-28.

## Starting point and coverage

- The checkout was clean at `5d8e1ab`. Only the plan differs from the
  development starting point `b69cb43`. Ten of fourteen submodules were
  initialized. Each `run.json` includes the Git revisions and tool versions.
- Windows 11 Pro x64 build 26300, Ryzen 9 9950X3D, 32 logical processors,
  98,130,280 KiB usable memory, RTX 4090 (32.0.16.2147), 3840 × 1600 at
  96 DPI. The initial kit was MSVC 19.44.35230, Windows SDK 10.0.19041.0,
  Qt 6.9.0, qmake, nmake and NSIS 3.12. The original build used 7-Zip
  19.00 during development and 26.06 for packaging.
- Release, Debug and Release without JXL or HEIF built in separate empty
  directories (`p0-rel`, `p0-debug`, `p0-min`). The enabled Qt suites passed
  in both configurations and against the staged files. The minimal build
  ran the archive suite and reported two intentional exclusions. Removing
  the required JXL plugin in a test copy failed verification as expected.
- Reviewed the Unix and macOS qmake paths, including AppImage, app bundle,
  pkg-config, platform-specific 7-Zip and Luminor linkage. The supplied
  Linux and macOS Luminor objects are x64. No matching native hosts were
  available for build or runtime checks. Windows x86, MinGW and the optional
  private Qt OpenGL path are also unverified. Keep these limitations visible
  when changing dependencies.

## Catalog failures and recovery

The twelve-cover test uses three threads so some jobs must wait. Each cover
must match its original directory. Crash receipts are intentionally retained.

| Run | Observation |
| --- | --- |
| `p0-clean/runs/20261228T1449004574014Z` | Heap corruption during catalog creation. Queued work captured short-lived variables. `a27c061` gives each job its arguments and serializes progress updates. |
| `p0-clean/runs/20261228T1450288405929Z` and `p0-debug/runs/20261228T1450493351176Z` | Twelve Release and three Debug viewer processes passed after that fix. |
| `baseline/runs/20261228T1515578090591Z` | A later staged run still crashed in the catalog test. Another twelve runs passed, so short green runs alone were inconclusive. |
| `baseline/runs/20261228T1517520624672Z` | The new format test failed before any worker called `isImageFile`. Concurrent first calls could mutate shared lists. |
| `baseline/runs/20261228T1518392562753Z` | Thirty consecutive staged viewer tests passed with immutable, independently initialized format lists (`5b46622`). |

## Workload

The first measured run is `baseline/runs/20261228T1500360376025Z`.
The two extended runs in `baseline/runs/20261228T1506105651907Z` covered
7,600 forward and reverse turns. Use the corrected run below for comparisons.
Each launched process has a new portable profile. The OS disk cache was
uncontrolled. CPU load before repeat runs in the first measurement ranged
from 93% to 98%. These results characterize a busy host.

The optional local collection contained PNGs. Three 2980 × 4160 images
were paired with lossless JXL encodings made with cjxl 0.13.0
(`-d 0 -e 3 --num_threads=4`). Their normalized pixels matched.
The private originals and encodings stay outside Git. The default generated
collection, Qt test fixtures and downloaded codec samples run without them.

The clean corrected build is `baseline-fixed/runs/20261228T1521525427662Z`.
Six viewer processes passed. The first run is separate from the following
five. Reproduce the summary from the raw records with

```powershell
$run = 'build/baseline-fixed/runs/20261228T1521525427662Z'
& ./scripts/measure-viewer.ps1 -RunDir $run | Where-Object Metric -like 'repeat.*'
```

The corrected installer is under `baseline-fixed/dist/`. See
`package-checks/20261228T1527138600607Z/package.json` for hashes and
four successful launches. All 110 staged files matched the extracted payload.

Use `baseline-fixed/runs/20261228T1531122179894Z` as the staged reference
for dependency updates. It adds the icon and bitmap fixtures and alternates
the packaged files with the original build directory over six pairs. The
reader reported identical pixels. Omitting the optional workload in a
negative test correctly stopped the comparison before the first launch.

## Installer checks

The published 1.3.0 payload (`d73c3b1`) was extracted from
`rel130/public-check/` and verified against SHA-256
`519EFCCBAD60D20849B9E2AFAFB88C39EAF76B32CE042AC82E64AC730BFEADFD`.
The development installer is separate. Its runtime check uses the exact
payload and records every staged file in `package-checks/`.

For installer logic, test copies of the NSIS script redirected paths,
shortcuts and registry keys to disposable targets. These used synthetic
profiles in `installer-scope/` and a standard user token.

- Simulated absent, 1.2.8 machine, 1.3.0 user and dual registrations.
  Defaults were local, machine, local and local respectively. Explicit
  silent scope selection worked and unelevated `/S /AllUsers` failed safely.
- Upgraded the extracted 1.3.0 files with a synthetic registration.
  Preserved the registered directory, INIs and catalog. A separate empty
  install imported the two settings files. Declining left the source intact.
- Verified keep by default, reset, backup of both INIs and catalog with
  its write-ahead log, byte-for-byte restoration to a copy, locked-file
  rollback, persistence across the next upgrade and uninstall retention.
- Exercised the two-process all-users handoff without elevation. A real
  1.2.x installation, UAC acceptance, denial, alternate administrator,
  cross-account separation and a developer-free Windows system remain
  [release checks](../plans/modernization.md#6-validate-and-prepare-a-release).
  Do not run these scenarios against a developer's real installations.
