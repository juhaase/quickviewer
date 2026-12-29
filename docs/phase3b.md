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
