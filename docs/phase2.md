# Phase 2 Windows review

Reviewed the [69 open issues](fixed-upstream-issues.md) and 161 comments on
2026-12-28 UTC. Sixteen reports have a verified fix. Fifteen map to passing
Qt tests and [#153](https://github.com/kanryu/quickviewer/issues/153) to
the full Windows `nmake install` packaging test. The ledger records a reason
for each remaining disposition. The follow-up review covered the
[tracked paths](#coverage-by-tracked-path) and found additional defects,
including incorrect progress, stale results and catalog consistency issues.

**Use the [corrected Windows reference](#corrected-windows-reference) for Phase 3.**
Run `QuickViewer/QuickViewer.exe` from `build/phase2-preview-5d0f85b81c58` on
the review machine. The `Reference` folder there contains the matching ZIP,
installer, checksums and copies of the independent build and package reports.
Public distribution is on hold for the
[release owner](archive-release-review.md#release-owner-follow-up).
The [open checks](#remaining-checks) include real system installs and upgrades.

## Corrected Windows reference

The Windows x64 engineering revision is `5d0f85b81c586b5f4c9ca489f4cdf485c848fc7a`. The
later [timing correction](#timing-correction) leaves the packaged application
unchanged. The Windows runner used the Qt
6.12.1 MSVC kit, twelve build jobs and disposable profiles. Commands,
host details, library paths, fixtures and results are in each
`run.json`. Run directories in the table are relative to `build/`.
For a full run, Qt Test counted 51 loader, 10 JPEG XL, 12 HEIF, 122
viewer and five single-instance passes including setup and cleanup.
The reduced configuration explicitly disables both codec suites.

| Verification | Evidence | Outcome |
| --- | --- | --- |
| Clean full Release | `p2ref/runs/20261229T0340211155726Z` | All enabled tests passed. The two missing-codec probes failed configuration as intended. |
| Overlapping launches | `p2ref/runs/20261229T0345348251365Z` | All 30 sets of file and activation requests passed. |
| Reduced Release | `p2minimal/runs/20261229T0307237612659Z`, repeated as `20261229T0349460794486Z` | Clean build then reconfigured with the final changes. 23 available image filters compared with 27 in full Release. |
| Debug | `p2debugfinal/runs/20261229T0312081291979Z`, repeated as `20261229T0353094284802Z` | Clean build then reconfigured and checked again after the diagnostic fixes. |
| Staged full Release | `p2ref/runs/20261229T0358234763460Z` | The same tests passed against the packaged runtime. |
| Installer file operations | `package-checks/20261229T0358027287199Z`, `file-checks/20261229T0358124841304Z` | All 189 files matched the extracted installer. Seven native Windows launch checks passed. Fresh and three upgrade cases passed installation and removal in disposable folders. |
| Independent source rebuild | `source-20261229T0359187904668Z` and the extracted tree’s `build/rel/runs/20261229T0405269459365Z`, `build/package-checks/20261229T0412505999825Z` | Verified the manifest, rebuilt the four SDKs and the full viewer, repeated all enabled tests, packaged it and repeated the file comparison and seven native launches. |

The staged run’s `viewer-1/shortcuts.json` preserved all 105 action bindings
from both earlier references. Ten additional folder actions had no default
binding. Inspected `viewer.png`, `dual.png` and `exif.png` for centering and
the page and status labels. For a 320 × 480 image with orientation 6 the
metadata pane reported the stored dimensions and the page showed 480 × 320.

The full Release packaging target produced an installer without installing
it on this host (`phase2/nmake.exe-20261229T0357113492539Z.log`). The NSIS
file checks used the actual earlier 1.3.0, 1.4.0 and 1.4.1 payloads.
An additional locked-file trial on the same installer
macros under `phase2/install-retry-20261229T0358481364549Z` verified failure,
retry, preservation of unrelated same-name files and retention of settings,
history and catalog data. It does not establish transactional rollback.

The private [source export](distribution.md) for the independent rebuild was
`QuickViewer-5d0f85b81c58-source.zip`. It included 5,946 files plus its manifest and
18 submodule revisions including nested modules. All ten SDK DLLs matched
across the two builds. Of the 189 staged files, 184 had identical hashes.
The viewer, association helper, QSVGNative0, qheif and qjxl had the same
sizes and different file hashes. All 12 decode hashes, 12 resize outputs,
three adjustments, three screenshots and the shortcut file
matched between the staging and clean rebuild tests.
Use the following SHA-256 values for the private copies from the clean rebuild.

| File | SHA-256 |
| --- | --- |
| Matching source ZIP | `2bccf84552d10770384fb8cd5d3da8bccf6c4e8937c2a97ef919db6d81d08d17` |
| Rebuilt Windows installer | `64566b0ba12024d15e25d15e68a4ddd813001da164dbca8568f2cda77d20f30f` |

## Release measurements

On 2026-12-29 UTC, with background tasks paused, the
[paired protocol](verification.md#measurement-protocol) compared the staged
Windows x64 Release with both earlier references. The driver at
`1d3e365` used the same application and tests as `5d0f85b`.
Each comparison alternated order across six pairs of fresh processes with
`-ViewerRuns 6 -NavigationCycles 10`, matching the generated inputs and six
private images by hash. All shared pixel checks matched. The paired run
IDs below are under `build/p2ref/runs/`. Initial launches used the existing
system cache.

| Reference | Saved reference under `build/` | Paired run | Initial startup in ms, prior / current |
| --- | --- | --- | ---: |
| Phase 0, Qt 6.9.0, `8c26445` | `baseline-fixed/runs/20261228T1531122179894Z` | `20261229T0754150476215Z` | 404.007 / 174.901 |
| Phase 1, Qt 6.12.1, `7c07f5d` | `cv/src/build/release/runs/20261228T2003071789790Z` | `20261229T0757012310526Z` | 176.341 / 152.732 |

The five repeat pairs per comparison gave **median / p95** in milliseconds
unless marked otherwise. Each column has 950 events per page direction,
30 jumps, 30 frame intervals, 50 browsing samples and 15 decodes per
private format. Other rows have five observations, so their p95 is the
maximum. The driver grew from 12 or 27 to 122 Qt Test passes. Whole-suite
duration, peak memory and post-suite handles cover different work.

| Check | Phase 0 | Phase 2 paired with 0 | Phase 1 | Phase 2 paired with 1 |
| --- | ---: | ---: | ---: | ---: |
| Host CPU before launch (%) | 9 / 21 | 14 / 18 | 13 / 17 | 14 / 18 |
| Startup | 150.741 / 154.145 | 143.298 / 148.332 | 150.818 / 156.975 | 146.143 / 151.459 |
| Open | 16.047 / 22.604 | 6.805 / 7.179 | 6.077 / 7.141 | 7.091 / 7.727 |
| Next page | 0.627 / 0.838 | 0.941 / 1.268 | 0.763 / 1.027 | 0.95 / 1.25 |
| Previous page | 0.623 / 0.759 | 0.932 / 1.224 | 0.75 / 0.992 | 0.945 / 1.226 |
| Jump | 0.612 / 0.661 | 0.923 / 1.373 | 0.752 / 1.025 | 0.929 / 1.227 |
| Navigation burst | 0.813 / 0.913 | 1.86 / 2.126 | 0.89 / 0.902 | 1.889 / 1.998 |
| Zoom | 2.854 / 3.446 | 2.641 / 3.103 | 2.918 / 3.436 | 2.675 / 3.38 |
| Resize | 2.866 / 3.345 | 2.1 / 2.312 | 2.344 / 2.642 | 2.442 / 2.485 |
| Frame interval | 108.988 / 216.874 | 108.626 / 124.124 | 116.727 / 216.885 | 108.656 / 124.439 |
| First progress message | 1.183 / 1.284 | 7.833 / 8.942 | 1.16 / 1.259 | 7.602 / 7.994 |
| Catalog | 32.889 / 34.98 | 28.692 / 30.518 | 30.271 / 32.411 | 29.553 / 30.186 |
| Covers per second | 364.865 / 380.411 | 418.242 / 431.329 | 396.422 / 400.248 | 406.053 / 413.115 |
| Longest catalog event gap | 1.207 / 1.709 | 1.507 / 1.514 | 1.536 / 1.786 | 1.508 / 1.603 |
| Cancel indexing | 5.149 / 6.366 | 3.683 / 3.696 | 4.659 / 4.732 | 3.476 / 3.854 |
| Pages ready (%) | 100 / 100 | 100 / 100 | 100 / 100 | 100 / 100 |
| Interim frames (count) | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| Browsing (MiB) | 87.738 / 87.77 | 90.289 / 90.496 | 90.246 / 90.289 | 90.152 / 90.328 |
| Browsing handles (count) | 305 / 305 | 332 / 332 | 308 / 308 | 331 / 332 |
| Private JXL decode | 80.878 / 90.034 | 81.067 / 86.397 | 83.627 / 86.702 | 81.418 / 85.455 |
| Private PNG decode | 164.965 / 181.014 | 160.367 / 174.394 | 164.237 / 173.274 | 163.293 / 176.134 |

- Next and previous pages and the eight-page burst took longer in every
  repeat pair against both references. Compared with Phase 1, the median
  forward turn in each run increased by 0.103–0.233 ms. The burst increased
  by 0.963–1.120 ms. Pages were ready and there were no interim frames.
  Retain this difference for profiling during the performance phase.
- The twelve-book catalog finished 0.058–2.859 ms earlier than Phase 1.
  Cancellation took 0.775–1.408 ms less. Resize and open measurements
  changed in both directions. These offscreen observations do not establish
  a general speed improvement.
- For subsequent comparisons use `build/p2ref/runs/20261229T0757012310526Z` as
  `-ReferenceRun` with the same workload and ten cycles. The saved
  test driver and all 189 staged files still matched their recorded hashes
  after the follow-up checks.

### Timing correction

The driver used by these pairs stored the first progress text as
`firstCoverMs`. The old collector could announce the root before reading any
cover. The newer one could finish an empty parent before the first book.
Neither event establishes when the first thumbnail is usable. The table
retains these values under their measured meaning.

A check requiring a committed catalog failed in
`build/p2ref/runs/20261229T0802350004796Z`. The verification-only change
`99a8f31` separates progress text from the first decoded thumbnail and
checks the book’s catalog ID. See [the field definitions](verification.md#measurement-protocol).
The full Release, reduced Release and Debug checks passed in
`p2ref/runs/20261229T0803592619683Z`,
`p2minimal/runs/20261229T0804586615562Z` and
`p2debugfinal/runs/20261229T0806003970480Z` under `build/`. These follow-up checks ran
under normal background load and are excluded from the paired comparison.
The reader keeps past observations intact. The correction affects only
verification and its documentation. The archived installer and matching
source still refer to the tested engineering revision.

## Diagnostics and repeated operation

- Built with the Windows MSVC and Qt Debug kit. The kit lacked the
  AddressSanitizer runtime. Used the Debug CRT heap checker, heap snapshots,
  object destruction checks and process handle counts. No diagnostic timing
  enters the performance comparison.
- In `build/p2debugfinal/runs/20261229T0334556633934Z`, both viewer passes
  opened, checked a page and closed 32 alternating CBZ and 7z books. Each
  set of eight ended at 350 handles. The Debug CRT found no heap corruption.
  Each pass also opened and rejected Options 32 times, checked preview
  destruction and verified unchanged settings. The last 16 iterations had
  process-wide net increases of 29 blocks (75,360 bytes) and 65 blocks
  (87,648 bytes). These include Qt caches and other activity. The figures
  do not identify a persistent leak or prove that none remains.
- `catalogShutdown` held an exclusive SQLite lock on a second connection
  for 150 ms, interrupted a delete, then destroyed a manager while a
  ten-request batch was indexing. The worker finished canceled. Connection
  counts returned to the starting level and every stored volume had its
  order row. `partialAndRepeatedWrites` exercised incomplete, later completed
  and superseded updates. The cache and navigation checks held an outstanding
  result across eviction and exercised rapid switches and close.
- The Debug logs now contain only the offscreen plugin’s size hint warning,
  deliberately incomplete JPEGs and the expected allocation-limit rejection.
  MSVC still reports unused arguments or locals, SVG library conversions
  and DLL interfaces, an integer shift in zlib Deflate64 and a deprecated
  Qt key conversion in the pinned action manager. CMake warns about the
  old CMP0111 setting in the JPEG XL dependency Highway. The linker duplication
  and late Qt connections found by these checks are resolved. Existing
  library warnings remain recorded for their respective maintainers.

## Coverage by tracked path

At `5d0f85b`, `git ls-files` listed 431 entries including
15 submodule pointers. Each directory count below includes its pointers.
The review covers callers, local modifications, build selection and shipped
contents. Third-party internals and old platform binaries are outside the
application code review. The starting tree at `da68270` had 3,442 entries. Removed paths
cover 2,864 Qt7z entries, 165 UnRAR entries, six adapter files and
`scripts/install-7zip.ps1`. The private comparison preceded their removal.

| Path | Entries | Inspection and outcome |
| --- | ---: | --- |
| Root, `.github`, `plans` | 12 | Compared the root qmake targets and feature flags, module pins, line endings, build instructions, release history, license and plan. Funding metadata is informational. |
| `QuickViewer/` top level | 15 | Checked project files, Qt plugin search paths, platform resources, AppRun, desktop entry, Info.plist and installer. Production file macros are exercised in disposable install trees. See the platform limits below. |
| `QuickViewer/src/` top level | 26 | Reviewed entry, UI forms, shortcuts, page and menu actions, window lifetime, file operations and Windows-specific handling. Reviewed the action, fullscreen and translation helpers, the new Windows local socket and the remaining non-Windows transport. Main cases include settings, panels, finite animation, zoom, touch, slideshow and relaunch. |
| `QuickViewer/src/models/` | 26 | Traced page and volume changes, result publication, progress, directory refresh, cache eviction and close, catalog jobs, settings, EXIF, animation, CPU resize and rendering. The legacy OpenGL path is disabled in this Windows build. |
| `QuickViewer/src/catalog/`, `QuickViewer/database/` | 12 + 3 | Checked dialog acceptance, counts, filtering, thread-owned SQL, cancellation and ordering. An in-memory execution of schema.sql matched the 20 object names and types and all table columns in the read-only sample database. Inspected the legacy recreation batch file without overwriting data. |
| `QuickViewer/src/folderview/`, `QuickViewer/src/widgets/` | 9 + 4 | Traced watched listings through model resets, selection and actions. Checked slider input and style ownership. The FlowLayout attribution and license are in the notice inventory. |
| `fileloader/` | 10 | Checked format selection, path normalization, directory reads, cache policy, cancellation and lifetime. See the [archive matrix](archive-reader.md) for private old/new comparisons and unsupported cases. |
| `AssociateFilesWithQuickViewer/` | 19 | Checked helper flags, UI signals, supported suffixes, icons, class registration and removal. Regressions use temporary settings files. The elevated helper and real default-app choices were left alone. |
| `QuickViewer/icons/`, `themes/`, `shaders/`, `translations/` | 69 + 17 + 2 + 20 | Reviewed use of artwork, resource names, stylesheet selection, shader build flags, translation catalogs and fallback. The stylesheet references for inactive theme IDs are dormant. See the [asset audit](distribution.md). |
| `qvtest/` | 15 | Reviewed the projects, fixture inputs, plugin checks and viewer measurements. Test data and optional private workloads run in separate profiles. |
| `scripts/` | 26 | Reviewed tool and dependency setup, checksums, builds, deployment, testing, measurements, historical asset verification, file installation and source export. Checked PowerShell syntax, parsed the JSON inputs and exercised the active Windows paths. |
| `docs/` | 88 | Compared maintained build, dependency, packaging and verification records to the code. Classified historical site material, styles and screenshots separately from packaged resources. |
| `qheif/`, `qjxl/` | 7 + 7 | Checked plugin identity and load paths, source selection, dimensions, allocation, alpha, color, stills, sequences and error handling. Exercised both enabled and disabled builds. |
| `easyexif/`, `ResizeHalf/`, `zimg/`, `luminor/`, `qsvgrenderer/` | 4 + 2 + 5 + 24 + 2 | Reviewed the EXIF build patch and pinned source, resize wrappers, generated filters, old prebuilt inputs and SVG integration. Checked signed values, orientation, odd sizes, stride, profile and alpha with the Windows build. |
| `exiv2/`, `libexpat/`, `quazip/`, `zlib/` | 1 + 1 + 3 + 2 | Checked the gitlinks and legacy project files against the root build graph. The archive SDK uses pinned zlib including Deflate64. The older standalone archive and metadata projects are outside the active Windows targets. |

Parsed all 10 Qt forms and six resource collections. All 93 resource or
include paths and 57 form icon references resolved. Reviewed the removed
legacy reader and adapter inputs separately against the
[historical releases](archive-release-review.md). The [dependency record](dependencies.md)
and [distribution audit](distribution.md) cover the submodule revisions,
source changes, license files and build-only tools.

## Remaining checks

- The [issue ledger](fixed-upstream-issues.md) separates Windows fixes from
  requests, cross-platform reports and cases without a reproduced failure.
  The Windows tests use generated input and an offscreen platform, except
  for the native package launches. Physical touch, real display scaling,
  GPU drivers, systems with other locales and external shell handlers still
  need a desktop check. The Unix and macOS branches have a source review
  only. There was no supported native kit here.
- The [archive matrix](archive-reader.md) records the limits for encrypted
  and multipart input. Single-volume solid RAR4 and split solid RAR5 passed.
  Split solid RAR4 needs a suitable sample. The advertised LHA alias was
  checked with a stored member.
- Run the [real installer scenarios](baseline.md#installer-checks) on
  disposable Windows systems. This host had no provisioned test machines.
  File operations and isolated profiles do not establish clean-machine ICU
  availability, UAC, user separation, shortcut or registry behavior. Leave
  those checks open for release validation.
- **Distribution remains on hold.** The
  [download inventory](archive-release-review.md) identified three affected
  Windows installers. The review did not change GitHub. Withdrawal, any
  follow-up with recipients and publication need the release owner. Check
  the remaining artwork permissions and the Microsoft runtime terms, then
  repeat the [source and package procedure](distribution.md) for the actual
  release revision. The local test build keeps version 1.4.1. Identify it by revision and hash.

## Repair log

Each entry records the affected Windows behavior, severity and the earlier
and corrected checks. Reproduce the named tests with the
[Windows runner](verification.md) using `-Rebuild -ViewerRuns 1` or
`-Build` in a fresh directory. On the review machine, UTC directory IDs
refer to `build/p2/runs/` unless indicated otherwise. See
`viewer-1/viewer.xml`, `fileloadertest.xml` or the specified log.
`run.json` records the build revision, local changes, commands and input
hashes. The listed commits identify fixes tested before their merge.

| Affected Windows behavior | Before and after | Resolution and regression |
| --- | --- | --- |
| Archive metadata and navigation, incorrect pages, high | `20261228T2200525309077Z`, `20261228T2203596862905Z` → `20261228T2217507394767Z` | `f8da148`, `b8760f3` in fileloader and VolumeManager. Read the stored file time and duplicate name once, reopen a nested member and check the rendered spread. See `archiveTimes`, `duplicateEntries`, `archiveNavigation` and `archiveCatalog`. |
| Reading position and sort order, high | `20261228T2220081500577Z`, `20261228T2226053045837Z` → `20261228T2227265671917Z` | `95adc9a`, `cd2dc02` in BookProgressManager, PageManager and the volume builder/cache. Open before startup events, skip incomplete groups, save over duplicates, insert an earlier page, jump to another page and switch back to a differently sorted book. See `progressAtStartup`, `incompleteProgress`, `saveAfterIncompleteProgress`, `resumeByName`, `progressAfterJump` and `cachedSortOrder`. |
| Stale folder entries and selection, medium | `20261228T2231447129198Z`, `20261228T2232573171995Z` → `20261228T2235095486983Z` | `373111d` in folderview. `folderPaneChanges` removes a neighbor of a selected page and checks the updated model and random order. `deleteLastPage` uses generated copies. The initial test expected the wrong selected image in `20261228T2229563679890Z`. |
| File copy and silent deletion failures, medium | `20261228T2236494711317Z` → `20261228T2238516502884Z` | `5a8988e` in ImageView, MainWindow and RenameDialog. `copyDisplayedFile` checks both clipboard formats. `lockedAndRenamedPage` holds a file open, checks the error message, rejects a name collision and reopens the renamed file. |

| JPEG orientation, EXIF values and stale clipboard, high | `20261228T2243551784411Z`, `20261228T2249515667976Z` → `20261228T2253185468704Z` | `76d80f9`, `0660286` in VolumeManager, PageContent, easyexif, ExifDialog and MainWindow. `cameraOrientation` checks four painted corners for each orientation. `cameraFields`, `exifWithoutDimensions`, `exifShortcut` and `mismatchedExtension` check signed values, optional tags, keyboard focus, metadata changes and mislabeled images. A test helper compile error in `20261228T2242345120326Z` preceded the regression. |
| Incremental Windows check used old rules, medium | `20261228T2246100184103Z` → `20261228T2248597869545Z` | `ceee8e7` in test-windows. Change an existing qmake project and rerun `-Rebuild`. Refresh subprojects before invoking the build. |
| Inconsistent or partial catalogs, high | `20261228T2255599362801Z` → `20261228T2305170197923Z` | `c1cf18e` in ThumbnailManager. `catalogHierarchy` checks nested folders, a nested archive, tags, orientation and the first readable cover. `missingCatalogRoot`, `catalogOrderFailure` and `catalogShutdown` check a missing source, an interrupted final insert and delete, a waiting SQLite writer, repeated connections, empty jobs, cancellation and shutdown. Transactions cover each new catalog, including sort rows. Existing books remain readable. Reindex an older catalog to rebuild incorrect historical associations. |
| Pending catalog rename changed a saved catalog, high. Folder drops, retry and filtering, medium | `20261228T2300092037123Z`, `20261228T2303186675281Z` → `20261228T2305170197923Z`, `20261228T2309073091578Z` | `194f6ae` in catalog dialogs, CatalogWindow and VolumeItemModel. `pendingCatalogEdit` edits queue slot 1 with database ID 1 present. `catalogDrop`, `catalogRetry` and `catalogNavigation` check folder entry, failure, cancellation, retry and opening a filtered archive. |
| Archive lifetime, RAR metadata and detached cleanup, high | `20261228T2310158526247Z`, `20261228T2312164855999Z` → `20261228T2313531732890Z` | `15ce793`, `ca5d1b2` in the previous archive readers, volume builder and caches. `rarEntries` checks entry size and modification time. `readerLifetime`, `prefetchedBookOwnership`, `cacheReplacement` and `cacheEviction` check destruction, reuse, thread affinity and delayed results. Keep this build private. |
| Duplicate catalogs through junctions, medium | `20261228T2319143304901Z` → `20261228T2320053405677Z` | `5b3286d` in ThumbnailManager, test-windows and tst_viewer. `linkedFolders` opens directly through a link but skips descendant directory links in recursive indexing. Earlier test `20261228T2317587716366Z` incorrectly used canonicalFilePath for the junction target. `memoryDiagnostics` captures the handle count after each eight opens. |
| Distribution of the earlier reader combination, release blocker | [Per-installer results](archive-release-review.md) and [fixture comparisons](archive-reader.md) | `2f70268` records the release review. `2c6aed0`, `b02d3ce`, `193edae` and `92ff289` cover the SDK, reader, qmake targets, packaging, NSIS file changes and validation scripts. Preserve the affected builds privately. Publication and withdrawals remain with the release owner. |

The remaining repair log uses UTC run directories under `build/p2la/runs/`
with the replacement readers. Debug IDs are under `build/p2dbg/runs/`. The private control builds above are excluded
from release staging.

| Affected Windows behavior | Before and after | Resolution and regression |
| --- | --- | --- |
| Retired archive inputs, integration | `20261229T0007230324061Z` | `ddaffcf` after the active runtime checks. Reconfigured the shadow build without the legacy third-party trees and repeated the loader, codec, viewer and routing suites. |
| Panel startup, close and shutdown, high | `20261229T0011231521722Z` → `20261229T0013272199665Z` | `3dcac22` in MainWindow, BrightnessWindow, FolderWindow, CatalogWindow and tst_viewer. Switch panels, close from a detached window, then quit with a folder still open. `switchDockedPanels`, `closeAdjustmentPanel` and `closeWithDetachedPanel` cover selection, retained width, deferred deletion and shutdown. |
| Qt 6 signal connections, medium | `20261229T0018005788445Z` → `20261229T0019115702018Z` | `d5646e4` in the Catalog, Rename and Association forms, classes and viewer tests. Treat missing signal and slot warnings as test failures. Use the actual rename and select-all/none buttons with generated files and isolated INI registration. |
| Startup and catalog locations, high | `20261229T0026378991610Z` → `20261229T0032578979467Z` | `bf1458c` in MainWindow, QVApplication, ThumbnailManager, toolbar.qrc and tst_viewer. `relaunch` checks the first show, folder width, actual wheel order, invalid zero limits, a custom absolute path and an empty catalog across fresh processes. Earlier runs corrected the test INI group and removed a stale blank database resource from `catalogShutdown`. Schema and blank catalog agree on the 20 database objects and table columns. |
| Large and split pages, high | `20261229T0038330143318Z` → `20261229T0041563325924Z`, `20261229T0045538706557Z` → `20261229T0047461634234Z` | `869dd09` in VolumeManager, PageContent, ImageView, QZimg and tst_viewer. `largePage` waits for the selected image, then checks the decode limit, colored odd edges, five filters, fit, 100% scroll range and rotation. `resizeAspect` checks the width limit, alpha and profile. `splitPagePixels` checks both directions, margin clipping and changing the filter before background completion. An earlier test read the previous page too soon. |
| Zoom and captions, medium | `20261229T0049446664835Z` → `20261229T0052480858409Z` → `20261229T0057511796991Z` | `6328005` in ImageView, MainWindow, ImageString, UI and tst_viewer. `zoomControls` covers center after scrollbar changes, manual zoom then explicit fit, both wheel modifiers, small image percentages and the width available to long captions. After the first repair, the resize callback still reset the center. Renamed a test variable that conflicted with the Windows SDK. |
| Languages, themes and Help, medium | `20261229T0059056333656Z`, `20261229T0101212478944Z` → `20261229T0105551806872Z` | `e13b139` in QVApplication, MainWindow, translations, test-windows and tst_viewer. `languageMenu`, `chineseZoomLabel`, `missingTheme`, `missingTextCatalog`, `versionHelp` and `relaunch:text-translation` check standard buttons, app labels, persisted choices, missing resources and the intercepted URL. The fork’s plain-text changelog responded with HTTP 200. Recompiled the stale English catalog and the changed Chinese one. |
| File discovery and Windows associations, medium | `20261229T0107412370708Z` → `20261229T0110186443084Z` | `fc8ddda` in fileloader, VolumeManager, QvImageMetadata, ThumbnailManager, MainWindow, translations, FileAssocDialog and tests. `fileDialogFormats`, `fileMetadataSize`, `catalogFileSuffixes`, `fileAssociationFormats` and `selectAssociations` check real picker filters, rotated JFIF metadata, exact suffixes, codec availability and removing individual registrations. The test uses disposable INI stores. The Windows settings panel and registry are outside this run. |
| One-play animation, medium | `20261229T0115110751838Z`, `20261229T0117381389690Z` → `20261229T0124466727216Z` | `181cdfb` in QvMovie, PageContent and tst_viewer. `finiteAnimation` reproduced a forced restart, then caught a stale first frame. The movie now owns its input, starts on frame zero and honors the encoded repeat count. Two runs checked first and last colors, completion and disposal on navigation plus the existing infinite-loop cadence. |
| Packaged notices and translation source, distribution | Previous stage failed `Assert-DistributionNotices` → `build/package-checks/20261229T0130261181640Z`, `build/file-checks/20261229T0130351040594Z` | `e8f3f44` in distribution inputs, packaging and extracted-file checks, HowToBuild. All 187 staged files matched the extracted installer. Greek `qt_el.qm` built from the credited revision matches the 1,499 translations in the older catalog. The package now carries Qt, installer, theme, layout and contributor notices. |
| Windows shadow-build install, high | `build/phase2/nmake.exe-20261229T0131429828686Z.log` → `nmake.exe-20261229T0133452159777Z.log`, `build/package-checks/20261229T0134556677446Z`, `20261229T0135039938904Z` | `ae02d06` in QuickViewer.pro, HowToBuild, verification and the issue ledger. The old target deployed the viewer before copying it and resolved the output relative to different directories. A complete MSVC x64 Release build now uses the normal packaging command. Matched all 27 image suffixes to the source build and checked every issue number and link against the saved snapshot. |
| Source completeness and reproducibility, distribution | `build/source-20261229T0141004649802Z` → `20261229T0147269447389Z` under the extracted `build/rel/runs`, package `20261229T0154022218469Z` | `3ea10e9`, `0f93883` in decoder SDKs, source exporter, source manifest and Windows runner. The first independent rebuild used only the shared build tools and the ZIP, with pinned sample downloads. The manifest reader flagged a test edit, addition and deletion, ignoring build output. All tests passed. One DLL contained the temporary source directory. `7157854` changed its diagnostic paths. Two source roots and the standard SDK now produce the same unarr digest (`build/phase2/path-test-20261229T0149071894980Z`). |
| Installer and source agreement, distribution | `20261229T0153190161644Z`, `build/package-checks/20261229T0155020173356Z`, `build/file-checks/20261229T0155107188714Z` | `72c59e1` in distribution checks, packaging and [audit](distribution.md). A simulated legacy filter path with a stale notice was rejected. Verified the generated filters, the JPEG XL author list and patent grant, all 189 packaged files and four install/removal cases. |
| Page slider style lifetime, medium | `20261229T0156014788174Z` → `20261229T0157164026156Z` | `dfe4b4e` in PageSlider and tst_viewer. Each new proxy had taken ownership of Qt’s shared style. `sliderStyleLifetime` checks the application style owner, absolute left and right clicks, and disposal of the local style on each close. |
| Options and restart diagnostics, medium | Debug `build/p2dbg/runs/20261229T0159201493957Z` → `20261229T0215284782178Z` and `20261229T0217438245660Z`, Release `20261229T0217466250344Z` | `21e5d3b`, `2117ef3` in OptionsDialog and tst_viewer. Five Debug child processes initially exited inside Qt Test. Placing the matching CRT beside each copy restored all five. The generated UI lacked destruction and sample pages persisted beyond close. Scoped ownership releases both, with a single shared preview image per dialog. `optionsLifetime` checks the preview, cancellation, destruction and CRT heap integrity. A diagnostic with four batches of 24 closes showed variable process-wide allocations. The XML retains the samples. They cannot establish a per-dialog leak rate. The later Debug run also exposed the separate folder test timing problem below. |
| Editor saves during a read, medium | Debug `20261229T0205452633517Z`, Release `20261229T0219385899029Z`, `20261229T0224007762408Z` and `20261229T0226284734966Z` → `20261229T0227150286813Z` and Debug `20261229T0227146526965Z` | `f165a1f` in FileLoaderDirectory, ThumbnailManager and both test suites. A held Qt read handle blocked rotating the original to a backup. Windows reads now share renames and release the thumbnail source before scaling. `replaceOpenImage` holds an old Unicode path open across a rotation and checks both versions. `partialAndRepeatedWrites` rotates the empty file while a retry is pending, then checks two direct atomic replacements and in-place changes. Windows MoveFileEx still rejects overwriting a held destination even with delete sharing. A writer using that specific pattern may need to retry after the read finishes. |
| Slideshow and directory synchronization, medium | Debug `20261229T0217438245660Z`, Release `20261229T0230348944485Z` → `20261229T0232483570648Z` → `20261229T0236302189896Z` | `edef61a` in VolumeManager, PageManager, ImageView and tst_viewer. `folderPaneChanges` waits for both watched lists before removing a random page. `changeSlideshowOrder` toggles the setting during playback in both directions. The active list determines whether to restore normal order. `slideshowLifetime` checks the active state at notification, timer ownership and stopping on manual navigation. The intermediate run fixed only the order. Both passed twice after the timer change. |
| Short touch gestures and cancellation, medium | `20261229T0238055312349Z` → `20261229T0240193064494Z`, `20261229T0244095629065Z` | `21ebfe0` in MainWindow, ImageView and tst_viewer. The old code treated the first move as the starting point and missed a single-update swipe and pinch. `touchNavigation` verifies both reading directions and a tap after a swipe. `touchPinch` checks coincident points, cancellation, zoom and reset with a per-window gesture and the original transform. Qt Test generated these events. A physical touchscreen is unverified. |
| Single-instance file open, high | `20261229T0245166296958Z` → `20261229T0247349466378Z` → `20261229T0251580194109Z` | `3786bec` in QuickViewer.pro, main, includes, test-windows, tst_viewer and guide updates. With a listener running, one worker never finished and a relative Unicode file from another working directory was missed. Windows now uses Qt local sockets and resolves the full path in the launching process. The initial rerun blocked the receiver event loop while waiting for the client. `verifyFileHandoff` now processes events while waiting for each client. Four routing profiles passed both paths and `idleSingleInstance`. The previous transport remains in non-Windows targets. |
| Renderer choice at startup, medium | `20261229T0253314347617Z` → `20261229T0254262629480Z` | `220860c` in main, QVApplication and tst_viewer. The early renderer selection missed the saved Direct2D choice under a Unicode directory. Startup now uses the same profile location, including Program Files versus portable installs, and honors an explicit platform. `programFilesLocation` and both `relaunch(renderer)` child launches check those decisions with Qt forced offscreen on the command line. Hardware rendering remains unverified. |
| Unchecked archive suffixes, test coverage | `build/phase2/archive-extended-20261229T0259/driver/compare.xml` → `build/p2final/runs/20261229T0305555575996Z` | `ae6de65` in prepare-archive-fixtures, tst_fileloadertest and the [reader guide](archive-reader.md). The old test libraries passed five of twelve more formats and aliases. The corrected viewer’s loader passed all twelve, including split ZIP. |

| Windows viewer test linkage, build warning | `build/p2final/runs/20261229T0258067742115Z` → `20261229T0321369710171Z`, minimal `build/p2minimal/runs/20261229T0322213311766Z`, Debug `build/p2debugfinal/runs/20261229T0322596682149Z` | `6459a26` in QuickViewer.pro. The verification target repeated a Windows source, header, form and include path. MSVC warned twice about the same object. After reconfiguration, nmake reused the existing executable. Forced a fresh link by advancing the generated object timestamp without changing its bytes. All three builds linked it once and all enabled suites passed. |
| Catalog progress and completion, medium | Debug under `build/p2debugfinal/runs/`, `20261229T0312081291979Z` → `20261229T0327302374686Z` → `20261229T0328392517016Z` → `20261229T0332464970238Z` → `20261229T0334556633934Z` | `81c5aab` in ThumbnailManager, ManageDatabaseDialog and tst_viewer. The dialog attached its completion handler after the job started. Failing on that Qt warning first interrupted a test and a following test dereferenced a refused job. Checking the job and connecting tests first isolated the warning in `catalogRetry`. Polling a worker also let a late notification reach `missingCatalogRoot`. The dialog and tests now attach before work begins and wait for GUI completion. Both passes were free of the warning. |
| Overlapping Windows launches, test coverage | `build/p2ref/runs/20261229T0345348251365Z` | `fd289a0` in tst_viewer and the [verification guide](verification.md). `-RoutingRuns 30` exercised 30 isolated listeners. Each received an absolute Unicode path, then a relative path alongside a request to activate the window. All 90 clients exited normally and both file requests displayed the expected title and pixels on each run. |
