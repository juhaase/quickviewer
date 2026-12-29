# Phase 3 refactoring

## Source budget

Before editing the clean tree on 2026-12-29, counter v1 measured **24,011**
lines in 103 files at `666821ccf51cab95afea9bec2765aac97d21f3a3` on
`master`. The [1.5.0 release](archive-release-review.md) gives the same
count. Keep the [Phase 2 reference](phase2.md#corrected-windows-reference)
and the release build intact for comparison.

Run the [counter](../scripts/count-source.ps1) from the repository root in
PowerShell 7.2 or newer. Use `-ByFile` for the individual contributions.

```powershell
./scripts/count-source.ps1 666821c
./scripts/count-source.ps1 HEAD
```

The counter reads Git blobs, excludes blank and comment-only lines and
counts a line with both code and a comment once. It includes first-party
C/C++ and Objective-C++ files, Qt forms, shaders, plugin metadata, SQL,
the test drivers and the measurement reader. Submodules, generated Luminor
headers, Qt's FlowLayout example, themes and other assets, translations,
documentation, build files and build or packaging automation are excluded.
The same paths and rules apply to both revisions.
