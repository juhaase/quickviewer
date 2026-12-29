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
