# Phase 4b · First image and advanced scaling

[Plan](../plans/modernization.md#4b-first-image-and-advanced-scaling) ·
[Phase 4 measurements](phase4.md#paired-measurements) ·
[Windows checks](verification.md#measurement-protocol)

## Criteria

Start at `235b020`, with the same production sources as the
[Phase 4 reference](phase4.md#next-comparison) at `897c108`. Keep the
[existing alerts](phase4.md#limits-set-before-tuning). For new measurements
use the same rule on the five warm launch medians of the unoptimized
profiling build. Round twice the relative median absolute deviation up
to a whole percentage point and clamp it to 5–15%. Investigate higher
medians or p95s and repeat ambiguous comparisons. Keep a change for a
specific workload only when the benefit exceeds variation, wins at
least four warm pairs out of five and preserves final output. Keep
visible latency and time to the selected final filter separate.

Run a warm-up and five repeats, then alternate order when comparing
frozen runtimes. All receipt paths are under `build/` unless stated.
Retain the normal Release measurements separately. The focused driver
uses Qt's offscreen raster platform. A completed viewport paint measures
application latency, excluding compositor and monitor delay.

## Starting profile

The [display and scaling tests](../qvtest/viewer/displayprofile.cpp) at
`71a93b6` passed functional verification (`fbase/runs/20261229T1643011899175Z`,
241 passes and seven timed skips). The new [focused modes](verification.md#first-paint-and-scaling)
run only in the instrumented driver. The existing production executable
and Qt 6.12.1 kit are unchanged.

Each cell gives the warm median in milliseconds and the alert in percent.
First correct paint and final quality coincided for each baseline observation.
The display run (`fbase/runs/20261229T1645554279144Z`) recorded five warm
observations per cell, with 9% median host CPU before launch. The folder
had 1,024 entries. The jump to a 3600 × 2400 JPEG was a cache miss.

| Filter | Launch | Folder | Jump | CBZ |
| --- | ---: | ---: | ---: | ---: |
| Bilinear | 135.062 / 7% | 46.181 / 5% | 25.703 / 5% | 3.569 / 15% |
| NearestNeighbor | 131.337 / 5% | 45.666 / 5% | 25.844 / 5% | 3.629 / 5% |
| Bicubic | 184.22 / 5% | 51.392 / 5% | 32.471 / 5% | 3.875 / 5% |
| Spline16 | 182.231 / 5% | 51.105 / 5% | 32.179 / 5% | 3.891 / 5% |
| Spline36 | 194.116 / 5% | 54.628 / 5% | 33.919 / 5% | 3.896 / 5% |
| Lanczos3 | 193.091 / 5% | 55.424 / 5% | 34.312 / 5% | 3.919 / 6% |
| Lanczos4 | 195.799 / 5% | 58.92 / 5% | 36.098 / 5% | 4.112 / 9% |

The scaling run (`fbase/runs/20261229T1646338536568Z`) measured a 4096 × 3072
pattern scaled to 1440 × 1080 at 10% median host CPU. The first request
per filter uses five warm samples. Repeated requests use 25 samples per
filter, five per process. Nearest neighbor and bilinear use Qt's paint
path, covered above. Pixel checks are outside the measured interval.

| Filter | First RGB | Repeated RGB | First alpha | Repeated alpha |
| --- | ---: | ---: | ---: | ---: |
| Bicubic | 11.825 / 6% | 11.767 / 5% | 17.025 / 5% | 17.705 / 6% |
| Spline16 | 11.432 / 5% | 11.469 / 5% | 17.414 / 5% | 17.351 / 5% |
| Spline36 | 14.748 / 5% | 14.675 / 5% | 22.03 / 5% | 20.571 / 6% |
| Lanczos3 | 16.027 / 7% | 15.585 / 5% | 21.593 / 5% | 21.905 / 5% |
| Lanczos4 | 17.73 / 5% | 17.363 / 5% | 27.406 / 6% | 27.118 / 5% |

## Requested image first

### Presentation and responsiveness

At `8d136b0`, [PageManager](../QuickViewer/src/models/pagemanager.cpp)
starts the requested file read during window construction. A visible
[ImageView](../QuickViewer/src/imageview.cpp) draws that image before
starting the folder worker. A hidden view cannot present until it is shown.
Only the [worker](../QuickViewer/src/models/volumemanagerbuilder.cpp)
lists and sorts siblings or compares the selected bytes. It can reuse
the decoded image even when file timestamps are coarse, and detect
same-size replacements. Replay input received during that interval
against the actual sort order. Folders without a requested file,
archives and restored spreads can still require an index to identify
the right pages. Previously indexed volumes can reuse their cache.

On a page turn the model resolves the visible spread and hands its
pixels to the view. A large uncached CPU fit starts with a preview
and [refines the image](../QuickViewer/src/rendering/pagecontent.cpp)
using the selected filter. Source, size and effect must still match.
Rotation and page placement are independent of that raster.
Leave read-ahead, file watching, version checks on ordinary cache hits
and control updates until the paint has finished. Consecutive requests
can then collapse into one update. An unannounced disk edit can appear
on a subsequent refresh. A turn that misses the cache can still wait
for the requested read or decode.

### First comparison

The checked build at `8d136b0` (fdev/runs/20261229T1704116329482Z) passed 244 checks.
[Display](../qvtest/viewer/displayprofile.cpp) compared it to `71a93b6`
in `fdev/runs/20261229T1716369109962Z`. Median host CPU was
30 → 30% across all filters. Another workload was
reported on eight of sixteen cores, so close differences need a quieter
repeat. Each entry gives the warm median in milliseconds from reference
to candidate. Parentheses count faster candidate launches out of five.
All final viewport hashes matched.

**First correct frame**

| Filter | Launch | Folder | Jump | CBZ |
| --- | ---: | ---: | ---: | ---: |
| Bilinear | 133.63 → 135.986 (3) | 48.045 → 42.667 (5) | 26.694 → 26.156 (4) | 3.598 → 2.638 (3) |
| NearestNeighbor | 135.775 → 132.842 (4) | 49.678 → 43.499 (5) | 27.028 → 26.55 (3) | 3.758 → 2.821 (4) |
| Bicubic | 184.365 → 126.356 (5) | 54.074 → 43.438 (5) | 33.635 → 27.632 (5) | 4.549 → 3.242 (5) |
| Spline16 | 187.623 → 135.306 (5) | 53.435 → 42.706 (5) | 32.879 → 25.14 (5) | 4.156 → 3.733 (4) |
| Spline36 | 194.44 → 135.154 (5) | 55.723 → 42.494 (5) | 34.843 → 25.627 (5) | 3.797 → 3.595 (3) |
| Lanczos3 | 193.761 → 140.166 (5) | 57.592 → 43.197 (5) | 35.331 → 26.074 (5) | 3.976 → 3.29 (5) |
| Lanczos4 | 203.072 → 133.63 (5) | 62.372 → 42.39 (5) | 37.382 → 25.5 (5) | 3.678 → 3.365 (5) |

**Final quality**

| Filter | Launch | Folder | Jump | CBZ |
| --- | ---: | ---: | ---: | ---: |
| Bilinear | 133.63 → 135.986 (3) | 48.045 → 42.667 (5) | 26.694 → 26.156 (4) | 3.598 → 2.638 (3) |
| NearestNeighbor | 135.775 → 132.842 (4) | 49.678 → 43.499 (5) | 27.028 → 26.55 (3) | 3.758 → 2.821 (4) |
| Bicubic | 184.365 → 145.607 (5) | 54.074 → 52.594 (4) | 33.635 → 35.461 (2) | 4.549 → 3.242 (5) |
| Spline16 | 187.623 → 154.146 (5) | 53.435 → 51.691 (4) | 32.879 → 33.311 (2) | 4.156 → 3.733 (4) |
| Spline36 | 194.44 → 157.468 (5) | 55.723 → 54.109 (4) | 34.843 → 35.068 (2) | 3.797 → 3.595 (3) |
| Lanczos3 | 193.761 → 165.896 (5) | 57.592 → 55.224 (4) | 35.331 → 36.708 (0) | 3.976 → 3.29 (5) |
| Lanczos4 | 203.072 → 165.566 (5) | 62.372 → 58.309 (5) | 37.382 → 37.168 (2) | 3.678 → 3.365 (5) |

The Lanczos4 launch was ready for sorted navigation at
136.352 ms. In the 1,024-entry folder it was ready at
47.797 ms. The more expensive filters consistently gained on first
paint. Extra preview work and overlapping decodes raised median peak
memory across these short processes from 177 to 208.312 MiB,
with p95 213.215 → 213.164 MiB. Check the longer workload as well.

### Turning pages

[Navigation](../qvtest/viewer/workloads.cpp) and [instrumented books](../qvtest/viewer/profiling.cpp)
used `fdev/runs/20261229T1717439360750Z` with the Phase 4 profiling
reference `p4tune/runs/20261229T1548579849960Z`. Times are in milliseconds
except where indicated. Counts mean lower observations out of five.
The first-page book metric here ends at decoded source pixels, before
the index handoff. The older build needed a listing to return them.
It is a worker measurement. Only the display comparison measures
opening to the painted viewport.

| Workload | Median | p95 | Faster pairs |
| --- | ---: | ---: | ---: |
| Host CPU before launch (%) | 33 → 31 | 40 → 39 | 3/5 |
| Startup | 126.254 → 132.527 | 130.411 → 143.165 | 1/5 |
| Open | 6.406 → 5.029 | 7.821 → 5.101 | 5/5 |
| Next page | 0.81 → 0.791 | 1.181 → 1.268 | 3/5 |
| Previous page | 0.806 → 0.78 | 1.151 → 1.219 | 3/5 |
| Jump | 0.773 → 0.78 | 1.414 → 1.363 | 3/5 |
| Eight-page burst | 1.302 → 0.818 | 1.407 → 1.143 | 5/5 |
| Zoom | 2.596 → 2.439 | 2.697 → 3.064 | 3/5 |
| Resize | 2.057 → 2.232 | 2.221 → 2.661 | 1/5 |
| firstPage/jxl | 221.501 → 121.707 | 230.377 → 122.999 | 5/5 |
| twoPages/jxl | 325.104 → 395.116 | 333.066 → 434.716 | 0/5 |
| book/jxl | 358.56 → 411.722 | 361.499 → 445.352 | 0/5 |
| firstPage/png | 338.768 → 198.41 | 362.96 → 204.273 | 5/5 |
| twoPages/png | 338.832 → 512.169 | 363.014 → 521.705 | 0/5 |
| book/png | 343.455 → 521.898 | 363.124 → 538.685 | 0/5 |
| Process CPU time | 31187.5 → 30984.375 | 31546.875 → 31437.5 | 4/5 |
| Peak working set (MiB) | 717.777 → 692.926 | 749.898 → 716.633 | 4/5 |

The mean time inside selection fell from 147.719 to 27.843
microseconds. The eight-turn burst improved in every pair. Single-turn
differences were small, with a higher forward p95. All measured turns
found decoded images and no intervening page was counted. Keep zoom,
resize, startup tails and full-sequence latency open for retesting.
In the six-file workload, starting neighbors only after the requested
image was ready improved that image but delayed the next one and
completion. The new ordering is intentional, per the user's priority.

### Follow-up checks

- `fb391ae` separates speculative [fits](../QuickViewer/src/models/imagecontent.cpp)
  from the decoded result. A ready page can paint while a resize worker
  is blocked. A matching cache entry and view share the work. The last
  owner cancels obsolete queued fits. Pending fits count toward the
  inactive cache budget.
- `f73e8a0` and `6d47b76` start animated files before indexing and keep the
  same movie through the handoff. Reading progress runs after paint,
  with a flush of the last painted bookmark on an immediate save.
- `fd41000` overlaps [validation](../QuickViewer/src/models/volumemanager.cpp)
  with neighbor decoding and checks for cancellation before and after
  building a superseded listing. The older JPEG XL barrier waited on the
  already displayed page, so it was removed. These changes postdate the
  timings above.
- Earlier failing checks under `fdev/runs/` preserve the evidence for
  missing startup overlap (`20261229T1648292049092Z`), synchronous scaling
  (`20261229T1651220518939Z`), sorting and paint observation
  (`20261229T1656251102446Z`, `20261229T1659203765170Z`) and
  six tests that observed controls synchronously (`20261229T1703068728146Z`).
  Tests now wait for the intended page and control state separately.
- The blocked resize (`fqueue/runs/20261229T1711069644849Z`), movie
  and bookmark ordering (`fqueue/runs/20261229T1715044783295Z`) and
  immediate save (`fqueue/runs/20261229T1715435958610Z`) tests failed
  before their fixes. At `fd41000`, `fqueue/runs/20261229T1723272064890Z`
  passed 245 checks with seven timing-only skips. All 12 resize results,
  three adjustments, filter settings, shortcuts and captures matched
  the starting build.
