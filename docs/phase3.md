# Phase 3 refactoring

## Source budget

Before editing the clean tree on 2026-12-29, counter v1 measured **24,011**
lines in 103 files at `666821ccf51cab95afea9bec2765aac97d21f3a3` on
`master`. The [1.5.0 release](archive-release-review.md) gives the same
count. Keep the [Phase 2 reference](phase2.md#corrected-windows-reference)
and the release build intact for comparison.

Run the [counter](../scripts/count-source.ps1) from the repository root in
PowerShell 7.2 or newer. Use `-ByFile` for the individual contributions.

```powershell
./scripts/count-source.ps1 666821c
./scripts/count-source.ps1 HEAD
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
to [PageLayout](../QuickViewer/src/models/pagelayout.cpp). Each view owns
its viewport. Captions and drawing use the same scale. In
`20261229T1047138958845Z` all 131 functional viewer checks passed and
the PNGs, pixel results, filters and shortcut list matched 1.5.0. Next,
repeat the clean matrix, package comparison and paired measurements.
