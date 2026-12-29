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

## CMake migration

`66881e1` recorded the budget. `47ab7d1` ported the application, plugins,
helper, libraries, tests, SDK validation and packaging to [CMake](../CMakeLists.txt).
See the [build guide](../HowToBuild.md) and [verification commands](verification.md).
The Windows runs used the pinned Qt 6.12.1, MSVC 19.53, CMake 4.5.2 and
Ninja 1.13.2 kit with 12 jobs. Receipts below are relative to `build/`.

| Check | Evidence and result |
| --- | --- |
| Clean Release and Debug | `p3rel/runs/20261229T0937127881992Z`, `p3dbg/runs/20261229T0938206054642Z`. The two missing SDK probes failed as expected in each build. Both passed functional tests. |
| Independent exclusions | `p3min/runs/20261229T0940313567495Z`, `p3jxl/runs/20261229T0942004973672Z`, `p3heif/runs/20261229T0943352631155Z`. Only the requested plugins and suites ran. `p3lean` built without tests or Luminor. |
| Incomplete deployment | `p3rel/runs/20261229T0940580722095Z`. The full configuration rejected a runtime copy missing `qjxl.dll`. |
| Viewer | `p3rel/runs/20261229T0946562759852Z`. Resizing, adjustment and image-filter results matched the 1.5.0 release run. All three PNG captures and the shortcut list were byte-identical. An early functional run skipped fixture creation with timed workloads. The functional mode now prepares those fixtures independently. |
| Windows package | `package-checks/20261229T0950101490581Z`. Seven launches passed. The file list matched all 189 entries from 1.5.0. Only the five rebuilt binaries changed. `3c48c91` subsequently restored the helper and SVG library version resources. |
| Recheck | CTest `p3rel/runs/20261229T0950198116313Z`. Release `20261229T0951137764942Z` and Debug `p3dbg/runs/20261229T0952143339450Z` passed the revised functional suites. |

**Forwarding shutdown.** A second viewer crashed in
`p3rel/runs/20261229T0940373221075Z/viewer-routing-1`. Its worker stack
showed a Qt directory constructor. The unsymbolized application frames
prevented a definitive attribution. Inspection found a startup task
resolving the progress path through the application while the forwarding
client could exit without waiting for it. Thirty retries passed before
the repair (`20261229T0943262756990Z`). `293cd99` passed the file name by
value, waited for outstanding work on all exits and tested an independent
progress file. Thirty routing profiles then passed in the viewer run above.

The 1.5.0 tag preserves the former qmake projects, including standalone
zlib and QuaZip wrappers. The viewer still builds zlib's Deflate64 files.
The Qbs language-index generator has a separate purpose. The AppImage
and macOS bundle targets, private OpenGL path and non-MSVC toolchains
require native validation. Next, trace unused paths before changing the
application's behavior and state boundaries.

## Reference cleanup

The CMake transition finished at `4e74e50`. For `58c48c7`, checked the
Windows menu callback against its disabled registration, Qt forms, implicit
slot names, translation catalogs and resources. The active event filter
still handles Leave. The archive loader is linked directly. No registered
file-loader plugin, packaged library or connection used the old interface.
The cache templates stay in the header. `157e899` replaced the unused
QObject shells in zimg and Luminor with functions and retained filter IDs.
`7aafef2` removed unused zimg and QuaZip compatibility headers and the old
EXIF flash patch. Keep the signed EXIF patch and the non-Windows inputs.

Release `p3rel/runs/20261229T0959555808658Z` passed after adding the
QColorSpace include that the narrower Luminor header exposed as missing.
Captures, shortcuts, filters and pixel checks matched 1.5.0. The remaining
historical Windows filter binaries are excluded from the build and export.
Next, consolidate format discovery for the viewer and association helper.

## Image formats

`dcbf15f` covered the five JPEG suffixes before moving the rules. `7f3e63f`
centralized installed reader discovery and hints in
[ImageFormats](../fileloader/imageformats.cpp). The viewer, association
helper, metadata reader, directory and archive loaders and cover workers
share those rules. The association dialog retains its supported choices.
Archive types and multipart rules stay in IFileLoader. Both kinds of cover
use the same scaling steps and retain JPEG quality 90 for directories and
85 for archives. Workers return encoded bytes and dimensions.

`e958112` removed redundant attempts to recognize unchanged bytes after
the hinted and automatic readers fail. A PNG named as a JPEG opened before
and after the change. See `p3rel/runs/20261229T1016297238218Z` and
`20261229T1018005889548Z`. The latter matched 1.5.0 on pixel results,
filters, shortcuts and PNGs. The codec permutations passed in
`p3min/runs/20261229T1010061526574Z`, `p3jxl/runs/20261229T1012419405592Z`
and `p3heif/runs/20261229T1014383258799Z`. Check the final package for
missing plugins separately. Next, clarify ownership and cache invalidation.
