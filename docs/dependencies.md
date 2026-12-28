# Dependency inventory

This inventory covers the Windows x64 release path and the other configurations
present in the qmake projects. Candidates were checked on 2026-12-28. Recheck
upstream before a release. See the [baseline](baseline.md) for the original
environment and [verification procedure](verification.md) for the build,
package, test and measurement commands.

The [Windows tool manifest](../scripts/windows-tools.json) records the source
URL and SHA-256 of each downloaded tool archive. Each `package.json` records
the actual staged filenames, hashes and PE versions, including binaries with
no version resource. Each `run.json` records the submodule revisions, compiler,
Qt kit, test inputs, counts and command logs. Run paths below are relative to
the ignored `build/` directory. Keep both sides of each paired run.

## Qt

| Component and purpose | Baseline → selection | Source and disposition |
| --- | --- | --- |
| Qt Base, SVG, Image Formats and Translations | 6.9.0 → 6.12.1 | [Stable distribution](https://download.qt.io/official_releases/qt/6.12/), [x64 MSVC kit](https://download.qt.io/online/qtsdkrepository/windows_x86/desktop/qt6_6121/qt6_6121_msvc2022_64/). Use the matching Core, GUI, Widgets, Network, SQL, SQLite, SVG, QPA, style and image plugins. |
| Qt build and test tools | 6.9.0 → 6.12.1 | qmake, moc, uic, rcc, windeployqt and Qt Test come from Base. Qt Tools supplies lrelease and lupdate. Compile the application's TS files when staging. Keep the existing Greek Qt catalog because the kit omits it. |
| Libraries embedded by Qt | Follow the selected kit | The four binary SPDX documents in the package's `licenses/` directory identify upstream sources, versions, notices and license expressions. The kit's `sbom/qttools-*.spdx` covers the build-only tools. Components identified only by an upstream revision or as unknown retain Qt's attribution. |

Use the [open-source Qt licenses](https://doc.qt.io/qt-6/licensing.html).
The application distributes the shared modules with GPLv3 QuickViewer. The
SPDX records distinguish each module's license options from those of its
third-party code. Keep the complete records, including build tools and
attributions for code paths outside the deployed Windows subset.

Notable changes inside the Qt binary distribution include SQLite 3.49.1 →
3.54.1, libjpeg-turbo 3.1.0 → 3.2.1, libpng 1.6.47 → 1.6.59, libtiff 4.7.0 →
4.7.2, WebP 1.5.0 → 1.6.0, zlib 1.3.1 → 1.4, FreeType 2.13.3 → 2.15.0,
HarfBuzz 10.4.0 → 15.1.0 and PCRE2 10.45 → 10.49. These are compiled into
Qt. Upgrade them through a compatible Qt kit or a complete Qt rebuild.
Check the [Qt source patches](https://download.qt.io/official_releases/qt/6.12/)
before distribution. The prebuilt kit does not include subsequent patches
just because they appear in the same release directory.

The Windows x64 default keeps `QV_WITHOUT_OPENGL`. Both kits lack the private
`qgraphicsshadereffect_p.h` used by the legacy shader path. Enabling it requires
a port or matching private headers. The Windows Direct2D condition matches
both tested minor versions. The package includes qdirect2d and qwindows.
Neither kit supplied another HEIF, AVIF or JPEG XL handler.

### Qt validation

With the original compiler and SDK, `qt6121/runs/20261228T1534179920378Z`
passed the clean build and tests. The packaged runtime passed
`package-checks/20261228T1537413089111Z`. The two six-pair runs in
`qt6121/runs/20261228T1538245096253Z` and `qt6121/runs/20261228T1540083334647Z`
matched the baseline's decoded pixels and shortcuts. The only changed
application translation was the previously near-empty English catalog.
The kit still emitted existing deprecation warnings and C4715 in
`PageManager::loadVolumeWithFile`. Track these in the code review phase.

Forward navigation took longer on the Qt 6.12.1 offscreen platform. The
untouched 6.9 test executable initially failed to load with the new Qt Test
library because of a private timeout-message symbol. A disposable build
omitted only that extended message and retained the assertions. The same
executable ran under both kits in
`qt6121/runs/20261228T1545199328546Z-same-driver`. Median forward time rose
from 0.92 to 1.14 ms across 950 turns per kit. Each page was already
available. Timing stops before color sampling. CPU load was high, and the
viewer never presented these frames on a physical display. Keep the current
kit and profile native Windows painting under controlled load before
optimizing. No speed improvement is inferred from this update.

## Compiler and installer tools

| Component and purpose | Baseline → selection | Source, terms and decision |
| --- | --- | --- |
| C/C++ compiler, linker and nmake | 19.44.35230 → 19.53.37101 (toolset 14.53.37101) | [VS 2026 18.13.2](https://learn.microsoft.com/en-us/visualstudio/releases/2026/release-notes), [Microsoft Build Tools terms](https://visualstudio.microsoft.com/license-terms/). Both [supported MSVC toolsets](https://doc.qt.io/qt-6/windows.html) built the selected Qt application. |
| C++ runtime | VC143 → VC145 | Use the toolset's matching release x64 DLLs. [Microsoft redistribution list](https://learn.microsoft.com/en-us/visualstudio/releases/2026/redistribution). Keep the Debug CRT in the local test environment. |
| Windows headers, import libraries, resource and manifest tools, Direct3D compiler and DXIL | 10.0.19041.0 → [10.0.28000.3231](https://learn.microsoft.com/en-us/windows/apps/windows-sdk/downloads) | [Microsoft SDK terms](https://aka.ms/WinSDKLicenseURL). Use the stable CPP and CPP.x64 NuGet packages with layout version 10.0.28000.0. Verify Microsoft's NuGet SHA-512 on a version change. The manifest pins SHA-256 for replay. |
| NSIS and bundled Modern UI plugins | 3.12 → 3.13 | [Portable release](https://sourceforge.net/projects/nsis/files/NSIS%203/3.13/), [license and bundled components](https://nsis.sourceforge.io/License). Verify the [published archive digest](https://community.chocolatey.org/packages/nsis.portable/3.13.0) before extraction. |
| PowerShell, Windows tar, Git and 7-Zip | Developer prerequisites | Tested with PowerShell 7.7.0 (MIT, 7.4+ required), Windows tar 3.8.9 with Zstandard support (libarchive, BSD), Git 2.49.0.windows.1 with submodules (GPLv2) and 7-Zip 25.01 for extraction. Keep the system tools separate from the packaged viewer. |

The Visual Studio stable channel's catalog size and digest disagreed with the
downloaded manifest. It served only to locate candidates. All six VSIX files
matched the SHA-256 values in their Microsoft CDN addresses. Before use, Windows
Packaging verified the Microsoft OPC signatures, certificate chain and coverage
of every file under `Contents/`. The repeat extraction reproduced all 528
files. The pinned archives contain the tools, CRT, headers, libraries and
English diagnostics for x64. No global installation is needed.

The Release build `vc145/runs/20261228T1548285838225Z` passed. The three
Direct3D support DLLs matched the SDK's x64 Redist files. The package check
`package-checks/20261228T1552095757258Z` verified the matching app-local
runtime. The NSIS 3.13 scope, upgrade, reset, retention and uninstall checks
used the same isolated setup as the [baseline](baseline.md#installer-checks).

The first Debug archive test (`vc145-debug/runs/20261228T1554410991843Z`)
crashed before its first assertion. Windows selected the system's
14.29.30157 Debug runtime despite the newer directory on PATH. The same
binary passed with 14.53.37101 beside it. Deploying the matching DLLs with
qmake and copying them beside the disposable tests fixed all three suites
and three Debug viewer launches in `vc145-debug/runs/20261228T1559427037215Z`.
Use `vc145/runs/20261228T1602007163979Z` for the Release comparison between
the two toolsets with each build's own runtime.

## Image plugins

Both optional SDKs were already on the latest stable x64 packages checked.
The [JPEG XL installer](../scripts/install-libjxl.ps1) pins the official
shared archive by SHA-256. The [HEIF installer](../scripts/install-libheif.ps1)
pins each conda-forge win-64 build and sample by SHA-256. Compare the build
string as well as the version when checking the channel. The DLL lists for
[JXL](../qjxl/runtime.txt) and [HEIF](../qheif/runtime.txt) drive the build
and installer. The package check records the actual binaries and notices.

| Component | Selected revision, candidate and use |
| --- | --- |
| [libjxl](https://github.com/libjxl/libjxl/releases/tag/v0.13.0) | 0.13.0, BSD-3-Clause. Use the shared decoder and color management DLL with Qt's thread pool. No separate `jxl_threads` runtime. |
| [Brotli](https://github.com/google/brotli/releases) | 1.2.1, MIT. Keep the three DLLs supplied with libjxl, including the encoder dependency. |
| [Highway](https://github.com/google/highway/releases) | The upstream binary uses 1.2.0 (Apache-2.0). 1.4.0 is newer. The SIMD code is compiled into the SDK, so revisit with an upstream rebuild or a separately tested source build. |
| [skcms and sjpeg](https://github.com/libjxl/libjxl/tree/v0.13.0/third_party) | Follow the libjxl source references for color management and JPEG support, `96d9171c94b937a1b5f0293de7309ac16311b722` (BSD) and `dd4d9857c58a25713711a46d37385ad23ca2177e` (Apache-2.0). Preserve the SDK's full set of notices. Its giflib, JPEG, PNG, WebP and zlib utility DLLs are excluded from staging. |
| [libheif](https://github.com/strukturag/libheif/releases/tag/v1.23.7) | 1.23.7 LGPL build 4. Container, metadata and decoder selection. |
| [libde265](https://github.com/strukturag/libde265/releases) | 1.1.3, LGPL. HEVC decoding. |
| [dav1d](https://code.videolan.org/videolan/dav1d/-/tags) and [AOM](https://aomedia.googlesource.com/aom/+refs) | libdav1d7 1.5.5 (BSD) and libaom 3.15.3 (BSD and AOM terms). Keep both AV1 dependencies imported by the HEIF package. |
| [libsharpyuv](https://chromium.googlesource.com/webm/libwebp/+refs) | libwebp-base 1.6.0 (BSD). Only the YUV conversion DLL is needed here. |

Fresh extractions reproduced every file in both SDKs. Damaged archive tests
in a disposable copy failed without replacing either installed SDK. On Unix
the optional plugins depend on the target system's pkg-config modules.
Check those versions and native plugin selection on each target.

The new loader regression first failed in
`vc145/runs/20261228T1604503361849Z`. The GIF and EXIF classifiers depended
on prior image plugin enumeration. Independent, immutable first-use lists
passed with both plugins disabled (`codec-none/runs/20261228T1605562498236Z`),
only JPEG XL (`codec-jxl/runs/20261228T1609492825585Z`) and only HEIF
(`codec-heif/runs/20261228T1612148958895Z`). The enabled suites include
bare and container JXL, animation, HEIF and AVIF sequences, invalid data
and allocation limits.

The combined build passed in `codecs/runs/20261228T1615430185703Z`
and staged deployment in `package-checks/20261228T1620420304416Z`.
The six pairs in `codecs/runs/20261228T1620488266347Z` matched all 18
decoded images and default shortcuts against the prior toolchain build.
The small timing differences under load do not establish a speed change.
