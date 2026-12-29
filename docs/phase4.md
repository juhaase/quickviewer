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
