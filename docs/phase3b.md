# Phase 3b architecture

[Phase 3b](../plans/modernization.md#3b-architectural-cleanup) separated
page selection, reading ahead, rendering, input and catalog writes.
The [source map](#where-to-make-changes) explains which component owns
each decision. [Paired measurements](#paired-measurements) show where
to profile next. Two isolated test failures are recorded under
[remaining work](#remaining-work).

## Scope and baseline

[Windows checks](#final-windows-checks) cover the merged code at
`96e1533cd632c34e22b4cd7b9ca82bc6e52c970a`. Compared with Phase 3,
`QuickViewer/src/` has 612 fewer lines and `qvtest` has 802 more.
The total stayed 897 lines below the Phase 2 ceiling. Counts exclude
comments and blank lines under the [original rules](phase3.md#source-budget).

| Revision | Files | Viewer source | qvtest | All counted lines |
| --- | ---: | ---: | ---: | ---: |
| Phase 2, `666821c` | 103 | 17,688 | 3,905 | 24,011 |
| Phase 3, `6f8e358` | 105 | 16,431 | 4,126 | 22,924 |
| Phase 3b, `96e1533` | 137 | 15,819 | 4,928 | 23,114 |

The viewer column counts `QuickViewer/src/`. The last column also
includes the rest of the [counter's paths](../scripts/count-source.ps1).
Use `./scripts/count-source.ps1 96e1533 -ByFile` for the per-file list.
Functional runs use `-ViewerChecks` to skip timed workloads. Local receipt
paths below are relative to `build/` unless stated otherwise.

## Where to make changes

| Change | Entry point | What must stay true |
| --- | --- | --- |
| Open a file or archive member | [VolumeLocation](../QuickViewer/src/models/volumelocation.cpp) | A location keeps the book and its member distinct. Direct opens, history and bookmarks agree. |
| Change page pairing or movement | [PageNavigation](../QuickViewer/src/models/pagenavigation.h) and [PageManager](../QuickViewer/src/models/pagemanager.cpp) | Only the page manager changes the selection. Reading ahead never moves the current page. |
| Change prefetch or decoding | [Prefetch offsets](../QuickViewer/src/models/prefetch.h), [VolumeManager](../QuickViewer/src/models/volumemanager.cpp) and [ImageDecoder](../QuickViewer/src/models/imagedecoder.cpp) | The job owns its input, viewport and decoder options. It must finish safely after a switch or close. |
| Add a display filter | [FittedRaster](../QuickViewer/src/models/imagecontent.cpp), [PageContent](../QuickViewer/src/rendering/pagecontent.cpp) and [ShaderManager](../QuickViewer/src/rendering/shadermanager.cpp) | Include every input affecting cached pixels in the key. A late completion cannot replace a newer request. |
| Change page placement | [PageLayout](../QuickViewer/src/rendering/pagelayout.cpp) | Use the original dimensions for geometry, including when a decoder returns smaller pixels. |
| Add an action or preference | [ViewerShortcuts](../QuickViewer/src/viewershortcuts.cpp), [ViewerInput](../QuickViewer/src/viewerinput.cpp) and [ViewerProfile](../QuickViewer/src/models/viewerprofile.cpp) | Bind actions per window. Keep saved IDs stable. Read and write each preference through one mapping. |
| Change catalog indexing | [VolumeScan](../QuickViewer/src/models/catalog/volumescan.cpp), [CatalogWriter](../QuickViewer/src/models/catalog/catalogwriter.cpp) and [ThumbnailManager](../QuickViewer/src/models/thumbnailmanager.cpp) | Scans produce values. Only the writer uses the worker connection. Publish committed records and refresh the UI snapshot. |
| Extend coverage | [Test declarations](../qvtest/tst_viewer.h) and [feature tests](../qvtest/viewer/) | Keep fixture order, captures and the [measurement protocol](verification.md#measurement-protocol) comparable. |

## Language mode

The initial clean Release suite passed in `brel/runs/20261229T1131219498979Z`.
The first build in the newer mode exposed ambiguous equality for
`ImageRetouch` in `20261229T1133598328003Z`. In `6a3ba32` the compiler
compares its three fields directly. The [build guide](../HowToBuild.md)
describes the C++20 minimum. Ninja selected `/std:c++latest` with
MSVC 19.53.37101 for 172 compilation steps and C++17 for 11 vendor steps.
The Release rerun at `20261229T1135227059189Z` passed 209 functional
checks. The three PNG captures, shortcuts, filters, resizing and adjustment
results matched Phase 3.

## Viewport and workers

`0e889b9` checked the initial view size and a real resize before the move
(`brel/runs/20261229T1138473015356Z`). In `91857ff`, ImageView publishes
the viewport size when attached and after each resize. PageManager passes
that size by value. VolumeManager has no view or page-manager pointer.
The builder remembers the requesting thread for delivery. Only the owner
changes selection after a sort or shuffle. Resize reentry belongs to the
individual view. The same checks, reader thread-affinity tests and pixel
and shortcut comparisons passed in `brel/runs/20261229T1140539698620Z`.

## Opening books

`brel/runs/20261229T1143562513811Z` reproduced two ways to open the
wrong image. A file bookmark and a `folder::member` request for the
second page both displayed the first. In `25eab40`,
[VolumeLocation](../QuickViewer/src/models/volumelocation.cpp) distinguishes
a directory, loose image and explicit member at the entry point. The
window, builder and page cache agree on the root and member. Existing
archive bookmarks retain their spelling. All three new checks, including
an image-like directory name, passed with the full functional suite and
visual comparisons in `brel/runs/20261229T1147117235071Z`.

## Page selection and prefetch

In `brel/runs/20261229T1150186712126Z`, switching a final two-page
spread back to one page left the volume's cursor on the last page.
Next then refused to show that page. `8806c7c` removed the volume cursor.
PageManager owns the selection. [PageNavigation](../QuickViewer/src/models/pagenavigation.h)
derives adjacent indices, pairing and slider bounds. Inactive volumes
remember one bookmark. [The read order](../QuickViewer/src/models/prefetch.h)
uses spans of fixed offsets, filtered to fit the cache. Read scheduling
accepts an index, direction and target dimensions. The Windows build
defines `NOMINMAX` for the viewer and driver after an SDK macro collision
in `20261229T1154219036769Z`.

The regression and read-order tests passed at `20261229T1155234009544Z`.
The original dual-page capture displayed pages 9 and 10 but reported
page 9 alone. Updating the spread now refreshes the label, slider and
status text. The 2,259 differing pixels in the 1024 × 740 capture were
all in rows 701–735 below the image. Keep the corrected `dual.png` from
that run for comparison. The label assertions passed in
`20261229T1157475441117Z`. The two other captures, rendered pixels,
filters and shortcuts matched Phase 3.

## Shortcuts

In `brel/runs/20261229T1201143866137Z`, an action had two plain arrow
bindings. Switching to scroll mode left one of them active. In `7640203`,
[ViewerShortcuts](../QuickViewer/src/viewershortcuts.cpp) applies each
action's full list once. MainWindow owns the bindings. The form object
names match the saved IDs and the translation context is unchanged.
Lookup definitions live outside the shared header to avoid premature
template instantiation in the pinned action library (`20261229T1204076063618Z`).
The scrolling case passed in `20261229T1207579925031Z`.

The group check in `20261229T1209004965332Z` counted 86 rows for 83 actions
in the Windows build. `d6fc3d0` keeps Show Toolbar in View and removes
three duplicate registrations in Context Menu. Both editors have one row
per action. In `brel/runs/20261229T1209481752526Z`, the functional suites,
captures and shortcut dump passed. All eight INI files matched the first
run after normalizing temporary paths.

## Preferences and recent paths

The path-order checks passed before the move. History menu actions held
no path in `brel/runs/20261229T1211410829258Z`. The selection handler
parsed the visible label. `ebc1e2e` stores the path separately, escapes
ampersands and leaves entries beyond the shortcut alphabet unnumbered.
The menu and recent-path checks passed in `20261229T1213185207390Z`.

In `0661d56`, [ViewerProfile](../QuickViewer/src/models/viewerprofile.h)
owns typed preferences, history and bookmarks. The application owns that
profile, applies translations and styles, and resolves paths. A single
[mapping](../QuickViewer/src/models/viewerprofile.cpp) reads and writes
the existing keys. The language selector still owns its text preference.
PageManager takes the profile and progress store by reference. Fullscreen
callbacks capture the frame pointer by value.

`brel/runs/20261229T1216433867522Z` passed after switching callers.
`20261229T1218371505963Z` also covered an isolated INI with unrecognized
colors and enum names, negative list limits and unrelated keys. All eight
saved profiles, shortcuts, filters and pixel checks still matched.

## Image data and rendering

[ImageContent](../QuickViewer/src/models/imagecontent.h) holds source
pixels, metadata and a fitted raster. PageContent owns scene items. It asks
FittedRaster to check the target, source identity and filter before
accepting a resize. ImageView passes adjustments into painting.
`7c436fe` removed the pointer from the displayed page to its view.
Rendering and animation checks passed in `brel/runs/20261229T1223004661754Z`.

An independent profile requested 64 × 32 pixels but received 320 × 160 in
`20261229T1225129809667Z`. In `0840654`, [ImageDecoder](../QuickViewer/src/models/imagedecoder.cpp)
takes the input bytes and a settings snapshot. A volume receives explicit
updates on its owning thread. A change to decoding drops source pixels.
A filter change keeps them. Both cases passed in `20261229T1226303129561Z`.

`5b13903` moves pages into the spread and shares immutable camera
metadata between cached, selected and displayed copies. In
`brel/runs/20261229T1230110926215Z` all eight orientation cases checked
the shared record and the painted corners. Captures, settings, rendering
checks and shortcuts still matched.

## Catalog titles and covers

`017e681` exercised a batch with two successful imports and a missing
folder, committed results, tag types, final progress and a snapshot held
across deletion. The checks passed before the move in
`brel/runs/20261229T1232470059611Z`. In `fb23235`,
[CatalogTitle](../QuickViewer/src/models/catalog/catalogtitle.cpp)
parses names using string buffers, retaining the stored tag IDs.
[VolumeScan](../QuickViewer/src/models/catalog/volumescan.cpp)
takes a path and captured options. It returns child names, cover bytes
and metadata without holding SQL state. The independent title and scan
checks in `20261229T1235107710052Z` covered Unicode, grouping, numeric
order, an incomplete first file and archive discovery. All functional
and capture comparisons passed.

## Catalog jobs and snapshots

`e0545d4` gives the UI and each active indexer a separate
[CatalogStore](../QuickViewer/src/models/catalog/catalogstore.cpp).
A worker receives a path, requests and options. A Qt promise delivers
one result per request, including failures. Only committed records
produce a creation signal. The UI keeps its last successful snapshot
on a failed read and refreshes again after a read begun during indexing.
Shutdown cancels and joins the job before the UI connection is closed.

[Catalog writes](../QuickViewer/src/models/catalog/catalogwriter.cpp)
use one transaction per catalog. Its statements and tag IDs expire on
commit or rollback. The scan queue limits active covers to the pool
capacity available alongside the writer and drains them on every exit.
The single-worker path scans inline. Existing databases and schema
resources are unchanged.

`brel/runs/20261229T1239524866302Z` passed the hierarchy, cancellation,
deletion, failure, retry and connection lifetime cases.
`20261229T1241063182140Z` also rolled back an import after allocating a
tag, then imported the same tag successfully on a one-thread pool.
Profiles and capture comparisons passed.

## Catalog controls

All four new control checks failed in `brel/runs/20261229T1242571836821Z`.
The management item selected icon-only mode, the two menus disagreed on
display mode and the search option did not update existing results.
`a8c6593` routes panel actions through the main exclusive group, keeps the
local translated labels and opens the management dialog. The window owns
its catalog manager. [CatalogFilter](../QuickViewer/src/models/catalog/catalogfilter.cpp)
selects indices into a single list. The [model](../QuickViewer/src/catalog/volumeitemmodel.cpp)
uses that snapshot for rows, titles, covers and activation. It supplies
the same dimensions for size hints and the grid.

`brel/runs/20261229T1246331354216Z` passed all four cases, the existing
catalog navigation cases and the rendering, shortcut and profile checks.
The form has five valid connections and the viewer log contained no
connection or database lifetime warnings.

## Build boundaries

The viewer and its test driver build with
`-DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON`. The first functional run
(`bheaders/runs/20261229T1253443913852Z`) stopped during the location
cases with a heap error and a watcher warning. The same warning occurred
in previous successful runs. `d592e6e` keeps the watched fixture folders
alive across rows. The warning disappeared and the suite passed twice
(`20261229T1255571700973Z` and `20261229T1257559523976Z`). This does not
establish the exact cause of the original crash.

`f7e86a4` limits the default precompiled headers to Qt. A model change no
longer invalidates a header containing every viewer component.
`brel/runs/20261229T1257061334651Z` passed with the same captures,
shortcut map and normalized profiles.

## Input routing

A right click picked up a stale Ctrl modifier in
`brel/runs/20261229T1259357135738Z`. Using the press event's own modifiers
then exposed a second click on release after right-button zoom
(`20261229T1302358971205Z`). `de28bc1` gives each window a
[ViewerInput](../QuickViewer/src/viewerinput.cpp) for gestures and key
dispatch. Wheel bindings, including zoom, have one handler. The image
view keeps scrolling and loupe behavior and knows nothing about action
names. Replacing the viewport reattaches the filter.

The checks passed through the view and its viewport
(`20261229T1303311839955Z` and `20261229T1304552508548Z`), including
customized keys, Ctrl-click, plain click, repeated release, wheel zoom
and touch. The captures and all eight profiles matched.

## Caption formatting

In `brel/runs/20261229T1306536666825Z`, a literal `%1` in a file name
became the application name, `%Q` repeated the first page in both reading
directions and hiding the status bar changed the window title inconsistently.
In `3aa2ae2` the [formatter](../QuickViewer/src/models/imagestring.cpp)
uses a spread of values. One pass over a string view emits the requested
fields. The preview needs no graphic items, image allocation or mock page
manager. The viewer resolves full paths only for formats using `%Q`. The
window composes its title from the current status or title format.

All four rows and existing preview and rendering checks passed in
`brel/runs/20261229T1309337569094Z`. The normalized profiles and captures
matched.

## Scene ownership

`brel/runs/20261229T1312352561503Z` showed the right-aligned fullscreen
label at pixel 599 after resizing the viewport to 900 pixels wide.
`b69f962` makes the page own its graphic and one label with a painted
background. Text, position, hiding and teardown are tested. The image
view publishes a read-only collection of displayed pages. `5f3afa4`
groups [scene items](../QuickViewer/src/rendering/pagecontent.cpp),
[layout](../QuickViewer/src/rendering/pagelayout.cpp) and
[shaders](../QuickViewer/src/rendering/shadermanager.cpp) together.

`brel/runs/20261229T1314519117290Z` and `20261229T1316333491038Z` passed
including split pages, asynchronous resizing, animation and scene item
lifetimes. Captures and profiles matched.

## Reusing fitted pixels

`brel/runs/20261229T1318506087616Z` showed that replacing the source of a
prefitted image could keep old pixels at the same size and filter.
`d42bbea` makes [FittedRaster](../QuickViewer/src/models/imagecontent.h)
own the source key, target, filter, result and failure state. Decoding,
prefetch and display use the same validity rule. A completed worker can
publish only for the current request. The decoded size comes from the
image itself.

`brel/runs/20261229T1320113321312Z` verified reuse and invalidation.
`20261229T1322011082434Z` also passed a deliberately late completion,
failure suppression and retry after a target change. All captures,
filters, shortcuts and profiles matched.

## Test organization

`906838b` keeps the [fixture and slot order](../qvtest/tst_viewer.h)
together. The [driver](../qvtest/tst_viewer.cpp) covers startup, fixture
generation and final receipts. Nine files split the tests by subject.
[Measured workloads](../qvtest/viewer/workloads.cpp) keep their original
place in the session.

All 135 slot bodies matched the previous revision after removing the
class indentation. `brel/runs/20261229T1325593368896Z` matched all 163
viewer rows including the four deliberate skips and all five forwarding
rows in order. `bheaders/runs/20261229T1327550532219Z` passed again
without precompiled headers.

## Final Windows checks

At `96e1533`, each configuration passed 51 loader, 159 viewer and
five forwarding checks. Four timed viewer cases were skipped by design.
The table includes the additional codec checks. Each build started in an
empty directory. The codec-free row gives the first successful rerun.

| Configuration | JPEG XL | HEIF | Total passed | Receipt |
| --- | ---: | ---: | ---: | --- |
| Release | 10 | 12 | 237 | `bfinal/runs/20261229T1329248688573Z` |
| Debug | 10 | 12 | 237 | `bfinaldbg/runs/20261229T1332060522710Z` |
| Neither optional codec | off | off | 215 | `bfinalmin/runs/20261229T1338452727717Z` |
| JPEG XL only | 10 | off | 225 | `bfinaljxl/runs/20261229T1340042138379Z` |
| HEIF only | off | 12 | 227 | `bfinalheif/runs/20261229T1342335778837Z` |

The first run without either codec (`bfinalmin/runs/20261229T1335116251042Z`)
had one failure. Windows denied `QSaveFile::commit()` when the test
replaced a watched PNG during a partial write. Two fresh-profile reruns
of the same binary and runtime passed. The second was
`20261229T1339255844881Z`. The reader allows delete sharing and closes
the file after copying the bytes. The exact cause is still unknown.
No assertion was weakened or made conditional.

Each optional codec configuration rejected a missing SDK for each
enabled plugin. The runner also rejected a copy of the full runtime missing
`imageformats/qjxl.dll` (`bfinal/runs/20261229T1334033279163Z`).
CTest passed at `bfinal/runs/20261229T1335494229481Z`. Captures, shortcuts,
filters and rendered pixel results matched the corresponding Phase 3
configuration, with the [corrected label](#page-selection-and-prefetch)
in the dual-page capture.

The default Release build used MSVC's latest mode. To exercise the
fallback with the same compiler, the isolated `blean` build used a
CMake project include to remove `cxx_std_23` and `cxx_std_26` from the
available feature list for that build. Ninja used `-std:c++20` and kept
the vendor units at C++17. The application linked with Luminor and
test targets disabled. The project configuration was unchanged.

### Package and source archive

The local 1.5.0 installer matched all 189 staged paths. Only QuickViewer,
its association helper, QSVGNative and the two image plugins changed by
hash from Phase 3. Seven launches passed at
`package-checks/20261229T1335145201491Z`. The disposable clean file check
passed at `file-checks/20261229T1335254519783Z`. The staged suite passed
with 30 separate forwarding profiles and 150 forwarding assertions at
`bfinal/runs/20261229T1340206623134Z`.

The [exporter](../scripts/export-source.ps1) included 5,971 source files
and a manifest with 18 dependency pins. Fifteen are direct submodules.
No pin changed. The archive
`bsource/QuickViewer-96e1533cd632-source.zip` passed SHA-256 and
manifest checks after extraction. A clean Release build reused the local
SDKs and samples outside the checkout. All 237 checks passed in
`build/rel/runs/20261229T1335551011207Z` there. The staged and exported
runs matched the eight normalized profiles and all capture checks.

These local artifacts describe the verified code before this final
documentation update. Both digests are SHA-256.

| Artifact under `build/` | Digest |
| --- | --- |
| `bfinal/dist/QuickViewer-1.5.0-windows-x64-setup.exe` | `803566c9545b238573183b2dbca10d212c4677e04e2924b71c72c07020c0efde` |
| `bsource/QuickViewer-96e1533cd632-source.zip` | `287fd3af537ebcb4c910d72bf1e5483a3cd9f400322218f8308f7e23d360f638` |

## Paired measurements

Use `build/bfinal/runs/20261229T1349155448092Z` as the Phase 3b
`-ReferenceRun` for [Phase 4](../plans/modernization.md#4-optimize-for-speed).
Keep this run, the earlier references and their runtimes intact.

On 2026-12-29, after the user paused background tasks, the
[Windows runner](../scripts/test-windows.ps1) alternated the saved driver
and the Release build at `96e1533` (Qt 6.12.1) in six pairs per reference.
Both runs used `-ViewerRuns 6 -NavigationCycles 10` and
`-WorkloadDir build/leg-measurements`. All 35 workload hashes matched,
including six private PNG and JPEG XL images. Each process used a fresh
profile. The first pair includes warm-up with existing OS caches.

| Reference | Saved run | Paired run | First startup (ms), reference / Phase 3b |
| --- | --- | --- | ---: |
| Phase 0, `8c26445`, Qt 6.9.0 | `baseline-fixed/runs/20261228T1531122179894Z` | `bfinal/runs/20261229T1345457694530Z` | 359.593 / 201.692 |
| Phase 3, `233c31e`, Qt 6.12.1 | `p3final/runs/20261229T1107501720172Z` | `bfinal/runs/20261229T1349155448092Z` | 250.821 / 133.217 |

All 12 pairs passed. Each Phase 3b viewer ran 163 checks, Phase 3 ran
135 and Phase 0 ran 12. The [reader](../scripts/measure-viewer.ps1)
reported matching pixels on shared checks and no missing inputs.
Every launch reproduced its own build's captures and shortcuts.
Against Phase 3, only the [dual-page label](#page-selection-and-prefetch)
changed in the captures. The other two images and shortcut list matched
byte for byte. Filters, resizing, adjustments and folder handling matched.
All 8,322 settings values matched across 48 Phase 3 profile comparisons
after normalizing temporary paths.

### Repeat results

Each cell gives **median / p95** in milliseconds unless marked. Read
the two comparisons separately. Each column covers five repeat launches,
950 turns per direction, 30 jumps, 30 frame intervals, 50 browsing
samples and 15 decodes per private format. In rows with five observations,
p95 is the maximum. Phase 0 did not record a usable thumbnail. That
measurement includes retrieval from the completed catalog and excludes
painting. The [offscreen protocol](verification.md#measurement-protocol)
does not measure display latency or a cold OS cache.

| Check | Phase 0 | Phase 3b paired with 0 | Phase 3 | Phase 3b paired with 3 |
| --- | ---: | ---: | ---: | ---: |
| Host CPU before launch (%) | 64 / 66 | 60 / 68 | 31 / 35 | 31 / 38 |
| Startup | 309.817 / 352.508 | 262.898 / 307.913 | 162.131 / 237.379 | 158.61 / 186.465 |
| Open | 20.387 / 26.407 | 15.106 / 15.979 | 7.967 / 10.1 | 7.431 / 7.502 |
| Next page | 1.867 / 3.418 | 2.837 / 4.473 | 1.119 / 1.443 | 1.073 / 1.331 |
| Previous page | 1.819 / 3.056 | 2.749 / 4.462 | 1.111 / 1.421 | 1.064 / 1.297 |
| Jump | 1.994 / 2.897 | 3.044 / 3.925 | 1.093 / 1.565 | 1.051 / 1.261 |
| Eight-page burst | 1.945 / 3.258 | 5.167 / 11.701 | 2.27 / 3.469 | 2.089 / 3.068 |
| Zoom | 10.289 / 10.971 | 8.617 / 10.214 | 2.885 / 2.901 | 2.957 / 3.313 |
| Resize | 8.214 / 10.49 | 6.656 / 8.176 | 2.389 / 2.522 | 2.388 / 2.416 |
| Frame interval | 109.001 / 230.317 | 108.673 / 123.93 | 108.609 / 124.143 | 108.527 / 124.339 |
| First progress message | 2.718 / 3.572 | 12.861 / 22.706 | 9.892 / 15.324 | 6.651 / 7.615 |
| First usable thumbnail | — | 59.832 / 78.498 | 31.346 / 33.561 | 33.567 / 35.621 |
| Catalog | 54.792 / 66.422 | 59.267 / 77.488 | 30.889 / 33.092 | 33.131 / 35.171 |
| Covers per second | 219.011 / 262.525 | 202.474 / 238.308 | 388.489 / 403.264 | 362.201 / 379.811 |
| Longest catalog event gap | 1.919 / 2.9 | 2.455 / 3.26 | 1.513 / 1.615 | 1.559 / 1.593 |
| Cancel indexing | 10.201 / 13.38 | 7.603 / 7.971 | 4.45 / 5.196 | 4.242 / 4.393 |
| Pages ready (%) | 100 / 100 | 100 / 100 | 100 / 100 | 100 / 100 |
| Interim frames (count) | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| Browsing (MiB) | 87.688 / 87.809 | 85.84 / 85.93 | 85.977 / 86.098 | 85.797 / 85.965 |
| Browsing handles (count) | 306 / 306 | 294 / 294 | 294 / 294 | 294 / 294 |
| Private JXL decode | 132.112 / 144.679 | 132.289 / 146.417 | 89.022 / 94.147 | 86.686 / 92.742 |
| Private PNG decode | 208.849 / 228.309 | 198.347 / 234.088 | 163.493 / 175.109 | 162.544 / 175.078 |

### Interpreting the pairs

- With the same Qt version as Phase 3, Phase 3b opened images sooner
  in every repeat pair, by 0.022–2.668 ms. Startup and the eight-page
  burst were faster in four pairs. Forward and reverse medians improved
  in three. Every repeat reported all pages ready and zero interim frames.
- The first progress message arrived 0.830–9.034 ms earlier than in Phase 3.
  The first usable thumbnail and full catalog took longer in three pairs.
  Catalog differences ranged from 1.498 ms faster to 5.073 ms slower.
  Zoom took longer in four pairs. Median handle counts were unchanged.
- Against Phase 0, page turns in both directions, jumps and bursts took
  longer in every repeat pair. The extra time per burst ranged from
  2.263 to 8.443 ms. Host load was much higher during this comparison.
  Different Qt versions and driver coverage also limit attribution.
  These results identify profiling priorities. They do not establish
  a general speed improvement.

## Remaining work

1. In Phase 4, profile page turns and bursts first. Compare with Phase 0
   and the saved Phase 3b run under similar, quieter host loads. Trace
   catalog work through the first usable thumbnail and examine zoom
   separately. Ask the user to pause background tasks before timing.
2. If the [test crash](#build-boundaries) recurs, capture the failing
   stack. If [file replacement](#final-windows-checks) fails again,
   check which processes have the file open and record the Windows error.
3. The [distribution checks](distribution.md) for a clean Windows system
   and a real installation and upgrade are still open. Native macOS and
   Unix builds and the private OpenGL path remain unverified. No version
   change, installation or publication was part of Phase 3b.
