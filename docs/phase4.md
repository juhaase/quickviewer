# Phase 4 performance

[Plan](../plans/modernization.md#4-optimize-for-speed) ·
[Phase 3b architecture](phase3b.md#where-to-make-changes) ·
[Measurement protocol](verification.md#measurement-protocol)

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
