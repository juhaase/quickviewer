# Phase 4b · First image and advanced scaling

[Plan](../plans/modernization.md#4b-first-image-and-advanced-scaling) ·
[Phase 4 measurements](phase4.md#paired-measurements) ·
[Windows checks](verification.md#measurement-protocol)

## Final folder results

**The first image and individual page turns beat the original viewer
in all five warm pairs.** At `683c7e0` on Windows x64, the original
[Release driver](verification.md#measurement-protocol) gave the following
median / p95 times in milliseconds. Each pair used the same 600 × 900
files. The samples include 950 single turns in each direction per build.
Startup includes opening a requested image from the command line.
Open starts with the application running.

| Work | [Phase 0](baseline.md) | Phase 4b | Median time | Faster pairs |
| --- | ---: | ---: | ---: | ---: |
| Startup | 153.782 / 159.02 | 129.532 / 130.754 | 15.8% less | 5/5 |
| Open | 18.269 / 21.523 | 8.984 / 9.4 | 50.8% less | 5/5 |
| Next page | 0.591 / 0.831 | 0.216 / 0.335 | 63.5% less | 5/5 |
| Previous page | 0.586 / 0.74 | 0.217 / 0.324 | 63% less | 5/5 |

[Phase 4](phase4.md#next-comparison) and Phase 4b also ran in a separate
comparison using the same Qt 6.12.1 kit. Each direction was faster with Phase 4b. Startup
was within variation. The small in-app open took longer to return.
[Direct paint timing](#paint-and-return) separates the first correct
frame from the read-ahead and controls processed afterwards.

| Work | Phase 4 | Phase 4b | Median time | Faster pairs |
| --- | ---: | ---: | ---: | ---: |
| Startup | 125.022 / 129.661 | 121.371 / 123.635 | 2.9% less | 3/5 |
| Open | 5.912 / 6.571 | 8.546 / 8.997 | 44.6% more | 0/5 |
| Next page | 0.781 / 1.183 | 0.199 / 0.295 | 74.5% less | 5/5 |
| Previous page | 0.775 / 1.093 | 0.2 / 0.412 | 74.2% less | 5/5 |

All 7,600 turns in the sustained runs and all 564 turns in the separate
64-file test found the requested image decoded. These are offscreen
application timings. They exclude the compositor and physical display.
See [how the cache moves](#rolling-folder-cache), [other costs](#final-release-measurements),
[scaling](#balanced-scaling-comparisons), [Windows checks](#final-windows-checks)
and the [Phase 5 reference](#phase-5-reference).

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

## Scaling experiments

Use warm medians in milliseconds. Each arrow runs from paired control
to candidate. Parentheses count faster candidate processes out of five.
All comparisons below used the same compiler, kit and stock offscreen
Qt paint engine. The [driver](../qvtest/viewer/displayprofile.cpp)
checks every repeat and the [reader](../scripts/measure-viewer.ps1)
compares final image hashes across each pair.

### Wider instructions in the original graph

`ec24987` let zimg use its AVX-512 runtime selection on 64-byte-aligned
buffers. At `fqueue/runs/20261229T1726486331009Z` the 245 functional checks
passed. The [single-graph implementation](../zimg/qzimg.cpp) at
`fqueue/runs/20261229T1739510031438Z` had mixed results at
5 → 8% median host CPU.

| Filter | RGB | Alpha |
| --- | ---: | ---: |
| Bicubic | 11.361 → 11.176 (3) | 16.909 → 17.122 (2) |
| Spline16 | 11.333 → 11.186 (3) | 17.126 → 17.585 (0) |
| Spline36 | 14.351 → 13.344 (4) | 20.358 → 21.694 (0) |
| Lanczos3 | 14.933 → 14.102 (5) | 21.636 → 22.666 (0) |
| Lanczos4 | 16.916 → 16.249 (4) | 26.822 → 24.645 (4) |

Three repeated cases cleared the speed criterion. Spline36 with alpha
slowed by 6.6% and lost every pair. Keep the original dispatch for
the general graph. Check 512-bit instructions separately on the new
parallel path.

### Parallel CPU reductions

`b894fb4` uses zimg's separable filters with the original sampling
coordinates in [groups of output rows](../zimg/reduction.cpp). A row
group reads the same input neighborhood as the full image, including at
group boundaries. Each worker widens and packs its own pixels with
aligned rolling buffers. Reuse the most recent plan and scratch space.
One job can occupy up to six workers including the caller. A busy pool
can finish inline. A competing image uses the existing graph. That graph
also handles enlargement, horizontal-first filtering and other unsupported
sizes. `856a113` guards pass order and worker availability.

For 4096 × 3072 to 1440 × 1080 at `69320b5`, the CPU-only comparison
`fcpu/runs/20261229T1740404301450Z` paired the new path with the starting build
at 5 → 9% median host CPU. It added distinct source copies for
transfer testing after the repeat samples. This extra image alone occupies
48 MiB. Peak process memory was 169.539 → 214.078 MiB, so use a matched workload
to isolate accelerator overhead.

**First request per filter**

| Filter | RGB | Alpha |
| --- | ---: | ---: |
| Bicubic | 11.99 → 5.371 (5) | 17.099 → 3.489 (5) |
| Spline16 | 11.148 → 3.209 (5) | 16.569 → 3.451 (5) |
| Spline36 | 14.488 → 5.792 (5) | 19.81 → 4.04 (5) |
| Lanczos3 | 14.567 → 4.477 (5) | 21.347 → 5.085 (5) |
| Lanczos4 | 16.761 → 5.063 (5) | 27.324 → 6.395 (5) |

**Repeated requests**

| Filter | RGB | Alpha |
| --- | ---: | ---: |
| Bicubic | 11.528 → 1.863 (5) | 16.773 → 2.297 (5) |
| Spline16 | 11.257 → 1.906 (5) | 16.647 → 2.173 (5) |
| Spline36 | 13.995 → 2.112 (5) | 19.943 → 2.709 (5) |
| Lanczos3 | 14.616 → 2.007 (5) | 21.325 → 2.526 (5) |
| Lanczos4 | 16.751 → 2.288 (5) | 26.875 → 2.925 (5) |

All ten repeated cases improved by 83–89% and won all five pairs.
The [display comparison](../qvtest/viewer/displayprofile.cpp) at
`fcpu/runs/20261229T1742142407197Z` had 17 → 17% median host CPU.
First paint for Lanczos4 at launch was 205.344 → 133.325 ms.
Here are the final-quality times.

| Filter | Launch | Folder | Jump | CBZ |
| --- | ---: | ---: | ---: | ---: |
| Bilinear | 128.246 → 128.577 (2) | 47.215 → 42.584 (5) | 27.192 → 26.811 (3) | 3.467 → 3.167 (5) |
| NearestNeighbor | 132.902 → 126.336 (5) | 50.688 → 42.947 (5) | 27.483 → 26.589 (5) | 3.48 → 3.2 (5) |
| Bicubic | 184.249 → 146.724 (5) | 53.202 → 45.735 (5) | 32.904 → 28.653 (5) | 3.972 → 3.793 (3) |
| Spline16 | 191.93 → 143.059 (5) | 54.944 → 45.88 (5) | 32.783 → 27.884 (5) | 3.908 → 3.23 (5) |
| Spline36 | 195.428 → 141.168 (5) | 57.863 → 45.402 (5) | 34.516 → 31.2 (5) | 3.889 → 3.524 (5) |
| Lanczos3 | 195.741 → 144.863 (5) | 57.499 → 45.849 (5) | 35.332 → 32.182 (5) | 3.958 → 3.341 (5) |
| Lanczos4 | 205.344 → 146.585 (5) | 61.49 → 47.017 (5) | 37.273 → 30.623 (5) | 4.469 → 3.377 (5) |

### GPU transfers and startup

The first optional Windows compute path at `6365e06` compiled the two
[integer shader passes](../zimg/resize.hlsl) with the SDK's `fxc`.
They use the same signed fixed-point taps, saturation, premultiplication
and round-to-even byte conversion as the CPU. The 36 checks on the
NVIDIA GeForce RTX 4090 matched exactly (`fgpu/runs/20261229T1730256035856Z`).
At `69320b5` the two profiling builds passed 246 CPU-only and 247
combined checks (`fcpu/runs/20261229T1737042723833Z`, `fgpu/runs/20261229T1737555639951Z`).

`fgpu/runs/20261229T1741266308150Z` compared parallel CPU with synchronous
Direct3D 11 on identical workloads. Host CPU was 4 → 9%.
Each process completed 90 GPU operations and 40 uploads. The input,
intermediate, output and readback textures occupied
93.62 MiB. Peak process working set was 214.039 → 329.23 MiB.
These are different measures of memory.

**Resident source**

| Filter | RGB | Alpha |
| --- | ---: | ---: |
| Bicubic | 1.844 → 1.178 (5) | 2.366 → 1.242 (5) |
| Spline16 | 1.774 → 1.228 (5) | 2.328 → 1.216 (5) |
| Spline36 | 1.982 → 1.276 (5) | 2.805 → 1.244 (5) |
| Lanczos3 | 2.159 → 1.261 (5) | 2.704 → 1.349 (4) |
| Lanczos4 | 2.279 → 1.301 (5) | 2.816 → 1.709 (4) |

**New source with upload and readback**

| Filter | RGB | Alpha |
| --- | ---: | ---: |
| Bicubic | 1.834 → 5.227 (0) | 2.342 → 5.092 (0) |
| Spline16 | 1.802 → 5.097 (0) | 2.384 → 5.104 (0) |
| Spline36 | 2.141 → 5.129 (0) | 2.874 → 5.144 (0) |
| Lanczos3 | 2.124 → 5.127 (0) | 2.843 → 5.244 (0) |
| Lanczos4 | 2.297 → 5.174 (0) | 2.967 → 5.682 (0) |

The first opaque bicubic request including device startup cost
5.212 → 160.875 ms. In `fgpu/runs/20261229T1743180938602Z`
the first preview still appeared promptly, but final launch quality
for Lanczos4 took 139.912 → 288.512 ms. An uncached JPEG jump took
29.529 → 35.149 ms to final quality. Median host CPU was
7 → 7%. Reject synchronous GPU startup and new-page uploads
on the critical path. No accelerated code runs for bilinear or nearest
neighbor in these comparisons.

### Reuse the uploaded source

`e8605c2` defers device setup and upload until three reductions request
the same pixels. The [GPU path](../zimg/gpu.cpp) retains at most one
source. A new page, busy context, failed allocation or unavailable
device takes the CPU path. The source survives target size changes.
The texture limit is 192 MiB including the staging copy. Compiled shaders
are optional and independent of the Qt window backend. The fallback
switches are in the [build guide](../HowToBuild.md).

`3dbb7d5` added a six-size sequence per filter, 1280 × 960 through
1600 × 1200. Use the existing first-request alerts for changing size
and repeat-request alerts for fresh input. At `b6055d6` the three
functional runs passed with unchanged captures.

| Configuration | Checks | Run |
| --- | ---: | --- |
| Parallel CPU | 246 | `fcpu/runs/20261229T1749474563263Z` |
| Parallel CPU without AVX-512 | 246 | `fmid/runs/20261229T1751072790580Z` |
| Parallel CPU and GPU | 247 | `fgpu/runs/20261229T1750281026915Z` |

Each build exercised 80 comparisons between parallel and general
scaling on odd dimensions, single-worker and normal pool settings.
The combined run checked 42 RTX 4090 results, including growing and
shrinking targets, repeat visits and source changes.

The longer CPU sequence (`fcpu/runs/20261229T1753044090465Z`) changed the
workload mid-process. Repeated alpha Lanczos4 increased from
2.741 to 4.337 ms relative to the shorter run, even though
the parallel implementation was unchanged. Do not attribute this
difference to a filter. Match the extended workload on both sides.

Disabling AVX-512 on the parallel CPU path gave the following repeat
times in `fmid/runs/20261229T1754025926552Z`, with 7 → 10% host CPU.
Here the left side allows wide instructions and the right side does
not. Eight of ten cases slowed beyond the median alert. Retain the
automatic CPU check in the parallel path.

| Filter | RGB | Alpha |
| --- | ---: | ---: |
| Bicubic | 1.64 → 1.814 (1) | 2.061 → 2.121 (2) |
| Spline16 | 1.635 → 1.773 (1) | 2.068 → 2.21 (0) |
| Spline36 | 1.984 → 2.058 (2) | 3.928 → 4.504 (0) |
| Lanczos3 | 1.82 → 2.169 (0) | 3.918 → 4.514 (0) |
| Lanczos4 | 2.07 → 2.397 (0) | 4.577 → 5.381 (0) |

On the same changing-size workload, `fgpu/runs/20261229T1755127044487Z`
compared parallel CPU with automatic GPU promotion at
7 → 13% host CPU. All six launches completed 111 GPU reductions
on two uploads, retaining 105.5 MiB in textures at the last sample.
Peak process memory was 214.156 → 309.172 MiB. All five RGB cases and two
alpha cases cleared the median criterion. Late alpha results and
fresh-source tails were inconsistent, so retest with balanced ordering.

| Filter | RGB | Alpha |
| --- | ---: | ---: |
| Bicubic | 3.021 → 2.669 (5) | 3.156 → 2.564 (5) |
| Spline16 | 2.982 → 2.569 (5) | 5.155 → 3.502 (4) |
| Spline36 | 3.677 → 2.896 (5) | 6.364 → 6.541 (2) |
| Lanczos3 | 4.346 → 3.715 (5) | 7.437 → 8.402 (0) |
| Lanczos4 | 5.194 → 4.528 (5) | 9.242 → 9.143 (3) |

### First paint after GPU tuning

`fgpu/runs/20261229T1756233957950Z` compared `b6055d6` with `71a93b6`
at 7 → 7% median host CPU. All 42 candidate launches, including
warm-ups, reported zero GPU operations and zero uploads for new images.
Final viewport hashes matched. The first correct view reached the
viewport before folder indexing and refinement.

**First correct frame**

| Filter | Launch | Folder | Jump | CBZ |
| --- | ---: | ---: | ---: | ---: |
| Bilinear | 126.134 → 124.066 (3) | 46.558 → 41.789 (5) | 27.155 → 26.39 (5) | 3.446 → 3.173 (3) |
| NearestNeighbor | 126.858 → 125.266 (3) | 47.254 → 41.778 (5) | 26.712 → 26.373 (5) | 3.247 → 3.475 (2) |
| Bicubic | 175.829 → 123.637 (5) | 51.747 → 41.668 (5) | 32.529 → 24.812 (5) | 3.76 → 3.399 (5) |
| Spline16 | 180.249 → 127.659 (5) | 51.744 → 41.772 (5) | 32.219 → 25.039 (5) | 3.743 → 3.563 (5) |
| Spline36 | 182.135 → 124.613 (5) | 54.077 → 41.204 (5) | 33.552 → 24.824 (5) | 3.832 → 3.499 (5) |
| Lanczos3 | 184.977 → 127.955 (5) | 55.982 → 41.559 (5) | 34.935 → 25 (5) | 3.977 → 3.649 (5) |
| Lanczos4 | 191.006 → 127.79 (5) | 58.661 → 42.552 (5) | 35.931 → 24.841 (5) | 3.972 → 3.401 (5) |

**Final quality**

| Filter | Launch | Folder | Jump | CBZ |
| --- | ---: | ---: | ---: | ---: |
| Bilinear | 126.134 → 124.066 (3) | 46.558 → 41.789 (5) | 27.155 → 26.39 (5) | 3.446 → 3.173 (3) |
| NearestNeighbor | 126.858 → 125.266 (3) | 47.254 → 41.778 (5) | 26.712 → 26.373 (5) | 3.247 → 3.475 (2) |
| Bicubic | 175.829 → 137.258 (5) | 51.747 → 44.501 (5) | 32.529 → 27.404 (5) | 3.76 → 3.399 (5) |
| Spline16 | 180.249 → 141.816 (5) | 51.744 → 44.994 (5) | 32.219 → 27.19 (5) | 3.743 → 3.563 (5) |
| Spline36 | 182.135 → 138.399 (5) | 54.077 → 43.894 (5) | 33.552 → 30.462 (5) | 3.832 → 3.499 (5) |
| Lanczos3 | 184.977 → 139.72 (5) | 55.982 → 44.577 (5) | 34.935 → 31.153 (5) | 3.977 → 3.649 (5) |
| Lanczos4 | 191.006 → 138.806 (5) | 58.661 → 45.366 (5) | 35.931 → 29.806 (5) | 3.972 → 3.401 (5) |

`7ea6497` rotates the first filter and alternates the first pixel format.
Compare repeats directly against the hashed first raster to reduce
unrelated work. `3bc5b5b` builds both axes concurrently with a spare
worker. These follow-ups passed functional checks with
(`fgpu/runs/20261229T1800004757647Z`) and without (`fcpu/runs/20261229T1800516730932Z`)
Direct3D. Both matched baseline captures. Confirm performance with the
final sources before choosing the next reference.

## Direct opens and backward spreads

On `phase4b/open-details`, `76fa461` and `3d252e1` preserve the path
of the first displayed image for bookmarks, opening its location and
restoring the session. A saved single file begins decoding during window
construction. History and bookmark menus read the current profile when
opened. A missing parent no longer maps the selection to the working
directory. These changes cover the main window, image view and volume
location and page models.

`be7f4c5` keeps the decoder's orientation handling. The page retains
only the first EXIF APP1 payload, at most 65,533 bytes, and shares the
result of parsing it on first use. The header walk skips unrelated
segments and stops before compressed image data. RAW text still comes
from the original raster before it can be resized or released.

`7680ec7` reuses a matching folder index. Missing names, a different
sort or recursion setting, and unfinished listings take the direct path.
Cached opens paint before notifying folder controls. Restoring a two-page
spread still needs an index. `318ee35` gives selected image decodes
priority over visible refinements, read-ahead and speculative resizing.
Backward spread selection uses the same cached dimensions and change
notifications as forward navigation.

The viewer tests in `profiles.cpp`, `decoding.cpp` and `navigation.cpp`
cover paths and menus, an unrelated APP1 before EXIF, stale and ready
indexes and a new filename. Under `fgpu/runs/`, the initial test build
(`20261229T1802325979706Z`) exposed a misplaced Windows guard, fixed
in `1e4ad8d`. The regressions failed as intended in
`20261229T1803210072308Z`, `20261229T1810140530642Z` and
`20261229T1812434877669Z`. The combined checks in
`20261229T1815350930166Z` passed with unchanged captures, shortcuts,
filters, 12 resize results and three adjustments. Recheck all configurations
and compare the complete viewer before selecting the Phase 5 reference.

### Recent folders on immediate exit

At `fa3f7ec` the five clean builds passed the existing tests. The
settings comparison with Phase 4 found a missing recent folder in
the custom-profile and text-translation relaunches. All five builds
showed this difference, including Release
(`fbfinal/runs/20261229T1817448081100Z`). Both cases failed under the
new saved-history assertions in `a1386b6`
(`fgpu/runs/20261229T1828401171384Z`).

`72a5312` separates the visit from the index notification in
[PageManager](../QuickViewer/src/models/pagemanager.cpp). The main window
records a visit after the direct image paint, even if the viewer closes
before the directory worker responds. The folder controls still update
when the list arrives. The startup tests require a single visit between
display and indexing. The relaunch tests in `0c89e2b` start their exit
after the requested image appears. The combined check at
`fgpu/runs/20261229T1830582400882Z` matched all eight normalized
Phase 4 profiles and 1,387 values. Repeat the Windows checks on the
corrected sources before taking final measurements.

## Balanced scaling comparisons

The `27c4390` builds used the final filter implementation with parallel tap
generation. All measurements here are milliseconds unless a different unit
is shown. Parentheses give the number of faster warm pairs out of five.
Each set includes one additional warm-up. The
[measurement reader](../scripts/measure-viewer.ps1) checked the saved pixel
hashes. The subsequent page-bar correction did not change the scaling code.

### Parallel CPU

At `fcpu/runs/20261229T1850080358055Z`, the CPU build compared with the
starting profile `fbase/runs/20261229T1646338536568Z` at 8 → 6% median host
CPU. The first request of each filter was 76–83% faster. Below are the
repeated requests for a 4096 × 3072 image reduced to 1440 × 1080. All ten
combinations improved by 87–91% and won all five pairs. Peak process memory
was 169.637 → 215.188 MiB. The newer driver also exercises changing inputs
and sizes.

| Filter | RGB | Alpha |
| --- | ---: | ---: |
| Bicubic | 11.088 → 1.473 (5) | 16.404 → 1.742 (5) |
| Spline16 | 10.945 → 1.411 (5) | 16.54 → 1.72 (5) |
| Spline36 | 13.845 → 1.679 (5) | 19.721 → 2.212 (5) |
| Lanczos3 | 14.621 → 1.692 (5) | 21.533 → 2.121 (5) |
| Lanczos4 | 16.801 → 1.786 (5) | 26.419 → 2.412 (5) |

### Resident GPU scaling

At `fgpu/runs/20261229T1850523602098Z`, the CPU and automatic GPU builds
used the same balanced driver at 7 → 10% median host CPU. Each GPU process
completed 103–105 reductions on two uploads to the RTX 4090, with 105.5 MiB
allocated for the final texture set. Peak process memory was 215.496 →
303.164 MiB.

**Repeated requests**

| Filter | RGB | Alpha |
| --- | ---: | ---: |
| Bicubic | 1.526 → 1.111 (4) | 1.883 → 1.194 (4) |
| Spline16 | 1.472 → 1.093 (4) | 1.84 → 1.111 (5) |
| Spline36 | 1.745 → 1.246 (5) | 2.075 → 1.176 (4) |
| Lanczos3 | 1.891 → 1.233 (4) | 2.129 → 1.179 (4) |
| Lanczos4 | 1.848 → 1.267 (4) | 2.375 → 1.208 (4) |

**Six target sizes with the same input**

| Filter | RGB | Alpha |
| --- | ---: | ---: |
| Bicubic | 2.373 → 2.214 (4) | 2.798 → 2.09 (5) |
| Spline16 | 2.441 → 2.105 (5) | 2.893 → 2.121 (5) |
| Spline36 | 3.017 → 2.356 (5) | 3.55 → 2.283 (5) |
| Lanczos3 | 3.427 → 2.75 (5) | 3.901 → 2.843 (4) |
| Lanczos4 | 3.854 → 3.244 (4) | 4.804 → 3.203 (5) |

All ten combinations crossed the median threshold and won at least four
pairs for both kinds of reuse. Some tails rose. The p95 for repeated alpha
bicubic went from 2.269 to 2.537 ms. Changing-size p95 went from 3.184 to
4.036 ms for RGB bicubic and from 4.440 to 4.718 ms for alpha Lanczos3.

**Fresh images between repeated resizes**

| Filter | RGB | Alpha |
| --- | ---: | ---: |
| Bicubic | 1.658 → 1.747 (0) | 1.979 → 2.176 (0) |
| Spline16 | 1.629 → 1.709 (1) | 2.048 → 2.068 (3) |
| Spline36 | 1.962 → 1.998 (2) | 2.481 → 2.471 (4) |
| Lanczos3 | 1.963 → 1.995 (2) | 2.279 → 2.396 (2) |
| Lanczos4 | 1.94 → 2.108 (0) | 2.483 → 3.014 (0) |

These fresh images took the CPU path. All ten p95s increased (14–93%) and
five medians exceeded their alert thresholds. The CPU-only control could
reuse the previous filter plan while the hybrid driver sometimes had to
rebuild it. Device initialization could also overlap CPU work. This
comparison includes switches between sizes and filters. Keep one-off pages
on the CPU and reserve GPU setup for demonstrated reuse.

## Navigation after prioritizing the first frame

The `fgpu/runs/20261229T1852374712528Z` run compared the profiling build
with Phase 4 at `p4tune/runs/20261229T1548579849960Z` and 10 → 13% median
host CPU. The first three rows for each file type are cumulative decode
availability in the same six-file directory, beginning at the requested
file. The two right columns report p95 and paired wins. The two trace rows
use per-process means.

| Workload | Median | p95 | Faster pairs |
| --- | ---: | ---: | ---: |
| PNG first | 281.325 → 186.583 | 299.207 → 188.211 | 5/5 |
| PNG second | 291.207 → 456.75 | 299.252 → 460.559 | 0/5 |
| PNG six files | 293.518 → 462.44 | 299.374 → 467.654 | 0/5 |
| JXL first | 127.402 → 106.706 | 197.466 → 113.251 | 5/5 |
| JXL second | 265.628 → 351.317 | 268.035 → 361.349 | 0/5 |
| JXL six files | 293.64 → 362.882 | 318.73 → 372.658 | 0/5 |
| Active cache (MiB) | 383.852 → 383.824 | 383.977 → 383.965 | 3/5 |
| Inactive cache (MiB) | 95.828 → 95.805 | 95.953 → 95.945 | 3/5 |
| CBZ batch | 1.176 → 1.157 | 5.809 → 5.238 | 1/5 |
| 7z batch | 0.466 → 0.489 | 0.596 → 0.614 | 2/5 |
| CBZ turn | 0.543 → 0.587 | 0.863 → 2.824 | 2/5 |
| 7z turn | 0.556 → 0.555 | 0.82 → 0.688 | 2/5 |
| Resume spread | 0.147 → 0.16 | 0.233 → 0.232 | 2/5 |
| Leave spread | 0.066 → 0.066 | 0.073 → 0.077 | 1/5 |
| Select page (µs) | 149.557 → 28.364 | 155.403 → 32.799 | 5/5 |
| Resolve pixels (µs) | 74.604 → 1.859 | 77.971 → 1.93 | 5/5 |

Moving the directory work after the requested decode saved 95 ms on the
first PNG and 21 ms on the first JXL. It gave up overlap with other
decoders. That delayed the next ready file and the complete sequence even
with validation running concurrently with read-ahead. This is the cost of
the requested ordering. In a separate turn through already decoded pages,
the median page selection work fell by 81%. The CBZ turn p95 rose from
0.863 to 2.824 ms while direct batch reads were similar. Recheck that tail
when working on archive navigation.

## First window and controls

The earlier seven-filter comparison at `fgpu/runs/20261229T1851353865585Z`
showed zero GPU uploads on all 42 launches. The Lanczos4 first paint took
195.456 → 127.472 ms and its first full-quality fit took 195.456 → 138.062
ms. The page-bar check below ensures that the first fit uses the final
viewport.

The five clean configurations, fallback, CTest, package, staged viewer,
both profiling builds and independent source rebuild passed at `27c4390`.
The paired comparisons with Phase 4 at
`fbrelease/runs/20261229T1854078973624Z` and
`fbrelease/runs/20261229T1902360527404Z` matched all 96 normalized profiles
across the twelve pairs. The first file opened in 5.965 → 4.305 and 6.054 →
4.295 ms. Eight-page bursts took 1.147 → 0.864 and 1.364 → 0.803 ms. Both
won all ten warm pairs. The first comparison flagged individual jumps
(+14.5%) and catalog completion (+12%). Their median changes reversed in
the repeat (−8.1% and −4.1%). One repeat launch took 1,031.454 ms with 54%
host CPU before launch. The sample remains in the results. The Phase 0
comparison at `fbrelease/runs/20261229T1858417826158Z` and the two
100-cycle runs at `fbrelease/runs/20261229T1901380498206Z` also passed.

The initial window capture differed from Phase 4 on every measured launch.
The image was correct, but the page bar had yet to appear. The viewport
shrank from 1024 × 654 to 1024 × 633 after indexing, costing a second fit
and moving the image. The regression test in `36ae61d` reproduced this at
`fgpu/runs/20261229T1911518209831Z`. Two subsequent image tests also failed
because the assertion prevented the driver from reaching their starting
page.

`da7bc47` and `8890714` reserve the space during startup or the first
direct open in an empty window. The
[window](../QuickViewer/src/mainwindow.cpp) shows the filename after paint
and enables the slider when its range is known. The
[functional test](../qvtest/viewer/workloads.cpp) compares the actual
preview with the settled viewport. `68b89f5` also checks the viewport
dimensions across every focused measurement. The driver preserves
`opening.png` at first paint and captures `viewer.png` when the navigation
cycle returns to page zero. It never waits for indexing before measuring
the first turn.

Both initial comparisons also flagged higher peak and shutdown resources.
Unlike Phase 4, the expanded verification suite forces a Direct3D device to
start even during a CPU-only browsing session. `7d2811f` records the cost
of this test separately. The [reader](../scripts/measure-viewer.ps1) still
projects the original receipts. The combined check at
`fgpu/runs/20261229T1916110504996Z` passed all 249 tests and matched the
reference images and profiles. Repeat the affected display and application
measurements on the corrected build.

## Measurements after the layout fix

The corrected viewer at `d9c29450502e3ed99fb19289db3d1791f5d8aa57` keeps
the viewport stable. At that point ordinary cached turns still trailed
the [original](baseline.md). This led to the [folder follow-up](#faster-folder-turns)
and the [final comparison](#final-folder-results) of individual turns.

### First paint and selected quality

The [display test](../qvtest/viewer/displayprofile.cpp) at
`fgpu/runs/20261229T1934475356311Z` alternated `71a93b6` and the new build
on Qt 6.12.1. Both sides had 6% median host CPU before the warm launches.
Launch and folder use a 2980 × 4160 PNG. The folder contains 1,024 entries.
The jump requests an uncached 3600 × 2400 JPEG. Each cell gives the
baseline, the first correct paint and, where different, the paint at the
selected quality. Times are milliseconds. Each filter has one warm-up and
five warm pairs.

**Warm medians**

| Filter | Launch | Folder | Jump | CBZ |
| --- | ---: | ---: | ---: | ---: |
| Bilinear | 126.601 → 126.812 | 46.113 → 40.831 | 26.123 → 25.907 | 3.501 → 3.127 |
| Nearest neighbor | 127.123 → 125.544 | 45.334 → 40.659 | 26.17 → 25.809 | 3.58 → 3.041 |
| Bicubic | 177.019 → 127.809 → 132.255 | 51.048 → 40.866 → 43.919 | 31.72 → 24.989 → 27.1 | 3.828 → 3.188 |
| Spline16 | 180.728 → 128.003 → 132.849 | 51.024 → 40.85 → 44.183 | 31.935 → 24.816 → 26.717 | 3.725 → 3.236 |
| Spline36 | 183.453 → 127.989 → 132.542 | 53.233 → 40.727 → 43.57 | 33.508 → 24.599 → 29.776 | 3.901 → 3.337 |
| Lanczos3 | 187.414 → 129.793 → 134.553 | 54.238 → 40.783 → 44.078 | 34.027 → 24.721 → 30.089 | 4.127 → 3.329 |
| Lanczos4 | 194.74 → 126.541 → 131.125 | 58.115 → 41.423 → 44.555 | 35.469 → 24.692 → 28.91 | 3.893 → 3.185 |

**Warm p95 (maximum of five)**

| Filter | Launch | Folder | Jump | CBZ |
| --- | ---: | ---: | ---: | ---: |
| Bilinear | 128.462 → 129.721 | 48.214 → 41.138 | 31.75 → 26.058 | 3.617 → 3.306 |
| Nearest neighbor | 131.042 → 127.247 | 45.362 → 40.788 | 26.831 → 25.996 | 3.883 → 3.175 |
| Bicubic | 178.874 → 135.084 → 139.389 | 51.684 → 41.642 → 45.047 | 32.155 → 25.345 → 27.375 | 3.916 → 3.414 |
| Spline16 | 183.462 → 140.646 → 145.189 | 51.145 → 45.822 → 49.046 | 33.051 → 25.089 → 26.931 | 3.95 → 3.366 |
| Spline36 | 184.689 → 129.45 → 134.125 | 53.915 → 41.246 → 44.102 | 33.713 → 24.751 → 29.931 | 4.364 → 3.426 |
| Lanczos3 | 189.619 → 135.136 → 139.637 | 55.506 → 44.613 → 48.004 | 34.668 → 27.55 → 32.778 | 4.772 → 3.577 |
| Lanczos4 | 199.078 → 130.818 → 135.704 | 58.87 → 41.538 → 45.072 | 35.819 → 25.957 → 29.83 | 4.097 → 3.73 |

The five advanced filters won all five pairs on each workload, including
final quality. Launch to first paint fell by 28–35%, direct opening by
20–29% and the uncached jump by 21–30%. Nearest neighbor and bilinear
gained 10–12% on folder opens. Their launch and jump medians stayed within
the alert limits. In total, 23 of 28 comparisons cleared the
[criteria](#criteria) for both first and final paint. No first or final
median or p95 crossed a regression limit.

The [driver](../qvtest/viewer/displayprofile.cpp) checked content, final
pixels and first and last viewport sizes. The Lanczos4 folder index was
ready at 45.864 ms, after the first and final paints at the median. No
candidate process initialized Direct3D or uploaded an image in any of the
42 launches. Across filters the median process peak rose from 176.945 to
196.973 MiB. The p95 on both sides was about 213 MiB.

### First page and later pages

The [source profile](../qvtest/viewer/profiling.cpp) at
`fgpu/runs/20261229T1935503674240Z` compared `35023b2` with the corrected
build. Host CPU rose from 18 to 27% at the median. File rows show
cumulative milliseconds to decoded pixels, separate from the viewport
measurements. Page selection and result rows show per-process mean work on
cached turns. The archive rows cover 55 turns each.

| Workload | Median | p95 | Faster pairs |
| --- | ---: | ---: | ---: |
| PNG first | 311.46 → 186.896 | 316.862 → 190.056 | 5/5 |
| PNG second | 315.052 → 397.158 | 317.336 → 480.912 | 0/5 |
| PNG all six | 315.207 → 477.313 | 317.7 → 497.647 | 0/5 |
| JPEG XL first | 160.848 → 110.885 | 209.147 → 115.596 | 5/5 |
| JPEG XL second | 274.551 → 377.334 | 291.689 → 383.129 | 0/5 |
| JPEG XL all six | 314.786 → 380.349 | 346.08 → 402.361 | 0/5 |
| Select page (µs) | 151.751 → 28.687 | 173.169 → 40.848 | 5/5 |
| Resolve pixels (µs) | 72.771 → 1.688 | 85.461 → 1.948 | 5/5 |
| CBZ page | 0.665 → 0.681 | 1.104 → 3.123 | 2/5 |
| 7z page | 0.638 → 0.628 | 0.776 → 0.835 | 3/5 |
| Active cache (MiB) | 383.887 → 383.906 | 383.949 → 383.914 | 3/5 |
| Inactive cache (MiB) | 95.863 → 95.887 | 95.926 → 95.895 | 3/5 |

First PNG and JPEG XL availability improved in all five pairs. Giving the
selected page exclusive priority delayed completion of all six files by
51.4% and 20.8%, respectively. Selection work fell by 81.1%, but it
accounts for only part of a turn.

For CBZ the very first turn after opening was the slowest in all five runs
on both sides. Its median rose from 1.104 to 3.123 ms. The next 50 turns
had medians of 0.655 and 0.668 ms. The
[earlier comparison](#navigation-after-prioritizing-the-first-frame) had
the same pattern. Read-ahead now starts after painting. The first immediate
turn has less opportunity to overlap with decoding.

## Release comparisons after the layout fix

The [Release driver](verification.md#measurement-protocol) ran the same 600
× 900 startup and folder workload on Windows x64 build 26300, Ryzen 9
9950X3D, 32 logical processors, MSVC 19.53, 96 DPI and a 3840 × 1600
desktop. Each comparison matched 35 input hashes. Power settings were left
alone and were not recorded. Both sides used fresh profiles, with unknown
disk cache state.

- `fbready/runs/20261229T1942064578420Z` paired the viewer with
  [Phase 0](baseline.md) at `8c26445` and Qt 6.9.0. That archived receipt
  records local runner and reader edits. Its 53 runtime and driver hashes
  matched.
- `fbready/runs/20261229T1937180902008Z` used
  [Phase 4](phase4.md#next-comparison) at `897c108` with Qt 6.12.1 on both
  sides. All 25 runtime and driver hashes matched the reference receipt.

### Initial launches

Single observations in milliseconds, except host CPU.

| Measurement | Phase 0 | Phase 4b paired with 0 | Phase 4 | Phase 4b paired with 4 |
| --- | ---: | ---: | ---: | ---: |
| Host CPU before launch (%) | 27 | 31 | 30 | 32 |
| Startup | 165.673 | 132.469 | 192.887 | 176.504 |
| Open | 20.63 | 7.938 | 7.84 | 4.809 |
| First usable thumbnail | — | 32.027 | 30.249 | 34.173 |
| Catalog | 36.761 | 31.471 | 29.769 | 33.659 |

### Warm folder and application results

Each cell gives the median and nearest-rank p95, in milliseconds unless
marked. Five repeats per side cover 950 turns per direction, 30 jumps, 30
animation intervals, 50 browsing samples and 15 extra decodes per format.
Other rows contain five values per side. Phase 0 could report progress for
an empty root before any thumbnail existed.

| Measurement | Phase 0 | Phase 4b paired with 0 | Phase 4 | Phase 4b paired with 4 |
| --- | ---: | ---: | ---: | ---: |
| Host CPU before launch (%) | 36 / 37 | 30 / 34 | 31 / 37 | 34 / 37 |
| Startup | 166.68 / 176.793 | 132.334 / 135.345 | 191.94 / 200.714 | 194.988 / 209.962 |
| Open | 18.606 / 21.424 | 8.077 / 8.316 | 7.271 / 8.122 | 7.738 / 8.276 |
| Next page | 0.693 / 0.99 | 0.831 / 1.123 | 0.926 / 1.301 | 0.916 / 1.335 |
| Previous page | 0.682 / 0.941 | 0.815 / 1.007 | 0.913 / 1.137 | 0.896 / 1.296 |
| Jump | 0.683 / 0.907 | 0.93 / 1.238 | 0.883 / 1.303 | 1.015 / 1.339 |
| Eight-page burst | 0.929 / 1.034 | 0.896 / 0.942 | 1.566 / 2.43 | 0.961 / 1.011 |
| Zoom | 3.226 / 3.635 | 2.602 / 3.356 | 2.532 / 3.043 | 2.85 / 3.694 |
| Resize | 3.132 / 3.667 | 2.374 / 2.426 | 2.376 / 2.528 | 2.278 / 2.743 |
| Frame interval | 110.373 / 220.913 | 110.365 / 110.956 | 108.768 / 110.908 | 109.749 / 113.894 |
| First progress message | 1.204 / 1.242 | 8.577 / 9.488 | 13.365 / 16.386 | 11.323 / 17.561 |
| First usable thumbnail | — | 36.905 / 38.624 | 40.395 / 41.857 | 36.085 / 44.21 |
| Catalog | 36.205 / 39.096 | 36.444 / 38.024 | 39.706 / 41.389 | 35.461 / 43.461 |
| Covers per second | 331.449 / 339.16 | 329.275 / 410.443 | 302.223 / 387.457 | 338.398 / 339.991 |
| Longest catalog event gap | 1.56 / 1.648 | 1.588 / 2.151 | 1.605 / 1.704 | 1.578 / 1.693 |
| Cancel indexing | 4.297 / 6.396 | 3.843 / 5.859 | 4.109 / 4.322 | 3.921 / 4.965 |
| Pages ready (%) | 100 / 100 | 100 / 100 | 100 / 100 | 100 / 100 |
| Interim frames (count) | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| Browsing (MiB) | 87.703 / 87.91 | 84.012 / 84.211 | 86.07 / 86.117 | 83.941 / 84.008 |
| Browsing handles (count) | 305 / 306 | 288 / 288 | 294 / 294 | 288 / 288 |
| Private JXL decode | 89.627 / 94.063 | 92.092 / 96.122 | 88.189 / 95.231 | 88.921 / 102.902 |
| Private PNG decode | 193.077 / 219.226 | 202.928 / 228.039 | 170.087 / 231.844 | 190.172 / 217.284 |
| Peak threads (count) | 47 / 48 | 98 / 98 | 88 / 89 | 97 / 98 |
| Process CPU time | 9593.75 / 9671.875 | 17468.75 / 18046.875 | 16906.25 / 17609.375 | 17984.375 / 18750 |
| Peak working set (MiB) | 296.945 / 297.223 | 367.148 / 367.977 | 340.129 / 340.555 | 367.199 / 368.496 |
| After close (MiB) | 177.102 / 179.684 | 162.289 / 165.945 | 118.414 / 119.008 | 162.43 / 165.402 |
| After close (handles) | 372 / 373 | 694 / 694 | 533 / 554 | 661 / 694 |

Phase 4b reduced eight-page burst time by 38.6% against Phase 4 and won
every warm pair. Per-pair savings ranged from 19.9 to 63.7%. The 600 × 900
startup was mixed. The small open exceeded its alert by median, with
individual changes from −40.5% to +22.1%. The
[original timer](../qvtest/tst_viewer.cpp) samples after a pass through
Qt's event loop. This can include the controls and indexing after paint.
The two fastest warm opens had only the filename when captured, while the
other three already had the index. Host load was higher than in the two
[earlier comparisons](#first-window-and-controls).

Next and previous medians were close to Phase 4. Both were slower than
Phase 0 in all five warm pairs. Jumps also took longer. Other Phase 4
alerts include previous-page, zoom, resize, covers, cancellation and JPEG
XL tails, PNG median and whole-process totals. The profiles cover different
amounts of work. The original viewer passed 12 cases, Phase 4 passed 167
and this build passed 175. The totals do not establish normal browsing CPU
or peak memory.

All 28 initial and settled captures across both comparisons and the two
long sessions matched the reference through the bottom of the 1024 × 633
viewport. In 3 initial captures only the controls below the image were
still updating. Final captures and shortcuts matched. The Phase 4 pairs
matched on 48 normalized profiles and 8,322 settings, image filters,
adjustments, resize results and folder junctions.

### Resources and sustained navigation

The forced GPU test in the Phase 4 comparison raised the working set by a
median of 34.308 MiB across paired before/after samples (32.875–35.887 MiB)
and added 140 handles each time. It did not raise the process high-water
mark at that point. Larger tests run later. Leave the observed increases to
peak and shutdown resources in the record. The retained cost matters for
actual GPU use too.

Two fresh processes at `fbready/runs/20261229T1945075826493Z` each ran 100
navigation cycles and 32 archive open/close cycles. All 7,600 turns had
ready pages and zero interim frames. The first and last browsing samples
and archive samples at cycles 8 and 32 show stable handle counts.

| Process | Browsing MiB | Handles | Archive MiB | Handles |
| --- | ---: | ---: | ---: | ---: |
| 1 | 84.02 → 84.055 | 288 → 288 | 108.695 → 108.73 | 469 → 469 |
| 2 | 83.965 → 83.992 | 288 → 288 | 109.07 → 108.152 | 469 → 469 |

## Windows checks after the layout fix

All configurations below use `d9c2945`. The totals include 51 loader
checks. Functional mode skips 4 timing cases in the Release and Debug
builds and 7 in the profiling builds. The Direct3D comparison is compiled
only when enabled. The first six builds and the separate source rebuild
started in empty build directories. The Debug result is the rerun described
below.

| Configuration | Viewer | JPEG XL | HEIF | Forwarding | Total | Receipt |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| Release | 171 | 10 | 12 | 5 | 249 | `fbready/runs/20261229T1918428823395Z` |
| Debug | 171 | 10 | 12 | 5 | 249 | `fbdebug3/runs/20261229T1924594042803Z` |
| Neither optional codec | 171 | off | off | 5 | 227 | `fbmin3/runs/20261229T1927197839141Z` |
| JPEG XL only | 171 | 10 | off | 5 | 237 | `fbjxl3/runs/20261229T1928504407251Z` |
| HEIF only | 171 | off | 12 | 5 | 239 | `fbheif3/runs/20261229T1930247474018Z` |
| CPU fallback | 170 | 10 | 12 | 5 | 248 | `fbportable/runs/20261229T1930207430924Z` |
| CTest | 171 | 10 | 12 | 5 | 249 | `fbready/runs/20261229T1928208637960Z` |
| Staged runtime | 171 | 10 | 12 | 150 | 394 | `fbready/runs/20261229T1929502983717Z` |
| Extracted source | 171 | 10 | 12 | 5 | 249 | `build/rel/runs/20261229T1922105973114Z` |
| Profiling, CPU | 170 | 10 | 12 | 5 | 248 | `fcpu/runs/20261229T1932573370031Z` |
| Profiling, CPU and GPU | 171 | 10 | 12 | 5 | 249 | `fgpu/runs/20261229T1932076303182Z` |

The standard configurations also checked setup errors for each enabled
codec without its SDK. Each build matched the reference images, 12 resize
results, three adjustments, filter list and shortcuts. The five standard
builds matched their [Phase 4 counterparts](phase4.md#final-windows-checks) on eight normalized
profiles and 1,387 saved settings per build. The others matched the new
Release build.

The [fallback configuration](../HowToBuild.md) disabled `QV_WITH_AVX512`,
`QV_WITH_AVX2_ROWS`, `QV_WITH_D3D11`. The CMake cache, Ninja graph and
compiled objects confirm those paths were omitted. The upstream zimg
routines still select AVX2 at runtime on supported processors. The
comparisons did not simulate a device loss or run on another GPU.

One Debug relaunch failed in `fbdebug3/runs/20261229T1921119993611Z`. The
child verified the maximized window, but its saved profile retained the
previous window size and sort order. The next launch caught the
discrepancy. All 35 executable and DLL hashes matched the passing rerun.
Replaying both steps 20 times in `fbdebug3/relaunch-check1` also passed.
The cause remains unconfirmed. Keep the failed receipt and recheck this
scenario if it recurs.

### Combined package and source

The local `QuickViewer-1.5.0-windows-x64-setup.exe` passed the check
against 189 staged files. All 24 executable and DLL hashes from the viewer
test matched the stage. The paths matched Phase 4. Only the viewer,
association helper, QSVGNative and the two image plugins changed by hash.
All seven launches passed at `package-checks/20261229T1929335819686Z` and
the disposable clean files test passed at
`file-checks/20261229T1929401188431Z`. The staged checks included 30
separate forwarding profiles. No release was published or installed.

The [source archive](../scripts/export-source.ps1) at
`fbexport/QuickViewer-d9c29450502e-source.zip` contains 5,984 files plus
the manifest. The SHA-256, revision and all 18 dependency pins matched. The
45 changed paths since `897c108` matched Git. The rebuild receipt is
relative to the extracted tree outside the checkout. The build used the
same local SDKs, samples and Qt kit.

[Source counter v1](../scripts/count-source.ps1) reports 23,867 → 25,348
lines. Of the 1,481 added lines, 577 are tests, 582 are in the scaling
library, 314 are in the viewer and 8 are in the measurement reader. The
counter excludes HLSL. The two shader passes share a 61-line
[source file](../zimg/resize.hlsl).

## Faster folder turns

### What was costing a page turn

The [earlier measurements](#warm-folder-and-application-results) showed
that even the ready pages took longer than in the original viewer. For
example, next page went from 0.693 to 0.831 ms.
Both viewers already had decoded images. The original viewer skipped the
per-page file version check and file-watch updates. The newer viewer also
spent time redrawing a reduced pixmap on every paint. Updating labels
immediately after the viewport could trigger layout and a second flush
within the same event-loop pass. The original timer includes this work.

[Folder read-ahead](../QuickViewer/src/models/volumemanager.cpp) now
prepares a matching opaque bilinear reduction with the same Qt raster
painter the scene uses. The [fit](../QuickViewer/src/models/imagecontent.cpp)
runs at low priority. A turn can paint the source before that work finishes. Only
unrotated RGB32 reductions up to 4,194,304 destination pixels qualify.
The original frame remains available for zoom, transparency, rotation,
animation, other sizes and unfinished fits. Four layouts matched every
pixel of the original scene. The first regression test caught a 641 × 457
source in place of a ready 423 × 301 fit at
`fgpu/runs/20261229T1958245093339Z`.

[PageManager](../QuickViewer/src/models/pagemanager.cpp) records a painted
position and advances read-ahead on the queued completion of the paint.
Directional folder navigation groups the page controls, file watcher and
version checks on a 16 ms timer. A file already marked dirty is still
validated before use. Page selection does not wait for the timer.

### First folder comparison

The first version, `db9f8f9`, passed the Release and instrumented
functional checks at `fflip/runs/20261229T2006063736705Z` and
`fgpu/runs/20261229T2005573797145Z`. The paired trace against `d9c2945` at
`fgpu/runs/20261229T2011567434444Z` shows median calls per 380 turns /
microseconds per turn, over five warm launches. Intervals overlap and
must not be added. Pixel verification contributes a second viewport paint.

| Work | Before | First implementation |
| --- | ---: | ---: |
| Draw pixmap | 760 / 178.55 | 760 / 44.64 |
| Flush | 760 / 569.22 | 382 / 242.03 |
| Controls | 380 / 45.7 | 2 / 0.37 |
| Layout requests | 2665 / 155.69 | 16 / 1.22 |
| File version | 380 / 68.44 | 2 / 0.13 |
| File watches | 381 / 11.9 | 3 / 1.42 |
| Read-ahead | 380 / 4.47 | 380 / 7.33 |

The Release timer gave these warm medians in milliseconds and counts
of faster pairs at `fflip/runs/20261229T2008453341579Z` and
`fflip/runs/20261229T2014446086125Z`. In the first comparison the original
Qt 6.9.0 viewer and the Qt 6.12.1 candidate also differ in toolkit. The
second comparison uses the same Qt version.

| Work | Phase 0 → candidate | Phase 4 → candidate |
| --- | ---: | ---: |
| Startup | 172.512 → 136.642 (5/5) | 123.436 → 122.931 (4/5) |
| In-app open | 9.968 → 8.875 (4/5) | 6.441 → 6.995 (0/5) |
| Next | 0.757 → 0.312 (5/5) | 0.766 → 0.201 (5/5) |
| Previous | 0.747 → 0.308 (5/5) | 0.759 → 0.198 (5/5) |

Two captures in the first comparison caught the temporary page counter
in the EXIF window, trials 1 and 3. The top 737 rows of all 14 EXIF
captures including the sustained runs matched. The test still opens EXIF
as soon as the image appears. It waits for the index only before saving
the full-window screenshot.

### Rolling folder cache

The two long sessions in `fflip/runs/20261229T2019133566615Z` had
7,598 of 7,600 pages ready. In both, the slowest next page was
turn eight of the first cycle. Starting at page zero, the old opening
policy could schedule the selected image and seven more. Six slots were
pointing before the start of the folder.

The [new window](../QuickViewer/src/models/prefetch.h) moves with the
painted page. The default x64 setting keeps the current page, ten before
and eleven after in a large folder. At the ends, unused slots go to the
reachable side. Smaller limits still apply. Larger caches retain older
pages beyond the active window. There is no fixed 1 GB allocation.
Existing entries shared between consecutive windows are protected before
loading the new edge. Reversing by one page keeps the other 21 decoded
pages. The initial work still follows the first paint. Resumed volumes
keep the saved spread and archives keep their existing read order.

### Paint and return

The [instrumented driver](../qvtest/viewer/profiling.cpp) at
`fgpu/runs/20261229T2043248113603Z` paired the rolling cache with
`db9f8f9`. The first correct paint took 4.045 → 3.93 ms, within variation.
The corresponding event-loop pass took 7.621 → 9.03 ms. The median
number of directory jobs rose from 8 to 20 and the number of fits
from 7 to 19. Those jobs overlap on workers after the first image is
painted. Their durations cannot be added to the foreground time.

Warm median / p95 times are in milliseconds. “Paint” stops
at the first completed viewport paint of the requested file. “Return”
includes later work in the same event-loop pass. The second row waits
for the previous slider update. The third gives Qt an additional 30 ms
to process pending events before each request. Neither wait counts toward
a turn. Earlier viewers lack this instrumentation, so use the
[original timer](#final-folder-results) for cross-version comparisons.

| Timing | Per direction | Next paint | Previous paint | Next return | Previous return |
| --- | ---: | ---: | ---: | ---: | ---: |
| Continuous | 950 | 0.212 / 0.299 | 0.213 / 0.285 | 0.24 / 0.393 | 0.239 / 0.38 |
| Slider current | 50 | 0.424 / 0.504 | 0.363 / 0.488 | 0.745 / 0.901 | 0.654 / 0.853 |
| 30 ms idle | 50 | 0.428 / 0.592 | 0.429 / 0.566 | 0.497 / 0.692 | 0.508 / 0.662 |
| 64 files, no pauses | 235 | 0.319 / 0.489 | 0.32 / 0.454 | 0.572 / 0.901 | 0.558 / 1.046 |

The 64-file check starts after the initial window is ready. It requests
47 pages without pauses and immediately goes back 47, crossing the cache
boundary in both directions. Each paint must match the requested name and
color. The extra warm-up run accounts for the remaining 94 turns.
The 20-file driver starts turning immediately after its opening capture.
In that driver, the median wait for decoded pixels fell from 0.693 to
0.256 µs per request across the five warm runs. All five pairs improved.
The median read-ahead cost was
6.442 → 6.249 µs per turn. The controls refreshed
6 times per 380 turns by median run.

### Final release measurements

The [host and method](#release-comparisons-after-the-layout-fix) stayed
the same, including 35 matched inputs in each comparison. The runtimes
were verified by hash before launch. The archived [Phase 0](baseline.md)
reference uses Qt 6.9.0. Warm results omit the first pair and alternate
which viewer runs first. Receipt paths are relative to `build/`.

- `ffast/runs/20261229T2046015398595Z` compared with `8c26445`.
- `ffast/runs/20261229T2048541739137Z` compared with `897c108`.

**Initial pair** in milliseconds except host CPU, with unknown disk cache state.

| Measurement | Phase 0 | Phase 4b paired with 0 | Phase 4 | Phase 4b paired with 4 |
| --- | ---: | ---: | ---: | ---: |
| Host CPU before launch (%) | 5 | 7 | 11 | 5 |
| Startup | 180.895 | 123.831 | 120.043 | 115.64 |
| Open | 13.775 | 9.551 | 5.756 | 8.445 |
| First usable thumbnail | — | 26.021 | 27.476 | 31.056 |
| Catalog | 30.402 | 25.608 | 27.11 | 30.68 |

**Warm medians / p95s** in addition to the [four primary measurements](#final-folder-results).
Times are in milliseconds unless marked. Each side gives 30 jumps,
30 animation intervals, 50 browsing samples and 15 extra decodes per
format. Other rows have five observations.

| Measurement | Phase 0 | Phase 4b paired with 0 | Phase 4 | Phase 4b paired with 4 |
| --- | ---: | ---: | ---: | ---: |
| Host CPU before launch (%) | 8 / 14 | 12 / 17 | 13 / 20 | 11 / 15 |
| Jump | 0.57 / 0.814 | 0.821 / 1.22 | 0.771 / 1.225 | 0.856 / 1.362 |
| Eight-page burst | 0.816 / 1.047 | 0.305 / 0.318 | 1.164 / 1.227 | 0.309 / 0.327 |
| Zoom | 2.639 / 2.733 | 2.51 / 2.514 | 2.45 / 3.092 | 2.39 / 3.114 |
| Resize | 2.573 / 2.906 | 2.307 / 2.356 | 2.172 / 2.274 | 2.243 / 2.59 |
| Frame interval | 108.66 / 217.165 | 108.63 / 124.103 | 108.726 / 124.057 | 108.564 / 111.542 |
| First progress message | 1.008 / 1.192 | 6.596 / 7.327 | 6.956 / 7.586 | 6.67 / 22.346 |
| First usable thumbnail | — | 26.193 / 28.693 | 29.571 / 34.057 | 29.496 / 46.617 |
| Catalog | 31.117 / 31.639 | 25.757 / 28.288 | 29.05 / 33.591 | 29.104 / 46.219 |
| Covers per second | 385.645 / 400.713 | 465.895 / 470.566 | 413.075 / 425.05 | 412.309 / 479.407 |
| Longest catalog event gap | 1.543 / 1.59 | 1.529 / 1.633 | 1.56 / 1.668 | 1.522 / 1.679 |
| Cancel indexing | 5.129 / 5.745 | 7.436 / 9.216 | 3.644 / 4.047 | 7.578 / 9.559 |
| Pages ready (%) | 100 / 100 | 100 / 100 | 100 / 100 | 100 / 100 |
| Interim frames (count) | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 |
| Browsing (MiB) | 87.699 / 88.004 | 104.891 / 105.223 | 86.012 / 86.113 | 104.824 / 105.484 |
| Browsing handles (count) | 305 / 306 | 342 / 342 | 294 / 294 | 342 / 350 |
| Private JXL decode | 75.912 / 82.933 | 78.58 / 89.012 | 82.969 / 85.525 | 81.453 / 84.444 |
| Private PNG decode | 161.306 / 180.55 | 159.938 / 171.957 | 192.912 / 219.354 | 165.802 / 199.018 |
| Peak threads (count) | 48 / 48 | 105 / 107 | 87 / 89 | 106 / 107 |
| Process CPU time | 8281.25 / 8656.25 | 16718.75 / 17046.875 | 16812.5 / 17031.25 | 16843.75 / 17796.875 |
| Peak working set (MiB) | 296.234 / 297.008 | 374.488 / 376.008 | 339.906 / 341.59 | 373.809 / 376.938 |
| After close (MiB) | 177.449 / 178.617 | 189.414 / 190.18 | 118.055 / 119.434 | 189.094 / 189.848 |
| After close (handles) | 372 / 373 | 748 / 748 | 533 / 554 | 715 / 748 |

Against Phase 0, the eight-page burst took 62.6% less time.
Slider jumps took 44% longer. The first progress message can refer
to an empty folder in the original viewer. Only the newer builds report
a usable thumbnail. Process totals cover 12 viewer cases for Phase 0,
167 for Phase 4 and 179 here, including the added correctness checks.

Against Phase 4, the small open, cancellation and resource use exceeded
alerts. Resize and catalog tails rose. The largest catalog time,
46.219 ms, coincided with the slowest first progress notification,
22.346 ms, in the third warm pair. Only one of the five
catalog times exceeded the Phase 4 p95. The overall median barely changed.
[Cancellation](../qvtest/viewer/catalog.cpp) cost 108% more than in
Phase 4 and 45% more than in Phase 0. This test waits for every
worker in the global pool to finish. The
[dialog](../QuickViewer/src/catalog/managedatabasedialog.cpp) requests
cancellation and returns. These timings do not isolate button latency.
More work in the shared pool is a possible contributor. Catalog code
did not change during this phase.

Both sets of six candidate captures matched the Release screenshots and
shortcuts. All 28 immediate and settled viewports, including the long
sessions, matched. The paired Phase 4 checks matched all 8,322 values
across 48 profiles. Both 100-cycle sessions in
`ffast/runs/20261229T2053241310094Z` had zero incorrect intermediate
frames. The times below use the same warm-table units and percentiles.
Memory and handles show the first and last samples.

| Process | Ready | Next | Previous | Browsing MiB | Handles | Archive MiB | Handles |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 3800 / 3800 | 0.207 / 0.278 | 0.205 / 0.28 | 105.246 → 105.328 | 340 → 342 | 108.789 → 108.789 | 470 → 470 |
| 2 | 3800 / 3800 | 0.189 / 0.279 | 0.187 / 0.269 | 105.008 → 105.168 | 344 → 346 | 154.938 → 154.938 | 481 → 481 |

### Other image workloads

In `fgpu/runs/20261229T2045014869406Z`, all 168 final image hashes
matched both the previous cache and the initial profiling build. The
GPU counters recorded no adapter, uploads, scaled frames or texture bytes. These are warm
median times to first paint / selected quality on the
[large-image workload](#first-paint-and-selected-quality), in milliseconds.

| Filter | Launch | Folder | Jump | CBZ |
| --- | ---: | ---: | ---: | ---: |
| Bilinear | 127.529 / 127.529 | 41.26 / 41.26 | 25.871 / 25.871 | 2.997 / 2.997 |
| Nearest neighbor | 126.446 / 126.446 | 41.767 / 41.767 | 26.31 / 26.31 | 3.064 / 3.064 |
| Bicubic | 129.236 / 134.435 | 41.157 / 44.211 | 25.162 / 26.965 | 3.218 / 3.218 |
| Spline16 | 127.593 / 132.826 | 41.428 / 44.506 | 25.05 / 26.884 | 3.071 / 3.071 |
| Spline36 | 127.162 / 131.593 | 41.367 / 44.228 | 24.85 / 29.854 | 3.378 / 3.378 |
| Lanczos3 | 127.872 / 132.854 | 41.095 / 44.058 | 24.602 / 30.448 | 3.257 / 3.257 |
| Lanczos4 | 126.154 / 130.822 | 41.926 / 45.279 | 25.282 / 29.675 | 3.257 / 3.257 |

Compared with `db9f8f9`, Spline36 on CBZ crossed its 5% median
alert by 0.2 percentage points. Several archive and jump tails and the
nearest-neighbor launch tail exceeded their alerts. The 7z turn median
went from 0.497 to 0.572 ms, and the CBZ turn p95 fell from
2.889 to 0.897 ms. The [six-file trade-off](#navigation-after-prioritizing-the-first-frame)
remains. First PNG and JXL times were 187.034 and 109.546 ms.
Full sequences took 467.651 and 370.154 ms. No new scaling or archive
speedup is attributed to the folder window.

## Final Windows checks

The [navigation tests](../qvtest/viewer/navigation.cpp) reproduced all
three remaining problems before their fixes.

| Scenario | Failing receipt | Fixed receipt |
| --- | --- | --- |
| Starting at the first page, page eight missing | `fgpu/runs/20261229T2026336670535Z` | `fgpu/runs/20261229T2028040276783Z` |
| Overlapping images decoded again in a 64-file folder | `fgpu/runs/20261229T2030189916333Z` | `fgpu/runs/20261229T2031131821540Z` |
| Timer fires with a newer paint pending | `fgpu/runs/20261229T2032106487989Z` | `fgpu/runs/20261229T2033061628928Z` |

The overlap test checks storage identity through two reversals, with
both 22 and 6 slots. A pending controls update now follows the next
completed paint even when its timer expired during page selection.
Previously, three quick turns refreshed the controls three times
(`fgpu/runs/20261229T2002105541703Z`). The updated tests require
the most recent position to be published after the paint and every
painted position to have its progress recorded.

At `683c7e0`, every build below passed the 51 loader checks.
The functional suites omit timed workloads. The instrumented driver
skips seven timing cases and the other configurations skip four.
The portable test omits the Direct3D comparison. Comparing like configurations
matched 12 resize results, three adjustments, filter lists, shortcuts,
screenshots and 1,387 settings values across eight profiles.

| Configuration | Viewer | JPEG XL | HEIF | Forwarding | Total | Receipt |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| Release | 175 | 10 | 12 | 5 | 253 | `ffast/runs/20261229T2034305599302Z` |
| Instrumented Release | 175 | 10 | 12 | 5 | 253 | `fgpu/runs/20261229T2034272649303Z` |
| Debug | 175 | 10 | 12 | 5 | 253 | `ffastdebug/runs/20261229T2038509469346Z` |
| Neither optional codec | 175 | off | off | 5 | 231 | `ffastmin/runs/20261229T2040154194273Z` |
| No D3D11, AVX-512 or AVX2 rows | 174 | 10 | 12 | 5 | 252 | `ffastfallback/runs/20261229T2040486344339Z` |
| Release CTest | 175 | 10 | 12 | 5 | 253 | `ffast/runs/20261229T2037481054720Z` |
| Staged combined app | 175 | 10 | 12 | 150 | 398 | `ffast/runs/20261229T2039235668542Z` |
| Independent source build | 175 | 10 | 12 | 5 | 253 | `rel2/runs/20261229T2054228799299Z` |

The fallback's build graph, CMake settings and objects confirmed the
absence of the six AVX-512 objects, AVX2 row code and Direct3D module.
The five upstream runtime-dispatched AVX2 objects remain. The clean Debug
run also passed the [window restoration check](#windows-checks-after-the-layout-fix).
The single-codec checks in that section predate this cache change.
Only the combined HEIF and JPEG XL package was built here.

The installer check (`package-checks/20261229T2039026584483Z`) verified all
189 staged files and 7 launches. All 24 executable and DLL hashes
from the Release viewer matched the staged files. The file-operation test
passed at `file-checks/20261229T2039091819066Z`. No version was installed or
published.

The [source archive](../scripts/export-source.ps1)
`ffastexport/QuickViewer-683c7e02d454-source.zip` contained 5,984 files plus the
manifest. Its SHA-256, revision and 18 pins matched. All 19 changed
paths since `d9c2945` agreed with Git. The first extracted-tree check at
`rel/runs/20261229T2041557863219Z` stopped because the external
SDKs were missing. The HEIF diagnostic probe found the missing JXL SDK
first. After matching the 90 SDK files and 24 samples to the prior
build, the fresh `rel2` build and tests passed. Both receipt paths are
relative to `build/` in the extracted source tree.

The [source counter](../scripts/count-source.ps1) reports
23,867 → 25,710 lines since Phase 4. The folder changes after
`d9c2945` account for 61 viewer lines and 301 test lines.

## Phase 5 reference

Use the combined Release at `683c7e02d454f94e8df3524a7b919a77c8666e8c`
with `-ReferenceRun build/ffast/runs/20261229T2048541739137Z` for
[Phase 5](../plans/modernization.md#5-modernize-the-interface). Keep the
[original driver comparison](#final-folder-results) for both single-page
directions. Use `fgpu/runs/20261229T2043248113603Z` for direct paint,
idle and scrolling measurements, and
`fgpu/runs/20261229T2045014869406Z` for all seven filters.
Ask before running benchmarks. Recheck small opens, slider jumps, archive
tails and catalog cancellation. Measure the cancel signal and global
pool shutdown separately while preserving the original end-to-end timer.

The results apply to the Windows x64 raster viewer on the Ryzen 9 9950X3D
and RTX 4090 at 96 DPI. Physical display timing, cold disk, other
processors, macOS, Linux and the private OpenGL path remain unverified.
The [release policy](../plans/modernization.md#6-validate-and-prepare-a-release)
calls for both optional codecs in one package during rapid iteration.
