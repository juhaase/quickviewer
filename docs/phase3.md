# Phase 3 refactoring

## Source budget

Before editing the clean tree on 2026-12-29, counter v1 measured **24,011**
lines in 103 files at `666821ccf51cab95afea9bec2765aac97d21f3a3` on
`master`. The [1.5.0 release](archive-release-review.md) gives the same
count. At the final code revision `233c31e680553f518720b26d9139d3a00e9003ef`,
the same counter measured **22,924** lines in 105 files. That removes
**1,087 lines (4.53%)** with the new regression tests included. The
[Phase 2 reference](phase2.md#corrected-windows-reference) and release
build remain available for comparison.

Run the [counter](../scripts/count-source.ps1) from the repository root in
PowerShell 7.2 or newer. Use `-ByFile` for the individual contributions.

```powershell
./scripts/count-source.ps1 666821c
./scripts/count-source.ps1 233c31e
```

The counter reads Git blobs, excludes blank and comment-only lines and
counts a line with both code and a comment once. It includes first-party
C/C++ and Objective-C++ files, Qt forms, shaders, plugin metadata, SQL,
the test drivers and the measurement reader. Submodules, generated Luminor
headers, Qt's FlowLayout example, themes and other assets, translations,
documentation, build files and build or packaging automation are excluded.
The same paths and rules apply to both revisions.

## CMake migration

`66881e1` recorded the budget. `47ab7d1` ported the application, plugins,
helper, libraries, tests, SDK validation and packaging to [CMake](../CMakeLists.txt).
See the [build guide](../HowToBuild.md) and [verification commands](verification.md).
The Windows runs used the pinned Qt 6.12.1, MSVC 19.53, CMake 4.5.2 and
Ninja 1.13.2 kit with 12 jobs. Receipts below are relative to `build/`.

| Check | Evidence and result |
| --- | --- |
| Clean Release and Debug | `p3rel/runs/20261229T0937127881992Z`, `p3dbg/runs/20261229T0938206054642Z`. The two missing SDK probes failed as expected in each build. Both passed functional tests. |
| Independent exclusions | `p3min/runs/20261229T0940313567495Z`, `p3jxl/runs/20261229T0942004973672Z`, `p3heif/runs/20261229T0943352631155Z`. Only the requested plugins and suites ran. `p3lean` built without tests or Luminor. |
| Incomplete deployment | `p3rel/runs/20261229T0940580722095Z`. The full configuration rejected a runtime copy missing `qjxl.dll`. |
| Viewer | `p3rel/runs/20261229T0946562759852Z`. Resizing, adjustment and image-filter results matched the 1.5.0 release run. All three PNG captures and the shortcut list were byte-identical. An early functional run skipped fixture creation with timed workloads. The functional mode now prepares those fixtures independently. |
| Windows package | `package-checks/20261229T0950101490581Z`. Seven launches passed. The file list matched all 189 entries from 1.5.0. Only the five rebuilt binaries changed. `3c48c91` subsequently restored the helper and SVG library version resources. |
| Recheck | CTest `p3rel/runs/20261229T0950198116313Z`. Release `20261229T0951137764942Z` and Debug `p3dbg/runs/20261229T0952143339450Z` passed the revised functional suites. |

**Forwarding shutdown.** A second viewer crashed in
`p3rel/runs/20261229T0940373221075Z/viewer-routing-1`. Its worker stack
showed a Qt directory constructor. The unsymbolized application frames
prevented a definitive attribution. Inspection found a startup task
resolving the progress path through the application while the forwarding
client could exit without waiting for it. Thirty retries passed before
the repair (`20261229T0943262756990Z`). `293cd99` passed the file name by
value, waited for outstanding work on all exits and tested an independent
progress file. Thirty routing profiles then passed in the viewer run above.

The 1.5.0 tag preserves the former qmake projects, including standalone
zlib and QuaZip wrappers. The viewer still builds zlib's Deflate64 files.
The Qbs language-index generator has a separate purpose. The AppImage
and macOS bundle targets, private OpenGL path and non-MSVC toolchains
require native validation. Next, trace unused paths before changing the
application's behavior and state boundaries.

## Reference cleanup

The CMake transition finished at `4e74e50`. For `58c48c7`, checked the
Windows menu callback against its disabled registration, Qt forms, implicit
slot names, translation catalogs and resources. The active event filter
still handles Leave. The archive loader is linked directly. No registered
file-loader plugin, packaged library or connection used the old interface.
The cache templates stay in the header. `157e899` replaced the unused
QObject shells in zimg and Luminor with functions and retained filter IDs.
`7aafef2` removed unused zimg and QuaZip compatibility headers and the old
EXIF flash patch. Keep the signed EXIF patch and the non-Windows inputs.

Release `p3rel/runs/20261229T0959555808658Z` passed after adding the
QColorSpace include that the narrower Luminor header exposed as missing.
Captures, shortcuts, filters and pixel checks matched 1.5.0. The remaining
historical Windows filter binaries are excluded from the build and export.
Next, consolidate format discovery for the viewer and association helper.

## Image formats

`dcbf15f` covered the five JPEG suffixes before moving the rules. `7f3e63f`
centralized installed reader discovery and hints in
[ImageFormats](../fileloader/imageformats.cpp). The viewer, association
helper, metadata reader, directory and archive loaders and cover workers
share those rules. The association dialog retains its supported choices.
Archive types and multipart rules stay in IFileLoader. Both kinds of cover
use the same scaling steps and retain JPEG quality 90 for directories and
85 for archives. Workers return encoded bytes and dimensions.

`e958112` removed redundant attempts to recognize unchanged bytes after
the hinted and automatic readers fail. A PNG named as a JPEG opened before
and after the change. See `p3rel/runs/20261229T1016297238218Z` and
`20261229T1018005889548Z`. The latter matched 1.5.0 on pixel results,
filters, shortcuts and PNGs. The codec permutations passed in
`p3min/runs/20261229T1010061526574Z`, `p3jxl/runs/20261229T1012419405592Z`
and `p3heif/runs/20261229T1014383258799Z`. Check the final package for
missing plugins separately. Next, clarify ownership and cache invalidation.

## Ownership and invalidation

`44cc56b` characterized the order of image reads. `47da2a0` put keys and
futures in the same [cache entry](../QuickViewer/src/models/futurecache.h).
A miss creates nothing. Selecting or prefetching promotes an entry.
The options dialog's cache sizes take effect when the owner is created.
Directory tasks own their inputs. Evicting an archive read joins it before
the reader is freed. The page cache releases finished volumes on its own
thread and watches evicted work until completion or shutdown.

`b497a91` scoped the loader and volume during construction. A reader follows
its volume as a QObject child. The page manager publishes only its latest
file open and joins undelivered jobs at destruction. Each catalog writer
opens its own named SQLite connection on its thread, drains cover jobs
before returning, releases its database handle and removes the connection.
The GUI manager joins the writer before releasing its own connection.
Starting an index or committing a removal invalidates the volume list.
A snapshot read while indexing stays dirty. The existing cancellation,
rollback, concurrent read and connection count checks cover this boundary.

The file list reconciles names, size, modification time and watcher events.
Sorting or changing random order restarts prefetch. A change to the texture
limit, shrink policy, JPEG DCT mode or SVG reader invalidates decoded pixels
at the next read. Viewport, effect and source changes invalidate fitted
pixels. A pending resize can publish only for the same source, target and
effect. `5ae57e2` gave each displayed page its own retouch state and stable
address, with graphics items released when the page leaves the spread.

Two regression tests failed on the old behavior and passed after the fixes.
The reduced 64 × 32 raster survived switching to full resolution
(`p3rel/runs/20261229T1024515789514Z`, fixed in `20261229T1026073764570Z`).
Prepending a page destroyed its neighbor (`20261229T1028360759359Z`,
fixed in `20261229T1030079793374Z`). The latter passed 127 viewer checks
and matched 1.5.0 on the visual and shortcut comparisons. Next, exercise
saved profiles and separate view actions from their underlying rules.

## Profiles and build checks

`049ff79` exercised two restarts with a customized profile. `5634083`
mapped all 84 fixed keys to [one reader and writer](../QuickViewer/src/models/viewerprofile.cpp),
plus the two dynamic shortcut groups. The old load list, old save list and
new list matched case for case. The tests cover enum names, legacy spellings,
the SVG alias, colors, bookmarks, key and mouse bindings, an unknown option
and the distinction between default and explicit catalog locations.

Compared `p3rel/runs/20261229T1032461356631Z` with
`20261229T1036579751924Z`. The main profile and seven restart profiles
matched key for key and value for value after substituting run and temporary
folder names. Six restart profiles also matched the original 1.5.0 run.
The main profile differed only in recent history, which includes additional
folder visits in the timed suite. Recheck with the same workloads at the end.

Adding a translation unit made Ninja use a response file. The build in
`20261229T1035199368500Z` succeeded but the old link check missed the two
archive libraries. `fd0d006` asks the pinned Ninja for expanded target
commands. The archive and filter checks passed on the long Release link
and the direct Debug and minimal links. Next, simplify view and menu behavior.

## Presentation and navigation

`dfe46d6` replaced 19 repeated menu connections with Qt action groups.
The original actions and shortcut names remain in the form. List mode
could not show a checkmark (`p3rel/runs/20261229T1039248843890Z`).
Selection and re-selection passed in `20261229T1041022070674Z`, including
keeping the current page when selecting the same sort.

`42fc719` characterized page and volume transitions. Inserting a folder
between two visited siblings reproduced a stale Next Volume result in
`20261229T1043317018265Z`. In `12cced4`, the page manager handles both
directions and refreshes the sibling list at volume boundaries. The view
handles the two halves of a wide page. The new check passed in
`20261229T1044405397938Z`.

`24c1d7c` moved zoom steps, rotation, spread alignment and clipping bounds
to [PageLayout](../QuickViewer/src/rendering/pagelayout.cpp). Each view owns
its viewport. Captions and drawing use the same scale. In
`20261229T1047138958845Z` all 131 functional viewer checks passed and
the PNGs, pixel results, filters and shortcut list matched 1.5.0. Next,
repeat the clean matrix, package comparison and paired measurements.

## Final Windows checks

At `13ec688` the five clean builds passed on the pinned Windows x64 kit.
Each ran 51 file-loader checks, 131 viewer checks and five forwarding
checks. Four timed viewer tests were skipped deliberately by
`-ViewerChecks`. The table gives the additional codec passes and the local
receipt under `build/`.

| Configuration | JPEG XL | HEIF | Receipt |
| --- | ---: | ---: | --- |
| Release | 10 | 12 | `p3final/runs/20261229T1049341026652Z` |
| Debug | 10 | 12 | `p3finaldbg/runs/20261229T1051174939804Z` |
| Neither optional codec | disabled | disabled | `p3finalmin/runs/20261229T1053257577966Z` |
| JPEG XL only | 10 | disabled | `p3finaljxl/runs/20261229T1058200015184Z` |
| HEIF only | disabled | 12 | `p3finalheif/runs/20261229T1059543820246Z` |

CMake rejected a missing SDK for each enabled codec. The full runtime
check rejected a copy without `imageformats/qjxl.dll` at
`p3final/runs/20261229T1054120806816Z`. The application also linked
with Luminor and testing disabled (`p3lean`). CTest passed at
`p3final/runs/20261229T1100422680631Z`.

The local NSIS package matched all 189 staged paths in 1.5.0. Only
the viewer, association helper, SVG library and two image plugins changed
by hash. Seven launch checks passed at
`package-checks/20261229T1052309877837Z`. The disposable clean file
operation check passed at `file-checks/20261229T1053423233439Z`. The
staged suite also passed with 30 separate forwarding profiles
(`p3final/runs/20261229T1058521133500Z`, 150 forwarding checks).

The first export wrote its ZIP and digest but the sandboxed PowerShell
process timed out after writing the last log entry. A second export
outside the sandbox exited successfully.
The manifests and all 5,950 ZIP entry names and contents matched.
Twelve timestamps differed. The original `p3source/QuickViewer-13ec6887a2d3-source.zip`
passed SHA-256 and manifest checks after extraction, including 5,938
source files and 18 submodule pins. A clean Release build from that tree
reused the pinned local SDKs and samples. Its full functional suite passed
(`build/rel/runs/20261229T1053297317140Z` in the extracted tree). The
three PNGs, shortcut list, filter and pixel checks matched 1.5.0.

## Paired measurements

With background tasks paused on 2026-12-29, each comparison alternated
six pairs of Windows x64 Release processes. The [paired protocol](verification.md#measurement-protocol)
used the staged runtime, `-ViewerRuns 6 -NavigationCycles 10` and the
same 35 hashed workload inputs, including six private images. The first
launches used the existing OS cache.

The initial Phase 0 comparison passed (`20261229T1104051587443Z`).
The Phase 2 driver then failed `linkedFolders` at
`20261229T1106447599040Z`. The runner prepared the directory link
only for the candidate. `233c31e` provided the fixture to each saved
driver too. Both comparisons below use that runner and the unchanged
application and test binaries from `13ec688`. Paired IDs are relative
to `build/p3final/runs/`.

The `233c31e` export passed its ZIP digest and extracted manifest checks.
Only `scripts/test-windows.ps1` differed from the first source inventory.
A clean build from this export also passed the full functional suite
(`build/rel/runs/20261229T1116499786482Z` in the extracted tree) and the
same visual and shortcut comparisons with 1.5.0.

| Reference under `build/` | Paired run | First startup (ms), reference / candidate |
| --- | --- | ---: |
| Phase 0, Qt 6.9.0, `8c26445`, `baseline-fixed/runs/20261228T1531122179894Z` | `20261229T1112041172781Z` | 155.175 / 132.937 |
| Phase 2, Qt 6.12.1, `1d3e365`, `p2ref/runs/20261229T0757012310526Z` | `20261229T1107501720172Z` | 148.025 / 132.457 |

[The reader](../scripts/measure-viewer.ps1) found no pixel differences
on shared checks. All six Phase 2 pairs matched on the three PNG captures,
shortcuts, filters, resizing and adjustments. The main and six shared
restart profiles matched across all six pairs after replacing run and
temporary directory names (42 comparisons, 7,278 values). The candidate
also ran the new customization checks.

The five repeat pairs show **median / p95**, in milliseconds unless marked.
Each column includes 950 turns per direction, 30 jumps, 30 frame intervals,
50 browsing samples and 15 decodes per private format. Other rows have
five observations, so p95 is the maximum. Older drivers measured the
[first progress message](phase2.md#timing-correction). Only the current
driver recorded the first usable thumbnail. This measures retrieval and
decoding from the finished catalog and excludes painting.

| Check | Phase 0 | Phase 3 paired with 0 | Phase 2 | Phase 3 paired with 2 |
| --- | ---: | ---: | ---: | ---: |
| Host CPU before launch (%) | 17 / 24 | 18 / 21 | 11 / 24 | 12 / 17 |
| Startup | 166.59 / 174.911 | 137.993 / 146.299 | 144.043 / 149.934 | 134.852 / 137.623 |
| Open | 12.075 / 13.649 | 7.298 / 7.635 | 6.857 / 7.508 | 6.745 / 7.137 |
| Next page | 0.656 / 1.254 | 0.943 / 1.299 | 0.896 / 1.237 | 0.921 / 1.4 |
| Previous page | 0.655 / 1.236 | 0.939 / 1.324 | 0.889 / 1.216 | 0.908 / 1.3 |
| Jump | 0.669 / 0.939 | 0.97 / 1.448 | 0.903 / 1.683 | 0.93 / 1.302 |
| Eight-page burst | 0.888 / 0.953 | 2.007 / 2.348 | 2.084 / 2.83 | 1.969 / 2.308 |
| Zoom | 2.995 / 3.746 | 2.595 / 2.892 | 2.66 / 2.675 | 2.553 / 3.135 |
| Resize | 3.38 / 3.963 | 2.322 / 2.766 | 2.597 / 2.712 | 2.108 / 2.723 |
| Frame interval | 109.374 / 232.629 | 108.662 / 124.041 | 108.64 / 124.341 | 108.553 / 124.059 |
| First progress message | 1.172 / 76.732 | 8.831 / 11.154 | 6.639 / 8.244 | 7.724 / 8.608 |
| First usable thumbnail | — | 33.294 / 35.37 | — | 28.827 / 32.676 |
| Catalog | 36.753 / 186.586 | 32.754 / 34.714 | 28.121 / 31.412 | 28.404 / 32.27 |
| Covers per second | 326.5 / 337.386 | 366.37 / 384.999 | 426.724 / 443.367 | 422.468 / 438.447 |
| Longest catalog event gap | 1.562 / 46.663 | 1.507 / 2.071 | 1.522 / 1.693 | 1.601 / 2.035 |
| Cancel indexing | 6.41 / 7.117 | 4.894 / 6.509 | 3.327 / 4.127 | 3.565 / 6.108 |
| Pages ready (%) | 100 / 100 | 100 / 100 | 100 / 100 | 100 / 100 |
| Interim frames (count) | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| Browsing (MiB) | 87.773 / 87.812 | 85.863 / 86.047 | 90.184 / 90.328 | 85.918 / 86.129 |
| Browsing handles (count) | 305 / 305 | 294 / 294 | 331 / 332 | 294 / 294 |
| Private JXL decode | 84.062 / 89.51 | 86.752 / 89.733 | 81.917 / 87.869 | 83.135 / 89.831 |
| Private PNG decode | 181.006 / 210.763 | 178.963 / 219.291 | 158.021 / 190.332 | 161.893 / 182.731 |

- Against Phase 2, startup took 6.597–15.082 ms less in every repeat pair.
  The burst took 0.005–0.629 ms less. Median browsing memory dropped by
  4.266 MiB and the median handle count fell by 37. The Phase 2 driver
  ran 122 checks, Phase 3 ran 135 and Phase 0 ran 12. Whole-suite CPU
  and peak memory reflect those differences.
- Page turns moved in both directions against Phase 2. Forward p95 rose
  by 0.163 ms. Against Phase 0, next, previous, jump and burst all took
  longer in every repeat pair, consistent with the earlier
  [navigation finding](phase2.md#release-measurements). Pages were always
  ready and the driver recorded no interim frames. Profile page turns and
  bursts in Phase 4.
- Host load varied. One Phase 0 catalog run took 186.586 ms and included
  a 46.663 ms event gap. Catalog, cancellation and decode results warrant
  quieter repeats before drawing conclusions. These offscreen tests
  exclude display scanout and do not establish cold-cache performance.

Use `build/p3final/runs/20261229T1107501720172Z` as the Phase 3
`-ReferenceRun` with the same six private images and ten cycles. The
saved driver, inputs, installer and 189 staged files still matched their
hashes after the runs. Keep the [Phase 0 baseline](baseline.md) available
for the other comparison.

## Scope still open

The Windows package was built and checked locally. A clean machine, real
installer upgrades and uninstall, native Unix and macOS builds and the
private OpenGL path still need validation. The
[distribution review](archive-release-review.md) remains in force. This
phase did not publish or install a release.
