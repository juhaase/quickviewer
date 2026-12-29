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
