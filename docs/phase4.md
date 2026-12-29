# Phase 4 performance

[Plan](../plans/modernization.md#4-optimize-for-speed) ·
[Phase 3b architecture](phase3b.md#where-to-make-changes) ·
[Measurement protocol](verification.md#measurement-protocol)

## Results at a glance

The [two warm comparisons](#variation-against-phase-3b) against Phase 3b
favored Phase 4 on every pair for navigation, the first usable thumbnail
and indexing. Eight-page bursts took 35–43% less time. Typical file opens
improved. The slowest open varied between runs. Phase 0 still leads on
cached turns. The [full results](#paired-measurements) keep the first
launch, repeated workload and long sessions separate.

| Change | Evidence and trade-off |
| --- | --- |
| [Navigation](#navigation-experiments) | Reuse a bounded set of watches and reduce metadata overhead. Continue checking for file changes on a hit. |
| [Catalog](#catalog-scheduling) | Let the database writer scan a cover while waiting. Preserve order and serial writes. |
| [Resizing](#high-quality-cpu-resizing) | Convert rows with runtime-dispatched AVX2 or portable C++. Preserve pixel values and the selected filter. |
| [Large pages](#opening-large-pages) | Give the first JPEG XL page priority. The complete six-image sequence takes slightly longer. |
| [Startup](#overlap-launch-decoding-and-ui-setup) | Decode while constructing controls when a viewport is unnecessary. The large PNG reached first paint about 23% sooner. |
| [Inactive books](#inactive-books) | Retain the saved spread and release other large rasters. A later page may need decoding again. |
| [ZIP](#zip-readers) | Allow two independent reads. Batch throughput improved, individual turn times varied. |

See the [Windows checks](#final-windows-checks) and [remaining limits](#next-comparison).

## Acceptance criteria

The starting tree is `418f4abca21f699dd1b3091a273774a7e980fda6`. The user
prioritized speed over source length for Phase 4. Correct pixels, current
pages, compatible settings and a responsive, bounded working set still
matter. A smaller source count is welcome. It is not a gate.

Use these saved Release references with their original kits and all 35
input hashes. Paths to receipts below are relative to `build/`.

| Code | Run | Purpose |
| --- | --- | --- |
| Phase 3b, `96e1533` | `bfinal/runs/20261229T1349155448092Z` | Same Qt 6.12.1 build, regression limits and paired comparison |
| Phase 0, `8c26445` | `baseline-fixed/runs/20261228T1531122179894Z` | Original Qt 6.9.0 baseline for comparison across phases |

### Limits set before tuning

For each metric, take the five individual repeat medians from the
[Phase 3b comparison with Phase 3](phase3b.md#paired-measurements).
Use `-ByTrial` with [the reader](../scripts/measure-viewer.ps1) and skip
the first pair. The relative median absolute deviation (MAD) is the
median absolute distance from their median divided by that median.
The alert threshold is twice the relative MAD rounded up to a whole
percent, with a 5% minimum and a 15% maximum. The values below come
from the reader's three-decimal projections.

| Workload | Relative MAD | Alert |
| --- | ---: | ---: |
| Startup | 10.8% | 15% |
| First progress message | 7.3% | 15% |
| Open | 0.5% | 5% |
| Next page | 2.9% | 6% |
| Previous page | 3.7% | 8% |
| Jump | 5.7% | 12% |
| Eight-page burst | 3.8% | 8% |
| Zoom | 7.7% | 15% |
| Resize | 1.2% | 5% |
| Frame interval | 0.1% | 5% |
| First usable thumbnail | 4.6% | 10% |
| Catalog | 4.6% | 10% |
| Longest catalog event gap | 2.2% | 5% |
| Cancel indexing | 1.6% | 5% |
| Peak threads | 1.1% | 5% |
| Process CPU time | 1.3% | 5% |
| Peak working set | 0.1% | 5% |
| Working set after close | 0.3% | 5% |
| Browsing (MiB) | 0.1% | 5% |
| Private JXL decode | 3.0% | 6% |
| Private PNG decode | 2.0% | 5% |

Compare with the reference **in the same session**. Use these thresholds
to flag slower pooled medians or p95s and higher resource use. Review
paired deltas and load for each alert. A five-sample p95 is a maximum.
Repeat ambiguous comparisons before attributing a regression or gain.
Flag any new incorrect or interim frame, persistent handle growth or
drop in ready pages. Review any pixel or profile change. Compare total
CPU and process peaks only for equivalent test coverage.

Keep an optimization when the targeted change beats normal variation
in repeated measurements, wins at least four of five paired repeats and
introduces no material regressions. Use profiles to explain the result.
Check both typical and tail latency. Diagnostic runs can isolate a cost.
Only matched full runs support an end-to-end speed claim.

## Initial profile

The [opt-in driver](verification.md#profiling-a-change) at `41e580a`
passed the functional suite (`p4probe/runs/20261229T1421293573535Z`,
237 passes, five deliberate skips). The user paused background tasks
for the Phase 4 measurements. The first six launches used
`-ProfileViewer -ViewerRuns 6 -NavigationCycles 10` with the same six
additional private images as Phase 3b. The reference for the profiling
experiments is `p4probe/runs/20261229T1424139910734Z`.
Median CPU load before repeat launches was 33%.

The table shows medians of the five repeat process summaries. Times
include nested stages. For example, page selection includes checks for
changed files. Drawing includes both the actual paint and the one-pixel
capture used to verify it. Each peak counts active calls to that stage.

| Interval | Stage | Calls | Peak | Mean per call (µs) | Longest (ms) |
| --- | --- | ---: | ---: | ---: | ---: |
| turns | SelectPage | 380 | 1 | 269.265 | 0.609 |
| turns | WatchFiles | 381 | 1 | 102.332 | 0.248 |
| turns | StatFile | 380 | 1 | 86.224 | 0.256 |
| turns | AwaitPage | 380 | 1 | 0.926 | 0.003 |
| turns | ToPixmap | 380 | 1 | 2.299 | 0.007 |
| turns | DrawPixmap | 760 | 1 | 91.697 | 0.32 |
| open | DecodePage | 8 | 8 | 3200.525 | 3.599 |
| pages.cbz | ArchiveJob | 12 | 8 | 788.133 | 1.257 |
| pages.7z | ArchiveJob | 12 | 8 | 231.575 | 0.295 |
| index | ReadCover | 12 | 2 | 3345.225 | 3.591 |
| index | EncodeCover | 12 | 2 | 204.858 | 0.331 |
| index | FinalizeCatalog | 1 | 1 | 3976.1 | 3.976 |
| alpha | ScalePage | 5 | 1 | 36810.26 | 38.334 |
| opaque | ScalePage | 5 | 1 | 18372.98 | 19.049 |
| heif | ReadImage | 3 | 3 | 8660.8 | 18.346 |
| jxl | ReadImage | 3 | 3 | 176841.767 | 247.032 |
| png | ReadImage | 3 | 3 | 172654.367 | 185.231 |

- Every measured turn had a ready cache entry. File metadata and watcher
  changes took most of the synchronous selection time. Copying an image
  into a pixmap was inexpensive. First try reducing filesystem work.
- CBZ and 7z jobs shared a reader lock. Inspect queue order and redundant
  archive reads. The foreground page should not wait behind speculative
  reads. The [directory reader](../fileloader/fileloaderdirectory.cpp)
  takes independent byte snapshots.
- The three-thread catalog workload used one writer and two cover workers.
  A cover decoded the entire image before scaling. Most worker time was
  in reading and decoding. Check how much work the waiting writer can do.
- The three 2,980 × 4,160 JPEG XL decodes overlapped on Qt workers and
  shared the [plugin pool](../qjxl/qjxl.cpp) of up to 24 helpers. Three
  [HEIF](../qheif/qheif.cpp) jobs also overlapped. Each permits up to
  eight tile or codec threads on this host. Compare batch latency with
  individual decodes before adding workers. Packing the common decoded
  images took very little time. The separate large-image CPU resize
  probe showed more scope for improvement, particularly with alpha.

## Navigation experiments

All paired profiles here use a warm-up and five alternating repeats.
Times use milliseconds unless marked. Each functional run also checks
the app, loaders, installed codecs and forwarding. For each comparison
the runner saved a copy of the tested runtime. Matching rendered pixels,
shortcuts, captures, ready pages and interim frames are required.

### File modification time

`fe7c022` compares the file modification instant in UTC on Qt 6.6 and
newer. It keeps the size and time check even on a hit, so a deletion or
replacement before notification is still visible. The functional run
was `p4tune/runs/20261229T1427068648879Z`. Against `41e580a`
(`p4tune/runs/20261229T1428250855609Z`), the average metadata check per
turn fell in every repeat pair (median 112.382 → 96.299 µs).
Forward turns improved in five pairs and reverse in four. Load varied.
Open, jump, burst and resize alerts need review on the full comparison.
Keep the simpler time conversion.

### Recent file watches

The extended bulk-move test revisits an evicted page and overwrites it.
It passed before and after the change (`p4tune/runs/20261229T1431141949922Z`
and `p4tune/runs/20261229T1432040245506Z`). `f71a762` keeps existing
watches when revisiting pages, bounded by the image cache and 32 paths.
The Qt watcher remains the source of truth after moves or replacements.

Compared with `fe7c022` in `p4tune/runs/20261229T1432372365611Z`, the average
watcher cost per turn dropped from 167.966 to 13.368 µs at the median.
The burst improved in four pairs (3.204 → 2.332 ms), jumps in five and
reverse turns in four. Browsing handles stayed at 294. Host CPU ranged
from 26% to 79% including warm-up. Check open and zoom again at lower
load. Keep the bounded watches.

### Metadata lookup

`75f760e` queries both attributes of a regular Windows file in one call.
Other platforms, long paths, reparse points and failed queries use Qt.
Tests compare the live version with the scan and check missing files
and directories (`p4tune/runs/20261229T1435487470959Z`).

The first comparison with `f71a762` (`p4tune/runs/20261229T1436518281146Z`)
favored the candidate even on unchanged drawing code. The repeat
(`p4tune/runs/20261229T1438467146392Z`) had equal median host load.
The metadata check improved in every repeat pair (median
85.873 → 76.822 µs). Turns improved in four forward and five reverse
pairs (1.03 → 0.938 and 1.018 → 0.914 ms). Retain the fast path.

## Catalog scheduling

`e0667f4` lets the writer scan one more cover if it would otherwise
wait for the next job. The result joins the queue in discovery order.
All database writes remain serial. The single-thread fallback, rollback
and shutdown tests passed in `p4tune/runs/20261229T1440558660094Z`.

Against `75f760e` (`p4tune/runs/20261229T1441434067387Z`), the same three
threads handled up to three concurrent scans instead of two. Median
catalog time was 32.082 → 26.005 ms, first usable thumbnail
32.663 → 26.564 ms and covers per second 374.039 → 461.444.
Both latency measures improved in all five pairs. Both sides had 16%
median host load. The longest event gap stayed within the alert band.
Review the cancellation maximum and the whole-process thread peak
again with the full driver. Keep the extra work on the writer.

## High-quality CPU resizing

`03cf840` separated packed pixels from zimg's planar buffers.
`752197a` added [AVX2 row conversion](../zimg/pixelrows_avx2.cpp).
The bundled CPU detector checks both hardware and OS support. Other
targets and partial rows use [portable C++](../zimg/pixelrows.cpp).
Both paths retain the original kernels, alpha precision and rounding.
In `a78d18e`, a separate object target removed MSVC's conflicting
whole-program flags without exposing the rest of the build to AVX2.

The functional runs at `p4tune/runs/20261229T1444459117178Z`,
`p4tune/runs/20261229T1445488635422Z` and
`p4tune/runs/20261229T1448101095586Z` cover the portable refactor,
AVX2 and final object target. Tests include unaligned slices, tails,
65,536 color/alpha pairs and all 16,777,216 filtered channel/alpha
combinations. Twelve filter results, three adjustments, captures and
shortcuts matched. The first fallback configuration used mixed Qt path
separators and failed validation (`p4portable/runs/20261229T1449032210568Z`).
With a normalized path, `-DQV_WITH_AVX2_ROWS=OFF` excluded the object
and passed all 238 checks (`p4scalar/runs/20261229T1449296158653Z`).

The probe resizes 4096 × 3072 to 1440 × 1080 with bicubic filtering.
The first comparison with `e0667f4` (`p4tune/runs/20261229T1446227395036Z`)
gave medians of 17.291 → 11.574 ms for opaque pixels and
35.204 → 17.506 ms for translucent pixels. The repeat with the final
object target (`p4tune/runs/20261229T1450498926636Z`) had higher host
load (43% median on both sides). The opaque and translucent medians
were 40.82 → 24.397 and 66.522 → 41.893 ms. All five repeat pairs
improved in both comparisons, with matching large-image hashes.
Retain SIMD conversion. This probe measures high-quality CPU resampling
separately from ordinary bilinear display.

### File opens and presentation

`46675bf` passed the functional run at `p4tune/runs/20261229T1453163155380Z`.
The next six launches (`p4tune/runs/20261229T1453573961696Z`, 33% median
host CPU) trace the [file association path](../QuickViewer/src/models/volumemanagerbuilder.cpp)
on a folder of six 2980 × 4160 images. Each pass starts on the first
file of the named type, then advances through the mixed folder without
a pause. Times are cumulative through the worker and page cache.
They exclude the actual window paint. The same MAD rule sets these
additional thresholds before changing the queue.

| Starting file | Pages | Median (ms) | p95 (ms) | Relative MAD | Alert |
| --- | ---: | ---: | ---: | ---: | ---: |
| JXL | 1 | 317.558 | 442.347 | 15.8% | 15% |
| JXL | 2 | 383.52 | 448.483 | 10.3% | 15% |
| JXL | 6 | 393.218 | 448.959 | 1.5% | 5% |
| PNG | 1 | 335.957 | 384.055 | 9.2% | 15% |
| PNG | 2 | 336.048 | 384.11 | 9.2% | 15% |
| PNG | 6 | 399.338 | 434.209 | 6.9% | 14% |

All six reads can run at once. The requested page waits almost as long
as the whole folder. Separate traces also show that UI setup takes
94.91 ms of the 97.93 ms spent constructing the window. Across 380
turns the probe sees 760 viewport paints (including captures) and
2,660 layout requests. These are potential sources of work to avoid.

### Discarded reads

A blocked single worker makes the queue order deterministic.
[The regression](../qvtest/viewer/navigation.cpp) at `601b544`
ran four reads when only one remained in the cache
(`p4tune/runs/20261229T1500496261385Z`). With `a12b5f1`, just that one
ran (`p4tune/runs/20261229T1501358354535Z`, 239 passes). This is a count
of unnecessary reads, independent of host timing. Eviction, clearing
and replacement cancel queued value jobs. Started archive work must
still finish before its owner goes away. Late volume objects retain
their existing disposal path. Captures and filter results matched.

### Opening large pages

A fixed two-page start (`fe2ffda`, `p4tune/runs/20261229T1502454871477Z`,
`p4tune/runs/20261229T1503233303550Z`) helped the first two pages in
every pair. It slowed the small open from 6.733 to 8.226 ms
and the complete six-page sequence by 19–49%. Reject this policy.

| Metric | Median | p95 | Paired wins |
| --- | ---: | ---: | ---: |
| firstPage/jxl | 198.346 → 108.425 | 300.813 → 110.927 | 5/5 |
| twoPages/jxl | 281.489 → 245.97 | 300.856 → 256.754 | 5/5 |
| book/jxl | 298.441 → 355.421 | 300.953 → 375.074 | 0/5 |
| firstPage/png | 285.63 → 206.438 | 287.261 → 210.223 | 5/5 |
| twoPages/png | 287.33 → 206.503 | 308.765 → 210.275 | 5/5 |
| book/png | 299.455 → 445.745 | 308.965 → 465.541 | 0/5 |
| peakMiB | 725.52 → 657.34 | 748.711 → 704.363 | 5/5 |

Deferring only other JPEG XL decodes until the first is ready
(`0969641`, `p4tune/runs/20261229T1505255217057Z`, `p4tune/runs/20261229T1506052095480Z`)
cut the first JPEG XL from 200.744 to 114.194 ms. All six pages took
6% longer, exceeding the 5% alert. The thread and memory peaks also
warranted investigation. The small open median was stable, with one
slower maximum.

| Metric | Median | p95 | Paired wins |
| --- | ---: | ---: | ---: |
| firstPage/jxl | 200.744 → 114.194 | 300.13 → 116.573 | 5/5 |
| twoPages/jxl | 272.028 → 265.459 | 300.207 → 282.252 | 4/5 |
| book/jxl | 291.324 → 308.85 | 300.31 → 313.757 | 0/5 |
| firstPage/png | 275.137 → 273.628 | 297.027 → 299.697 | 3/5 |
| book/png | 288.264 → 290.821 | 300.619 → 303.092 | 2/5 |
| peakThreads | 46 → 53 | 47 → 69 | 1/5 |
| peakMiB | 733.973 → 760.434 | 748.617 → 794.414 | 0/5 |

The next probes kept that scheduling and changed only the helper limit.
`e00c78f` tried 16 instead of 24 helpers (`p4tune/runs/20261229T1507548092802Z`,
`p4tune/runs/20261229T1508224821788Z`). CPU time fell by 11% and peak threads by 17%,
but individual JPEG XL decodes went from 77.522 to 93.71 ms, losing
all five pairs. One launch began with 69% host load. Reject the cut.

`6942b9b` tried 30 helpers (`p4tune/runs/20261229T1510287589052Z`,
`p4tune/runs/20261229T1510589677486Z`). Three concurrent JPEG XL reads took
6% less time. Reaching the second page took 15% longer. The median
thread peak rose from 46 to 52, CPU time by 6%. Restore the original
worker limit.

A second concurrent JPEG XL can use the gaps between serial stages.
`11106dc` (`p4tune/runs/20261229T1512408316729Z`, `p4tune/runs/20261229T1513155061139Z`)
kept the requested image and one such neighbor, deferring only further
JPEG XL decodes. CPU load was 8% → 10%. The first and second page times
improved in every pair. The six-page maximum exceeded the alert. The
small PNG open also showed variability with no corresponding change
to PNG scheduling.

| Metric | Median | p95 | Paired wins |
| --- | ---: | ---: | ---: |
| firstPage/jxl | 258.343 → 157.962 | 287.424 → 195.415 | 5/5 |
| twoPages/jxl | 275.43 → 265.802 | 287.466 → 285.987 | 5/5 |
| book/jxl | 287.566 → 296.723 | 297 → 321.67 | 1/5 |
| firstPage/png | 270.99 → 276.522 | 282.634 → 288.307 | 1/5 |
| book/png | 289.534 → 284.834 | 295.072 → 293.931 | 2/5 |
| openMs | 6.405 → 6.857 | 6.779 → 7.634 | 2/5 |
| peakMiB | 759.285 → 700.574 | 803.832 → 783.078 | 4/5 |

`aef5193` applied this rule in a single pass in
[VolumeManager](../QuickViewer/src/models/volumemanager.cpp) to avoid
visiting or counting a page twice (`p4tune/runs/20261229T1515251436720Z`,
`p4tune/runs/20261229T1515588374768Z`). Host CPU was 11% → 10%. First and second
pages improved in every pair (285 → 184 ms and 285 → 255 ms).
The small open was stable at 6.337 → 6.263 ms. The full sequence took
285 → 306 ms, 7% longer. The last read had to start from scratch.

Keep the selected JPEG XL and one neighbor running. Other directory
jobs can read their own bytes immediately and then wait on the selected
job before entering the shared decoder pool. Their inputs and futures
are owned by the workers. The loader and GUI are free of new locks.


`7b50d13` passed the functional check at `p4tune/runs/20261229T1518336722412Z`.
The comparison at `p4tune/runs/20261229T1519100512117Z` had median
host load of 12 → 16%. Lower values win.

| Metric | Median | p95 | Paired wins |
| --- | ---: | ---: | ---: |
| firstPage/jxl | 297.495 → 185.07 | 311.566 → 203.206 | 5/5 |
| twoPages/jxl | 297.541 → 267.72 | 316.679 → 283.616 | 4/5 |
| book/jxl | 297.638 → 311.665 | 325.558 → 334.436 | 2/5 |
| firstPage/png | 288.162 → 280.028 | 308.015 → 311.28 | 4/5 |
| twoPages/png | 292.199 → 283.435 | 314.537 → 311.326 | 4/5 |
| book/png | 297.346 → 292.139 | 314.747 → 313.664 | 4/5 |
| openMs | 6.584 → 6.451 | 7.842 → 6.654 | 3/5 |
| peakMiB | 739.234 → 723.988 | 748.859 → 746.586 | 3/5 |

The first JPEG XL improved by 38%, the second by 10%. Six-page
completion was 4.7% slower with a 2.7% higher maximum, just inside
the alert. This favors the page being opened. It does not improve
sustained decode throughput. CPU time and thread peaks stayed within
limits. The page captures and functional comparisons matched.
Times in these tables are milliseconds except for thread counts and
MiB. Control timings are paired afresh in each comparison.

## Raster painting

The [smaller-page test](../qvtest/viewer/rendering.cpp) at `fdaa1cb`
passed before changing painting (`p4tune/runs/20261229T1521106851701Z`).
It waits for a real viewport paint covering a pixel that the previous
page occupied. A grab alone could hide a stale margin.

- Using Qt's minimal update mode (`0707731`, `p4tune/runs/20261229T1521529400326Z`,
  `p4tune/runs/20261229T1522265306040Z`) left viewport paint time essentially
  unchanged at 135.651 → 135.675 µs per call. The forward median
  changed by less than 1%. Reverted in `f5f9f49`.
- Skipping Qt's erase with `WA_OpaquePaintEvent` (`092c8c8`,
  `p4tune/runs/20261229T1524291659564Z`, `p4tune/runs/20261229T1525047056117Z`)
  saved 3% on forward turns. Zoom took longer in all five pairs
  and its maximum rose by 50%. Reverted in `f056f99`.
- Clipping the background around the opaque page interior (`8c4a375`,
  `p4tune/runs/20261229T1527127845390Z`, `p4tune/runs/20261229T1527504026520Z`) cost
  more than drawing it. Viewport paint averaged 140.924 → 159.121 µs.
  Both directions slowed in every pair. Reverted this change too.

Keep the additional test and the original Qt paint behavior. All
three experiments matched captures, resize hashes and adjustments.
Each comparison used `7b50d13` as its control.

## Larger launches, archived pages and retained memory

The extended [profiling driver](verification.md#profiling-a-change)
at `abc2653` passed 240 functional checks (`p4tune/runs/20261229T1529459411658Z`).
The runner rejected three invalid combinations of `-LargeStartup`.
The control launches at `p4tune/runs/20261229T1530214926691Z` used this switch
and no external images. This set tests a 2980 × 4160 PNG at launch,
ten batches of twelve concurrent page reads per archive per process,
and a separate eight-page folder of 48 MiB rasters. Median host CPU
before repeat launches was 6%. Use the same MAD rule before tuning.
Units are milliseconds except where indicated. Each archive batch
checks every compressed member's output against a serial read.

| Measurement | Median | p95 | Relative MAD | Alert |
| --- | ---: | ---: | ---: | ---: |
| largeStartupMs | 176.97 | 185.295 | 1.5% | 5% |
| archiveMs/pages.7z | 0.501 | 0.675 | 3.2% | 7% |
| archiveMs/pages.cbz | 1.698 | 5.562 | 7.9% | 15% |
| cacheMiB/active | 384.324 | 384.418 | 0% | 5% |
| cacheMiB/inactive | 384.324 | 384.418 | 0% | 5% |
| resumeMs/spread | 0.044 | 0.049 | 2.3% | 5% |
| turns/pages.7z | 0.578 | 0.769 | 3.7% | 8% |
| turns/pages.cbz | 0.58 | 0.955 | 8.3% | 15% |

Saving the position in an inactive book kept the entire 384 MiB of
image data. The ZIP file path serialized independent readers. Cached
7z reads already use separate handles. Large PNG startup took 177 ms
compared with 124–136 ms in recent small-image controls. Test whether
the first image can decode while the window builds its controls.

### Overlap launch decoding and UI setup

`a79de60` starts the [image job](../QuickViewer/src/models/pagemanager.cpp)
while constructing the [main window](../QuickViewer/src/mainwindow.cpp).
The view attaches the watcher only after controls and connections are
ready. The result has a single owner on transfer, supersession or exit.
CPU fitting still needs a viewport and starts at the usual point.

Functional checks at `p4tune/runs/20261229T1531218426924Z` passed, including
window startup, superseded requests, single-instance routing and shutdown.
The large PNG comparison at `p4tune/runs/20261229T1531575921678Z` had host CPU
10% → 4%. First correct paint improved in all five pairs, median
177.156 → 136.344 ms, p95 181.891 → 147.933 ms. Decode time itself
was similar at 53.695 → 56.337 ms.

The repeat at `p4tune/runs/20261229T1533008142920Z` had host CPU 10 → 7%.

| Metric | Median | p95 | Paired wins |
| --- | ---: | ---: | ---: |
| startupMs | 176.242 → 135.32 | 187.236 → 149.858 | 5/5 |
| openMs | 7.701 → 7.116 | 7.728 → 7.255 | 5/5 |
| forwardMs | 0.773 → 0.766 | 1.095 → 1.062 | 3/5 |
| peakMiB | 517.75 → 517.656 | 518.191 → 517.965 | 3/5 |

Keep the overlap. It improved all ten pairs, including launches with
more load than the control. A longer jump and catalog maximum in the
repeat did not recur across both sets. Verify on the standard workload
in the final comparison.

### Inactive books

`86146cf` applied a soft 64 MiB limit to completed rasters per inactive
book. Keep the saved page and its neighbor even when they exceed that
budget. The active cache still follows the chosen image count. The first
attempt (`p4tune/runs/20261229T1534148435518Z`, `p4tune/runs/20261229T1534511034946Z`) saved
288 MiB, but immediately decoding six images again on return added
15% CPU time in the probe.

`1fc8dc1` uses the [bookmark](../QuickViewer/src/models/volumemanager.cpp)
when prefetch is requested. Reopen just the saved spread and restart
directional read-ahead on the next turn. Functional and profiling checks
compare the two image cache keys as well as pixels. With
`p4tune/runs/20261229T1536034613425Z` and `p4tune/runs/20261229T1536422694434Z`, CPU
time was within limits, but reaching the spread went from 46 to 89 µs.
Separate the cost of releasing memory from the return to the book.

`bd35a70` added a separate measurement before waiting for workers
(`p4tune/runs/20261229T1538038727012Z`, `p4tune/runs/20261229T1538314874637Z`). Retiring
a large book took 6.056 ms on the calling thread. Relative MAD was
1.7% (5% alert). Retain pixel buffers just long enough for a worker
to release them. The GUI still owns the cache and any movies.


`3e9049c` passed the functional check at `p4tune/runs/20261229T1539147186187Z`.
The comparison at `p4tune/runs/20261229T1539481703901Z` had median
host load of 5 → 7%. Lower values win.

| Metric | Median | p95 | Paired wins |
| --- | ---: | ---: | ---: |
| leaveMs/spread | 5.958 → 0.064 | 6.013 → 0.07 | 5/5 |
| resumeMs/spread | 0.094 → 0.113 | 0.1 → 0.141 | 0/5 |
| cacheMiB/inactive | 96.293 → 96.27 | 96.328 → 96.297 | 3/5 |
| cpuMs | 3234.375 → 3156.25 | 3390.625 → 3406.25 | 4/5 |

Moving deallocation reduced synchronous retirement time in every
pair. The extra 19 µs on return crossed its alert. The combined
switch and return is much shorter. This does not make the OS free
memory faster. Sample after workers finish.

Qt's grouped completion observer needs mutable iterators. The first
build at `cb350c0` failed with C2662 (`p4tune/runs/20261229T1540591837478Z`).
`b185dd1` uses mutable handles and allows only one outstanding trim.
On completion the owner checks the current bookmark before accounting
for pending archive reads. Directory work outside the saved spread
is cancelled on eviction. Qt ties the cleanup callback to the volume's
own thread and lifetime.

`b185dd1` passed the functional check at `p4tune/runs/20261229T1541469518841Z`.
The comparison at `p4tune/runs/20261229T1542264199960Z` had median
host load of 8 → 9%. Lower values win.

| Metric | Median | p95 | Paired wins |
| --- | ---: | ---: | ---: |
| cacheMiB/active | 384.316 → 384.34 | 384.336 → 384.379 | 2/5 |
| cacheMiB/inactive | 384.316 → 96.316 | 384.336 → 96.355 | 5/5 |
| resumeMs/spread | 0.043 → 0.113 | 0.083 → 0.173 | 0/5 |
| cpuMs | 3125 → 3296.875 | 3171.875 → 3468.75 | 1/5 |
| peakMiB | 517.699 → 517.66 | 518.379 → 518.328 | 2/5 |

With the final policy, switching away took 0.059 ms and retained
the same two image buffers. Returning cost an extra 70 µs relative
to retaining everything. The first comparison also triggered CPU,
peak thread and forward tail alerts.

The repeat (`p4tune/runs/20261229T1543272572848Z`, CPU load 9% → 6%) stayed
within those limits. Peak threads matched, CPU time rose by 1% and
the forward p95 rose by 4.8%. Keep the memory saving across all ten
pairs. The repeat again cost 49 µs on return (0.051 → 0.100 ms),
with the same cached image keys. This is a deliberate trade for
releasing 288 MiB per such dormant book. Time to the third page after
return depends on decoding it again. The soft limit counts completed
source and fitted rasters, excluding decoder scratch, compressed
animation data and in-flight work. It is not a process memory cap.

### ZIP readers

[FileLoaderArchive](../fileloader/fileloaderarchive.cpp) opens a separate
reader with its own file handle, decompressor and central directory on
each ZIP request. Previously even two unrelated members had to wait for
each other. Test bounded concurrency inside the loader, keeping other
uncached formats serial and solid-cache reads independent.

Four slots at `0b74080` (`p4tune/runs/20261229T1544426903329Z`,
`p4tune/runs/20261229T1545233199288Z`) improved median batch time from 1.569 to
1.037 ms in five of five pairs. The CBZ page-turn p95 rose from 0.825
to 0.966 ms (17%), above the alert. Test two slots against the original
single reader.

`35023b2` passed the functional check at `p4tune/runs/20261229T1546298812861Z`.
The comparison at `p4tune/runs/20261229T1547057391559Z` had median
host load of 5 → 8%. Lower values win.

| Metric | Median | p95 | Paired wins |
| --- | ---: | ---: | ---: |
| archiveMs/pages.cbz | 1.556 → 1.182 | 5.433 → 4.965 | 4/5 |
| turns/pages.cbz | 0.531 → 0.501 | 0.834 → 0.927 | 3/5 |
| archiveMs/pages.7z | 0.474 → 0.469 | 0.585 → 0.527 | 3/5 |
| turns/pages.7z | 0.507 → 0.499 | 0.736 → 0.658 | 3/5 |
| peakMiB | 517.762 → 518.234 | 518.051 → 519.004 | 1/5 |

The repeat (`p4tune/runs/20261229T1548063246774Z`) with both sides at 9% median CPU load reduced the ZIP
batch median by 9.7% relative to the single reader.
Both sets favored two readers in four of five pairs. CBZ page turns
were similar, 0.512 → 0.520 ms on repeat, p95 0.929 → 0.918 ms.
7z reads use the unchanged disk cache, with variable maxima in both
directions across the two sets. Keep two ZIP slots for batch throughput.
No claim of faster individual archive turns.

### Combined profile

`p4tune/runs/20261229T1548579849960Z` compared `35023b2` with the original
file-open probe `46675bf` on the same six private images. The runs
had 12% median host CPU on both sides. Compare common intervals only,
since the later driver also exercises inactive caches and archive batches.

| Metric | Median | p95 | Paired wins |
| --- | ---: | ---: | ---: |
| firstPage/jxl | 202.931 → 181.172 | 280.525 → 189.063 | 5/5 |
| twoPages/jxl | 271.8 → 263.475 | 289.317 → 272.75 | 4/5 |
| book/jxl | 285.694 → 296.886 | 289.461 → 303.468 | 0/5 |
| firstPage/png | 274.988 → 266.564 | 304.927 → 273.317 | 5/5 |
| twoPages/png | 275.036 → 273.424 | 304.979 → 281.281 | 3/5 |
| book/png | 284.932 → 283.103 | 319.7 → 293.112 | 5/5 |
| openMs | 7.227 → 5.88 | 7.823 → 6.178 | 5/5 |
| startupMs | 122.221 → 123.977 | 124.228 → 128.99 | 2/5 |

The first JPEG XL improved in every pair, with a smaller median
benefit here (11%) and a 33% lower maximum. Six-page completion was
3.9% slower with a 4.8% higher maximum. Retain the foreground priority
within the stated limits. Both runs had 100% ready pages and zero interim
frames. The original driver already included the AVX2 conversion.

## Paired measurements

The [normal Release driver](verification.md#measurement-protocol) on
Windows x64 at `897c108641033e513da887040a398d99f2a108de` ran the original
600 × 900 launch, navigation, jumps, bursts, view changes, animation,
catalog, decoder and close workloads. It used the same six additional
images as the reference runs. No profiling counters were enabled.
Each comparison alternated order on the same host and storage. The
first pair is shown separately. The remaining five pairs are repeats.

- Phase 0 with Qt 6.9.0, `p4final/runs/20261229T1552476779369Z`.
- Phase 3b with Qt 6.12.1, `p4final/runs/20261229T1555374542149Z`.
- Phase 3b repeat, `p4final/runs/20261229T1600022888547Z`.

The test host had a Ryzen 9 9950X3D with 32 logical processors, Windows
build 26300, MSVC 19.53, a 3840 × 1600 desktop and a 96 DPI test profile.
The runner verified 35 workload hashes per comparison. The host settings
and kit in the Phase 4 receipts matched. Power settings were left alone.
The runner did not log the active power policy or clock speeds.

### First launches

Each process had an empty application profile. Initial launch numbers
are single observations with unknown OS cache state. The runner does
not flush Windows file caches. They cannot establish disk-cold launch
performance. The offscreen paint checks verify pixels, with no monitor
or scan-out latency measurement.

| Measurement | Phase 0 | Phase 4 paired with 0 | Phase 3b | Phase 4 paired with 3b | 3b repeat set | 4 repeat set |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Host CPU before launch (%) | 6 | 12 | 17 | 17 | 11 | 7 |
| Startup | 177.789 | 133.756 | 136.718 | 124.579 | 126.203 | 118.008 |
| Open | 8.021 | 5.912 | 7.094 | 8.062 | 6.959 | 5.732 |
| First usable thumbnail | — | 26.072 | 33.685 | 26.529 | 31.999 | 92.218 |
| Catalog | 31.208 | 25.66 | 33.166 | 26.111 | 31.585 | 91.739 |

The repeat set included an unusually slow first index. It completed in
91.739 ms, with a 1.53 ms maximum event gap and a 5.703 ms first progress
signal. Every subsequent candidate index in this set finished within
27 ms. The cause of the single delay is unknown. The warm-up rule
applies to both sides of all three comparisons.

### Warm repeats

Each cell gives the median and nearest-rank p95. Units are milliseconds
unless marked. The five repeats per side contain 950 next and 950 previous
turns, 30 jumps, 30 animation intervals, 50 browsing samples and 15 extra
decodes per format. Other rows have five values per side. Phase 0 did not
record the first usable thumbnail. Its early progress message could be
for an empty root. The full-process rows cover different test counts.

| Measurement | Phase 0 | Phase 4 paired with 0 | Phase 3b | Phase 4 paired with 3b |
| --- | ---: | ---: | ---: | ---: |
| Host CPU before launch (%) | 15 / 22 | 17 / 22 | 11 / 16 | 8 / 19 |
| Startup | 150.845 / 158.474 | 125.008 / 139.356 | 128.528 / 134.586 | 126.317 / 136.614 |
| Open | 13.265 / 21.66 | 5.587 / 6.342 | 6.772 / 7.344 | 5.74 / 6.399 |
| Next page | 0.591 / 0.826 | 0.792 / 1.049 | 0.803 / 0.958 | 0.729 / 0.967 |
| Previous page | 0.592 / 0.808 | 0.781 / 0.963 | 0.811 / 0.951 | 0.719 / 0.848 |
| Jump | 0.615 / 0.712 | 0.786 / 0.937 | 0.835 / 0.988 | 0.698 / 0.787 |
| Eight-page burst | 0.736 / 0.805 | 1.159 / 1.31 | 1.718 / 1.802 | 1.124 / 1.283 |
| Zoom | 2.517 / 2.607 | 2.314 / 2.384 | 2.183 / 2.235 | 2.419 / 2.478 |
| Resize | 2.781 / 3.929 | 2.154 / 2.251 | 1.926 / 1.988 | 1.961 / 2.18 |
| Frame interval | 109.034 / 216.654 | 108.57 / 123.951 | 108.64 / 124.087 | 108.73 / 124.032 |
| First progress message | 1.031 / 1.215 | 5.961 / 6.469 | 6.162 / 6.545 | 5.806 / 7.605 |
| First usable thumbnail | — | 26.041 / 29.875 | 32.012 / 34.098 | 28.864 / 31.6 |
| Catalog | 32.766 / 34.82 | 25.625 / 29.434 | 31.627 / 33.726 | 28.445 / 31.126 |
| Covers per second | 366.238 / 384.602 | 468.298 / 479.197 | 379.421 / 391.992 | 421.87 / 471.585 |
| Longest catalog event gap | 1.523 / 1.633 | 1.526 / 1.634 | 1.527 / 1.591 | 1.518 / 2.058 |
| Cancel indexing | 5.359 / 5.84 | 3.816 / 4.579 | 3.216 / 3.539 | 3.247 / 3.822 |
| Pages ready (%) | 100 / 100 | 100 / 100 | 100 / 100 | 100 / 100 |
| Interim frames (count) | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| Browsing (MiB) | 87.711 / 87.941 | 85.805 / 85.922 | 85.75 / 85.801 | 85.98 / 86.133 |
| Browsing handles (count) | 306 / 306 | 294 / 294 | 294 / 294 | 294 / 294 |
| Private JXL decode | 77.679 / 86.737 | 81.237 / 92.214 | 76.532 / 84.763 | 79.259 / 87.036 |
| Private PNG decode | 164.803 / 181.981 | 162.35 / 175.135 | 158.974 / 178.239 | 162.347 / 180.011 |
| Peak threads (count) | 47 / 48 | 87 / 88 | 87 / 87 | 87 / 87 |
| Process CPU time | 8531.25 / 9281.25 | 16812.5 / 16906.25 | 15062.5 / 15718.75 | 15531.25 / 16859.375 |
| Peak working set (MiB) | 296.891 / 297.352 | 339.477 / 340.273 | 339.195 / 340.219 | 340.078 / 341.414 |
| After close (MiB) | 179.031 / 179.824 | 118.047 / 119.828 | 115.766 / 117.828 | 118.828 / 120.859 |
| After close (handles) | 373 / 373 | 533 / 541 | 533 / 533 | 499 / 533 |

### Variation against Phase 3b

The first set suggested slower zoom and occasional longer delays.
The repeat set had 9% median host CPU on both sides (p95 15% for
Phase 3b and 13% for Phase 4). The first two numeric columns below
give pooled median / p95 in that repeat set only. The final two
columns cover **all ten** warm pairs across both sets. They count
strictly lower per-launch medians and show the range of changes
relative to the paired control. A negative change means less time
or lower resource use. A p95 of five values is their maximum.

| Workload | Repeat 3b | Repeat 4 | Pairs lower | Range of paired median changes |
| --- | ---: | ---: | ---: | ---: |
| Startup | 127.793 / 133.732 | 120.963 / 125.171 | 7/10 | -9.7% to +6.4% |
| Open | 6.579 / 6.616 | 5.682 / 7.257 | 9/10 | -23.6% to +9.7% |
| Next page | 0.805 / 0.984 | 0.717 / 0.933 | 10/10 | -15.3% to -3% |
| Previous page | 0.803 / 0.944 | 0.707 / 0.843 | 10/10 | -15.6% to -5.2% |
| Jump | 0.79 / 0.938 | 0.676 / 0.749 | 10/10 | -20.5% to -10.1% |
| Eight-page burst | 1.744 / 1.814 | 0.995 / 1.005 | 10/10 | -44.6% to -25.3% |
| Zoom | 2.198 / 2.444 | 2.151 / 2.297 | 4/10 | -9.5% to +12.2% |
| Resize | 1.988 / 2.12 | 1.909 / 1.974 | 4/10 | -6.9% to +14.6% |
| Frame interval | 108.565 / 124.006 | 108.578 / 125.036 | 3/10 | -0.2% to +7.1% |
| First progress message | 5.912 / 6.174 | 5.59 / 6.224 | 4/10 | -11.3% to +23.4% |
| First usable thumbnail | 31.996 / 32.311 | 25.354 / 27.366 | 10/10 | -24.2% to -0.8% |
| Catalog | 31.595 / 31.922 | 24.919 / 26.953 | 10/10 | -24.6% to -1% |
| Longest catalog event gap | 1.538 / 2.012 | 1.506 / 1.538 | 7/10 | -25.1% to +38.7% |
| Cancel indexing | 3.326 / 3.729 | 3.216 / 3.742 | 5/10 | -10.7% to +19.7% |
| Browsing (MiB) | 85.883 / 85.918 | 85.855 / 86 | 4/10 | -0.1% to +0.4% |
| Browsing handles (count) | 294 / 294 | 294 / 294 | 0/10 | 0% to 0% |
| Private JXL decode | 76.777 / 84.272 | 78.823 / 84.766 | 2/10 | -1.7% to +11.3% |
| Private PNG decode | 160.125 / 174.779 | 158.873 / 167.573 | 5/10 | -5.8% to +4.4% |
| Peak threads (count) | 86 / 87 | 87 / 87 | 2/10 | -1.1% to +2.4% |
| Process CPU time | 14781.25 / 15234.375 | 15265.625 / 16171.875 | 3/10 | -5.2% to +9.4% |
| Peak working set (MiB) | 338.996 / 339.828 | 339.199 / 340.27 | 4/10 | -0.3% to +0.7% |
| After close (MiB) | 115.133 / 117.957 | 116.258 / 121.41 | 3/10 | -1.7% to +5.5% |
| After close (handles) | 503 / 533 | 533 / 534 | 5/10 | -6.4% to +7% |

### What changed

- Next and previous pages, jumps, bursts, indexing and the first usable
  thumbnail improved in every pair against Phase 3b. The median time for
  eight commands fell by 34.6% and 42.9% across the two sets. The repeat
  p95 for a burst was 1.005 ms. The catalog indexed 12 new covers in
  each process. Throughput rose from 379.808 to 481.553 covers/s in
  the repeat. The first usable thumbnail is measured when the client
  decodes the first cover from the completed catalog. These new databases
  start with no cached covers. Page cache readiness is measured separately.
- A small file opened faster in nine of ten pairs. The repeat included
  one 7.257 ms open, 9.7% above the control maximum. The first set's
  maximum was 12.9% lower. Median gains of 15.2% and 13.6% support
  faster typical opens. The tail remains uncertain. Small-image startup
  changed less than its normal variation. See the [large PNG comparison](#overlap-launch-decoding-and-ui-setup)
  for a workload where overlapping startup with decoding helped.
- Zoom took 10.8% longer in the first set and 2.1% less time in the
  repeat. Initial alerts for maximum resize, first progress, catalog
  event gap and cancellation did not repeat. The ordinary zoom and
  resize cases show no reliable gain. The [bicubic measurements](#high-quality-cpu-resizing)
  apply only to the high-quality CPU path.
- Across all three comparisons, the candidate had 5,700 ready pages
  in 5,700 warm forward and reverse turns with zero interim frames.
  All six alternating color changes in each [100 ms GIF](../qvtest/viewer/interaction.cpp)
  were observed. No candidate interval reached 200 ms (0/90). The
  controls had 0/60 at or above 200 ms on Phase 3b and 5/30 on Phase 0.
  Two frame periods are a stall indicator. The test cannot count
  missed monitor refreshes.

Against Phase 0, the small open improved in all five pairs, with
a 58% lower median. Startup, zoom, resize and catalog completion also
improved in every pair. The first progress signal arrives later.
Phase 0 still turned cached pages faster by about 0.2 ms per page.
It also finished an eight-command burst 0.423 ms sooner. The original
viewer did not have the same [live folder handling](phase2.md). Phase 4
still checks the selected file against its cached version before
displaying it. Differences also include the Qt kit and test driver.
Do not attribute the entire gap to a single feature.

### Decode stages

The [reader workload](../qvtest/viewer/workloads.cpp) records time to
read bytes, decode, convert tagged colors to sRGB, pack ARGB32 and scale
to fit 1024 × 740 with Qt smooth scaling. Each entry is Phase 4 median /
p95 in ms from the repeat against Phase 3b. Rows group common sources
and formats, including both listed sizes where applicable. Hashes of
converted pixels matched. The open and turn tests measure painting on
fixed pages. There is no separate paint time for every source below.

| Source / type | Pixels | n | Read | Decode | Convert | Scale |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| generated / png | 4096 × 3072, 320 × 480 | 10 | 0.079 / 0.22 | 39.653 / 90.717 | 0.004 / 0.009 | 4.695 / 9.393 |
| generated / jpg | 480 × 320, 320 × 480 | 10 | 0.106 / 0.179 | 0.579 / 0.701 | 0.009 / 0.015 | 0.75 / 1.346 |
| generated / svg | 64 × 32 | 5 | 0.093 / 0.138 | 0.142 / 0.155 | 0.002 / 0.003 | 0.596 / 0.939 |
| generated / bmp | 320 × 480 | 5 | 0.162 / 0.188 | 0.292 / 0.31 | 0.008 / 0.015 | 0.525 / 0.534 |
| generated / tiff | 320 × 480 | 5 | 0.152 / 0.173 | 0.166 / 0.198 | 0.007 / 0.008 | 0.462 / 0.693 |
| generated / webp | 320 × 480 | 5 | 0.087 / 0.1 | 0.302 / 0.33 | 0.01 / 0.014 | 0.65 / 0.683 |
| sample / heic | 1280 × 854 | 5 | 0.234 / 0.259 | 16.026 / 16.371 | 0.1 / 0.125 | 1.663 / 1.675 |
| sample / avif | 800 × 533 | 5 | 0.132 / 0.152 | 3.857 / 4.001 | 0.026 / 0.042 | 0.859 / 1.317 |
| sample / heif | 128 × 128 | 5 | 0.102 / 0.135 | 2.168 / 2.205 | 0.001 / 0.001 | 0.681 / 0.742 |
| extra / jxl | 2980 × 4160 | 15 | 3.518 / 5.662 | 78.823 / 84.766 | 0.001 / 0.001 | 8.615 / 11.092 |
| extra / png | 2980 × 4160 | 15 | 5.051 / 8.32 | 158.873 / 167.573 | 0.001 / 0.001 | 8.173 / 8.514 |
| archive / bmp | 600 × 600 | 5 | 2.823 / 3.04 | 0.668 / 0.701 | 0.019 / 0.027 | 0.842 / 1.076 |

The extra JPEG XL decode median was 3.6% and 2.7% higher, within the
6% alert band. The faster [first large page](#combined-profile) comes
from scheduling. There is no evidence of a faster JPEG XL codec.

### Long sessions and process totals

Two additional launches at `p4final/runs/20261229T1551577538750Z` each
ran 100 navigation cycles and 32 archive open/close cycles. Both had
3,800 ready turns out of 3,800 with no interim frames. The table shows
first and last samples, with archive samples after cycles 8 and 32.

| Process | Browsing MiB | Browsing handles | Archive MiB | Archive handles |
| --- | ---: | ---: | ---: | ---: |
| 1 | 86.105 → 86.152 | 294 → 294 | 70.266 → 70.477 | 313 → 313 |
| 2 | 86.051 → 86.078 | 294 → 294 | 70.379 → 70.680 | 313 → 313 |

The repeat's peak working set and thread count were within the limits.
After close, handle medians moved in opposite directions between sets.
The repeat maximum was 534 versus 533. Neither long session showed
growing handle counts across the repeated operations.

Whole-process CPU medians increased by 3.1% and 3.3% against
Phase 3b. Both maxima crossed the alert (7.3% and 6.2% higher).
The timed driver now passes 167 viewer cases compared with 163 on
Phase 3b and 12 on Phase 0. It also checks all 16,777,216 filtered
channel/alpha combinations. The CPU totals include this work. They
cannot isolate browsing cost. Do not claim lower total CPU use.

## Final Windows checks

At `897c108`, every build below started in its own empty directory.
All passed 51 loader, 163 viewer and five forwarding checks. Four timed
cases are deliberately skipped in functional mode. The totals include
each enabled codec suite.

| Configuration | JPEG XL | HEIF | Passed | Receipt |
| --- | ---: | ---: | ---: | --- |
| Release | 10 | 12 | 241 | `p4final/runs/20261229T1550495027939Z` |
| Debug | 10 | 12 | 241 | `p4debug/runs/20261229T1604251197237Z` |
| Neither optional codec | off | off | 219 | `p4min/runs/20261229T1607029130275Z` |
| JPEG XL only | 10 | off | 229 | `p4jxl/runs/20261229T1608055491328Z` |
| HEIF only | off | 12 | 231 | `p4heif/runs/20261229T1609099778806Z` |
| Portable pixel rows | 10 | 12 | 241 | `p4fallback/runs/20261229T1609004147246Z` |

Each of the first five configurations rejected missing SDKs for enabled
plugins. CTest passed at `p4final/runs/20261229T1610516815363Z`. The
[portable build](../HowToBuild.md) disabled `QV_WITH_AVX2_ROWS`. An
additional check initially flagged five AVX2 objects from upstream zimg.
Those existing routines dispatch independently. The final check compared
the compile definition, Ninja rule and object for QuickViewer's row
converter. All three are present in Release and absent in the portable
build. Both builds retain the same five upstream objects.

The five standard configurations matched their respective
[Phase 3b controls](phase3b.md#final-windows-checks) on all three
captures, shortcuts, 12 resize results, three adjustments, filters
and linked-folder handling. The two paired comparisons against 3b
also matched these checks and 96 normalized profiles across 12 pairs
(8,322 settings values per set). In each main profile, the new repaint
test inserts its directory after `zoom-center` and displaces the
oldest entry in the 36-item recent history. The comparison checked
this exact insertion and eviction. All other values matched.

### Package and source archive

The local 1.5.0 test installer matched 189 staged files. All 24 viewer
and DLL hashes in the final timing receipt matched the stage. The paths
matched Phase 3b. Only QuickViewer, its association helper, QSVGNative
and the two image plugins differed by hash. All seven viewer launches
passed (`package-checks/20261229T1609339705996Z`), as did the disposable
clean file test (`file-checks/20261229T1609480640750Z`). The staged suite
passed 386 checks at `p4final/runs/20261229T1609553282871Z`, including
150 assertions across 30 separate forwarding profiles.

The [source archive](../scripts/export-source.ps1) at
`p4source/QuickViewer-897c10864103-source.zip` contains 5,977 files plus
the manifest. Its SHA-256, revision and 18 dependency pins were verified
after export. No pin changed. A fresh extraction outside the checkout
used the local SDKs, samples and Qt kit. The Release rebuild passed
241 checks at `build/rel/runs/20261229T1610154463872Z` there. The portable,
CTest, staged and extracted builds each matched all eight normalized
Release profiles (1,387 values) and the image and shortcut checks.

[Source counter v1](../scripts/count-source.ps1) counted 23,114 → 23,867
lines between `418f4ab` and `897c108`. Of the 753 added lines, 450
belong to tests and 18 to the measurement reader. The remaining 285
cover the viewer, loaders and pixel conversion.

### Next comparison

Use `p4final/runs/20261229T1600022888547Z` with `-ReferenceRun`
for [Phase 5](../plans/modernization.md#5-modernize-the-interface). Keep the
same workloads and recheck zoom, resize, open tails and process CPU.
Measure large JPEG XL first-page latency and whole-book throughput
together. Watch the third page after a return to a memory-heavy book.
The differences against the original baseline still merit investigation.

These results apply to the Windows x64 raster viewer on this host.
They do not establish physical cold-start or display timing, behavior
on a non-AVX2 CPU, native macOS or Linux performance, or the private
OpenGL path. Clean-machine install, upgrade and removal remain separate
[distribution checks](distribution.md). No release was published.
