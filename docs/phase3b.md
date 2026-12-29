# Phase 3b architecture

## Scope and baseline

The [plan](../plans/modernization.md#3b-architectural-cleanup) keeps the
[Phase 3 source rules](phase3.md#source-budget). Before edits on
2026-12-29, counter v1 reported 22,924 lines in 105 files at
`6f8e3586bc7d9b1b6389296d6c1022b0e1e39f17`. The Phase 2 ceiling remains
24,011 lines in 103 files at `666821ccf51cab95afea9bec2765aac97d21f3a3`.

```powershell
./scripts/count-source.ps1 666821c
./scripts/count-source.ps1 6f8e358
```

Preserve both [saved reference builds](phase3.md#paired-measurements).
Keep their drivers, runtime and inputs intact. Functional runs use
`-ViewerChecks` to exclude timed workloads. Local receipt paths below
are relative to `build/` unless stated otherwise.

## Language mode

The initial clean Release suite passed in `brel/runs/20261229T1131219498979Z`.
The first build in the newer mode exposed ambiguous equality for
`ImageRetouch` in `20261229T1133598328003Z`. In `6a3ba32` the compiler
compares its three fields directly. The [build guide](../HowToBuild.md)
describes the C++20 minimum. Ninja selected `/std:c++latest` with
MSVC 19.53.37101 for 172 compilation steps and C++17 for 11 vendor steps.
The Release rerun at `20261229T1135227059189Z` passed 209 functional
checks. The three PNG captures, shortcuts, filters, resizing and adjustment
results matched Phase 3. Next, remove GUI references from volume work.

## Viewport and workers

`0e889b9` checked the initial view size and a real resize before the move
(`brel/runs/20261229T1138473015356Z`). In `91857ff`, ImageView publishes
the viewport size when attached and after each resize. PageManager passes
that size by value. VolumeManager has no view or page-manager pointer.
The builder remembers the requesting thread for delivery. Only the owner
changes selection after a sort or shuffle. Resize reentry belongs to the
individual view. The same checks, reader thread-affinity tests and pixel
and shortcut comparisons passed in `brel/runs/20261229T1140539698620Z`.
Next, make file and archive selection consistent across entry points.

## Opening books

`brel/runs/20261229T1143562513811Z` reproduced two ways to open the
wrong image. A file bookmark and a `folder::member` request for the
second page both displayed the first. In `25eab40`,
[VolumeLocation](../QuickViewer/src/models/volumelocation.cpp) distinguishes
a directory, loose image and explicit member at the entry point. The
window, builder and page cache agree on the root and member. Existing
archive bookmarks retain their spelling. All three new checks, including
an image-like directory name, passed with the full functional suite and
visual comparisons in `brel/runs/20261229T1147117235071Z`. Next, separate
navigation from the cache's prefetch position.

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
filters and shortcuts matched Phase 3. Next, bind actions in the UI and
separate preferences from application startup.

## Shortcuts

In `brel/runs/20261229T1201143866137Z`, scrolling left one plain arrow
bound when two were associated with the same action. In `7640203`,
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
run after normalizing temporary paths. Next, isolate the preferences.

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
saved profiles, shortcuts, filters and pixel checks still matched. Next,
use explicit rendering inputs throughout the image pipeline.

## Image data and rendering

[ImageContent](../QuickViewer/src/models/imagecontent.h) holds source
pixels, metadata and a fitted raster. PageContent owns scene items and
checks the target, source identity and filter before accepting a resize.
ImageView passes adjustments into painting. In `7c436fe` there is no
pointer back from a displayed page to its view. The rendering and
animation checks passed in `brel/runs/20261229T1223004661754Z`.

An independent profile requested 64 × 32 pixels but received 320 × 160 in
`20261229T1225129809667Z`. In `0840654`, [ImageDecoder](../QuickViewer/src/models/imagedecoder.cpp)
takes the input bytes and a settings snapshot. A volume receives explicit
updates on its owning thread. A change to decoding drops source pixels.
A filter change keeps them. Both cases passed in `20261229T1226303129561Z`.

`5b13903` moves pages into the spread and shares immutable camera
metadata between cached, selected and displayed copies. In
`brel/runs/20261229T1230110926215Z` all eight orientation cases checked
the shared record and the painted corners. Captures, settings, rendering
checks and shortcuts still matched. Next, separate catalog operations.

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
and capture comparisons passed. Next, isolate the catalog connections.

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
Profiles and capture comparisons passed. Next, check catalog controls
against the stored settings and displayed rows.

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
connection or database lifetime warnings. Next, check include boundaries.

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
shortcut map and normalized profiles. Next, check input dispatch.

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
and touch. The captures and all eight profiles matched. Next, separate
caption formatting from graphical resources.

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
matched. Next, check the scene items left after removing preview pages.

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
lifetimes. Captures and profiles matched. Next, check when precomputed
pixels can be reused.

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
filters, shortcuts and profiles matched. Next, organize the viewer tests
without changing their order or measurements.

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
without precompiled headers. Next, rebuild from a clean tree and verify
the staged and exported applications.
