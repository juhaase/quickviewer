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

Qt 6.12 lists [Windows 10 version 1809 or later and Windows 11](https://doc.qt.io/qt-6.12/windows.html)
for x64. The prebuilt Qt Core imports `icuuc.dll`, the common library
provided by [Windows ICU](https://learn.microsoft.com/en-us/windows/win32/intl/international-components-for-unicode--icu-).
Use the OS component on Windows. The import review of all 53 binaries in
the clean package found only Windows imports outside the payload, after
excluding API sets. Native launches and import lists cannot substitute for
a test on a fresh operating system.

### Qt validation

With the original compiler and SDK, `qt6121/runs/20261228T1534179920378Z`
passed the clean build and tests. The packaged runtime passed
`package-checks/20261228T1537413089111Z`. The two six-pair runs in
`qt6121/runs/20261228T1538245096253Z` and `qt6121/runs/20261228T1540083334647Z`
matched the baseline's decoded pixels and shortcuts. The only changed
application translation was the previously near-empty English catalog.
The kit still emitted existing deprecation warnings and C4715 in
`PageManager::loadVolumeWithFile`. The [file-open fix](#folder-change-during-an-image-open)
removed that missing return path. The [Phase 2 diagnostic review](phase2.md#diagnostics-and-repeated-operation)
records the remaining deprecation in the action manager.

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

### Runtime selection for the tools

A fresh setup at `9f7bba6` found `MSVCP140`, `MSVCP140_1`, `VCRUNTIME140`
and `VCRUNTIME140_1` in System32 while running qmake. The check in
`p1/src/build/qmake-runtime-20261228T1829238055099Z` recorded the module
paths. Compiling successfully on a developer machine can hide this dependency.
The tool installer now extracts the pinned x64 CRT beside qmake, even when
selecting Qt alone. The Luminor build uses the selected compiler's release
runtime in the temporary generator directory.

The Qt-only extraction in `qt-only/build/qmake-runtime-20261228T1840151525446Z`
and the full installation in `p1k/src/build/qmake-runtime-20261228T1842396089656Z`
loaded all four DLLs from the kit. Both directories used by Qt and the
generators had all ten release runtime files, checked by SHA-256. The eight
published filter headers, libraries and notice matched the previous build.
The runtime stays out of that filter SDK.

## Image plugins

The original Windows builds used the official shared libjxl package
and the conda-forge HEIF SDK. The [JPEG XL installer](../scripts/install-libjxl.ps1)
now builds the [0.13.0 source pin](https://github.com/libjxl/libjxl/commit/5a7da83447212fe4900fc29ce97430b881caa67e)
with [CMake 4.5.2](https://github.com/Kitware/CMake/releases/tag/v4.5.2)
(BSD-3-Clause) and [Ninja 1.13.2](https://github.com/ninja-build/ninja/releases/tag/v1.13.2)
(Apache-2.0). Both tools use the publishers' release asset SHA-256 values.
The [HEIF installer](../scripts/install-libheif.ps1) builds the
[1.23.7 source pin](https://github.com/strukturag/libheif/commit/12a259a5882dd99d45ec5fc77e296a3b620d1e2e).
It verifies the [libde265 release](https://github.com/strukturag/libde265/releases/tag/v1.1.3)
and [VideoLAN archive](https://download.videolan.org/pub/videolan/dav1d/1.5.5/)
against upstream SHA-256 values. Three test images come from the submodule.
Four more are pinned to external sources and SHA-256 values.
The AV1 build uses [Meson 1.13.1](https://pypi.org/project/meson/1.13.1/)
(Apache-2.0) in a local [uv](https://docs.astral.sh/uv/) environment
and [NASM 3.02](https://www.nasm.us/pub/nasm/releasebuilds/3.02/win64/)
(BSD-2-Clause). Verify the wheel against PyPI and the archive against the
[Scoop manifest](https://github.com/ScoopInstaller/Main/blob/master/bucket/nasm.json)
when updating. The DLL lists for
[JXL](../qjxl/runtime.txt) and [HEIF](../qheif/runtime.txt) drive the build
and installer. The package check records the actual binaries and notices.

| Component | Selected revision, candidate and use |
| --- | --- |
| [libjxl](https://github.com/libjxl/libjxl/releases/tag/v0.13.0) | 0.13.0, BSD-3-Clause. Use the shared decoder and color management DLL with Qt's thread pool. No separate `jxl_threads` runtime. |
| [Brotli](https://github.com/google/brotli/releases) | 1.2.1, MIT. Build all three DLLs from `db24a98`, including the encoder dependency. |
| [Highway](https://github.com/google/highway/releases) | Keep libjxl's 1.2.0 pin `457c891` (Apache-2.0) with CPU dispatch. Revisit 1.4.0 with the next libjxl update. |
| [skcms](https://github.com/libjxl/libjxl/tree/v0.13.0/third_party) | Color management, `96d9171c94b937a1b5f0293de7309ac16311b722` (BSD). Omit the CLI tools, sjpeg and their extra dependencies. Package all four license files generated by CMake. |
| [libheif](https://github.com/strukturag/libheif/releases/tag/v1.23.7) | 1.23.7 LGPL. Container, metadata and sequences. Link both decoders directly with external plugin loading disabled. |
| [libde265](https://github.com/strukturag/libde265/releases) | 1.1.3, LGPL. HEVC decoding. |
| [dav1d](https://code.videolan.org/videolan/dav1d/-/tags) and [AOM](https://aomedia.googlesource.com/aom/+refs) | dav1d 1.5.5 (BSD) decodes AV1 with assembly enabled. The former conda-forge build also imported libaom 3.15.3 (BSD and AOM terms). Omit the second AV1 implementation from the read-only build. |
| [libsharpyuv](https://chromium.googlesource.com/webm/libwebp/+refs) | The earlier HEIF binary imported libwebp-base 1.6.0 (BSD) for conversion. Omit it from the new build. Recheck if adding encoding. |

The original binary SDK checks reproduced every file in both packages. Damaged archive tests
in a disposable copy failed without replacing either installed SDK. On Unix
the readers use pkg-config to find the required development packages.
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

## Archive readers

This section records Phase 1. Phase 2 replaced these readers in all active
qmake targets. See the [replacement archive dependencies](archive-reader.md)
and [published installer review](archive-release-review.md). Links to the
retired inputs below refer to the preserved 1.4.1 source.

| Input | Baseline → selection | Source, terms and decision |
| --- | --- | --- |
| [Qt7z](https://github.com/juhaase/quickviewer/blob/v1.4.1/Qt7z/Qt7z/Qt7z.pri) | Local tree `95c93232274f18de7f9935ffe8e9fcd4fd576a05` → updated project file | The qmake target builds lib7zip and two support sources. QuickViewer's stream and file handling lives in [fileloader](https://github.com/juhaase/quickviewer/blob/v1.4.1/fileloader/fileloader7zarchive.cpp). The separate Qt7z CMake example and classes are outside this path. Retain the local integration under the project license. |
| [lib7zip](https://github.com/kanryu/lib7zip/commit/e768a07d9ac182cd37007e2088e0c278f2d7485d) | 3.0 fork, `e768a07` → same | MPL-2.0. The fork tip loads from the executable directory. Preserve that behavior when comparing with [stonewell](https://github.com/stonewell/lib7zip). Test another wrapper only if the fork can no longer use a supported SDK. |
| [7-Zip SDK](https://github.com/ip7z/7zip/releases/tag/26.06) | 19.00 → 26.06 for MSVC | LGPL and component-specific terms. [Install the verified source](https://github.com/juhaase/quickviewer/blob/v1.4.1/scripts/install-7zip.ps1) for current COM headers, MyWindows and PropVariant. Keep the 19.00 tree `c074f9b74b252fb6f6290b1f5081c57d2e33f5c0` for fallback, MinGW and the separate CMake path until tested there. The historic FileIO patch is outside the qmake source list. |
| [7z.dll](https://www.7-zip.org/download.html) | 19.00 developer copy → 26.06, matching the published x64 installer | Verified x64 and x86 DLLs from the official release. [Runtime terms](https://github.com/juhaase/quickviewer/blob/v1.4.1/Qt7z/Qt7z/windll/License.txt) include LGPL, BSD and unRAR restrictions. Only x64 was executed. Packaging defaults to the tested DLL. |
| [p7zip](https://github.com/p7zip-project/p7zip/releases/tag/v17.05) | 17.04 → tag v17.05, `a45b8830cafda25e76d7120b0462daa82c382a7a` | Unix sources, LGPL with component-specific terms. The upstream header still says beta. Compared all 1,605 vendored files, preserving the two local StdAfx includes and trimming one new trailing space. The native `7z.so` or `lib7z.so` is external. Verify its ABI on Unix before switching to official 7-Zip or shipping. |
| [UnRAR](https://www.rarlab.com/rar_add.htm) | 7.20 beta 2 → 7.30 final | [Verified source archive](https://github.com/juhaase/quickviewer/blob/v1.4.1/unrar/UNRAR_VERSION.txt), [extraction license](https://github.com/juhaase/quickviewer/blob/v1.4.1/unrar/unrar/license.txt). The old text file incorrectly said 5.5.2. Compared all 159 files with the release, then restored the [file sharing patch](https://github.com/juhaase/quickviewer/blob/v1.4.1/unrar/unrar_file.cpp.patch). |

The official release assets `7z2606-x64.exe` and `7z2606.exe` had SHA-256
`9b697f65ecc2d9b0152f5ee96d72dde522a7827690349d9307935dacf40f42ec` and
`5e38f80c3752de43887e7a99ad10668c14bf64dcc929a636510b54616ea7dec7`.
The SDK uses the separate source archive. A direct SDK swap failed to compile
the old COM declarations in `probe-7zip-upstream/build.log`. After mapping
those declarations the untyped time properties were ambiguous. The
[compatibility header](https://github.com/juhaase/quickviewer/blob/v1.4.1/Qt7z/Qt7z/lib7zip-compat.h) and an adapted copy
of one callback source passed in `probe-7zip-compat3`. Revisit both changes
when lib7zip supports the new interfaces directly. The SDK installer also
rejected a damaged archive without replacing a working SDK.

The first clean rebuild with the current SDK also produced 20 LNK4006
warnings. `HelperFuncs.cpp` uses `INITGUID` with the SDK's headers, defining
every interface ID in the old `GUIDs.cpp` table. Only ten unused format
class IDs were unique to that table. Keep it in the legacy build only.
The isolated build in `qt7z-ids/runs/20261228T1839124760802Z` passed the
archive tests without any duplicate symbols.

Before installing that SDK in the fresh checkout, the test built a
second copy of Qt7z using the fallback adapter and its legacy ID table.
It linked the archive suite to that library and ran it against the current
runtime. All 14 archive cases passed in
`p1k/src/build/fallback/runs/20261228T1846147226240Z`. The fallback and
the main build both produced zero LNK4006 warnings.

### Archive validation

The original UnRAR crashed while scanning a bundled RAR in
`codecs/runs/20261228T1623313697144Z`. Zero-initializing optional output
pointers cured the crash. The next run with a relinked test
(`20261228T1625067450055Z` in the same directory) isolated three more
failures. The archive handle remained open, and querying contents incorrectly
marked invalid RAR and 7z inputs valid. These checks passed on the old libraries
in `20261228T1626124637800Z` and on UnRAR 7.30 in `20261228T1628440480110Z`.
The Windows rename test failed on stock UnRAR in `20261228T1629292790236Z`
and passed after the sharing patch in `20261228T1630087001251Z`. The updated
runtime with the old SDK passed in `20261228T1631018752776Z`.

The clean 26.06 SDK build passed in `archives/runs/20261228T1633089733156Z`
and its package in `package-checks/20261228T1638180882622Z`. The first
comparison (`archives/runs/20261228T1638246930578Z`) stopped before timing
because the new RAR test inputs were absent in the previous record.
They are now recorded under `loader/`, separate from viewer workload
checks. All six pairs in `archives/runs/20261228T1639139369315Z` passed
with unchanged image hashes and shortcuts. Both sides had high host load.

## Rendering and metadata

| Component | Baseline → selection | Decision and verification |
| --- | --- | --- |
| [easyexif](https://github.com/mayanklahiri/easyexif/commit/cd994a3b6009bc3c1f84062e96bd7f5ad16e85f6) | `19d1515` → `cd994a3` | BSD-2-Clause. Both revisions postdate v1.0. The current head fixes shadowed locals. Its separate flash, mode and return fields are recombined by the viewer. The old [single-field patch](https://github.com/juhaase/quickviewer/blob/v1.5.0/easyexif/exif.cpp.patch) no longer applies. Phase 2 applies [signed shutter and exposure parsing](../easyexif/signed-rationals.patch) to a build copy. Retire this patch when the pinned parser passes `cameraFields` unmodified. Check orientation and all three flash fields in addition to the live EXIF dialog. |
| [zimg](https://github.com/sekrit-twc/zimg/releases/tag/release-3.0.6) | 2.5.0 `5e603b6` → 3.0.6 `f819b14` | WTFPL v2. CPU resizing. Build the portable code and dispatch for the target architecture. Match upstream's per-file instruction sets. Keep the existing bicubic coefficients explicitly. |
| [ResizeHalf](https://github.com/chikuzen/ResizeHalf/commit/f1eb302317b2de5f8c1768db989c167c6f785822) | `f1eb302` → same | WTFPL v2. The current upstream tip performs half-size reduction. Compare RGB and alpha samples separately. |
| [SVG Native Viewer](https://github.com/kanryu/svg-native-viewer/commit/3c8ad78f4a2147f70a96bdfe1f6cdd8066285a5a) | `2af8b45` → `3c8ad78` | Apache-2.0. Only README changed on the Qt 6 branch. [Adobe's tree](https://github.com/adobe/svg-native-viewer/tree/a19070fcb784c4f63199e0da492f041baba10a9f/svgnative/src/ports) lacks the Qt painter and XML parser. Keep the port until upstream supports them or a deliberate compatibility decision retires this selectable renderer. The default uses Qt's own image plugin. |
| [Luminor](https://github.com/kanryu/luminor/commit/5873ec37f3e877631ec07a58fe4e4eac200aa213) | v0.2.1 `c2d113b` → `5873ec3` | MIT. The only upstream changes since the release are a Linux Makefile and documentation. Use the same filter generators on the new SDK. |
| [Halide](https://github.com/halide/Halide/releases/tag/v22.1.0) | 2018 binary bundle → 22.1.0 on Windows x64 | MIT and bundled notices. The [verified standalone C++ SDK](https://pypi.org/project/halide-bin/22.1.0/) is pinned in the tool manifest. [Generate both x64 kernels](../scripts/build-luminor.ps1) and the static runtime together. The compiler stays out of the installation. Include its notices with the generated filters. |

### Adjustment compatibility

The prebuilt archives do not establish an exact Halide release. The fallback
trees for Windows x64, Windows x86, Linux x64 and macOS x64 have Git tree IDs
`af06e49a2dba17c4b071fc5a7333cfc9535ddf3c`, `afc8ff860c466c0cdef09e082f9a2ecbde5ca1e7`,
`cce8b816ee934e79675ff2e70f89eedb6504c16c` and `b57dea1c24f70dfd952843ab63291a7fe8b5d507`.
The two Windows runtimes match the [0.2.1 assets](https://github.com/kanryu/luminor/releases/tag/v0.2.1).
The x64 RGBA library differs from that archive and has a local interleaving
change in `c2caf59`. Keep the alternate architectures on matched libraries
and headers until tested natively. The existing macOS target is x64.

Two independent generator builds (`probe-halide-link` and
`test-luminor-20261228T1646446750196Z`) produced identical libraries and
headers. Writing to a relative directory eliminated absolute paths in the
header guards. The old and new filter runs
`archives/runs/20261228T1644336438840Z` and
`render-halide/runs/20261228T1647277402633Z` passed the live controls
and reset test. Contrast and gamma hashes matched. For brightness +20,
`check-filters-20261228T1652359322048Z` found one different value on
the 256-level ramp. Black became 20 instead of 19.

The narrow image regression in `render-halide/runs/20261228T1652171987248Z`
aborted in Halide. Padded rows and color profiles failed too. The old
runtime reproduced these failures in `check-layout-20261228T1654060331343Z`.
The corrected wrapper passed with the old libraries in
`check-layout-20261228T1654524961620Z` and the regenerated ones in
`render-halide/runs/20261228T1655015814525Z`. The filters operate on straight
8-bit samples. Other representations are converted for the adjusted preview
without modifying the original image.

The pre-update EXIF, SVG and resize checks ran in
`render-halide/runs/20261228T1657082961466Z`. The updated libraries passed
`rendering/runs/20261228T1658109808631Z` and the staged viewer passed
`package-checks/20261228T1703308848091Z` with Halide notices included.
All 15 filter output hashes matched the pre-update checks. The six pairs in
`rendering/runs/20261228T1703380133544Z` matched the archive build on
all 18 decoded images and shortcuts. The measurement reader also checks
filter hashes when both drivers provide them. A disposable altered report
verified the difference warning and failure on unstable repetitions.

### SVG selection

Qt provides [both an SVG image plugin and QSvgRenderer](https://doc.qt.io/qt-6/qtsvg-index.html).
QuickViewer uses the plugin by default. Its other options select Qt directly
or the separate Adobe renderer. The dialog saved `qtsvg` while the loader
expected `qsvg`, so Qt's direct option actually selected the Adobe renderer.
Normalize the old spelling when loading a profile. Clear the offscreen canvas
before either direct drawing path so uncovered pixels remain transparent.

The dialog-to-loader test in `rendering/runs/20261228T1707133554316Z` failed
on an SVG with text. All three options passed after the fix in
`rendering/runs/20261228T1711329833938Z` and in the clean
`svg/runs/20261228T1713069940555Z` build. The package check in
`package-checks/20261228T1718388673796Z` and six pairs in `svg/runs/20261228T1718460773520Z`
verified the packaged viewer against the preceding rendering build. All 18 decoded images and
the shortcut map matched.

### Translucent pixels

The old wrapper filtered 16-bit premultiplied color and 8-bit alpha separately.
When the reduced alpha rounded down, converting back to straight RGB could
produce a value above 255. Narrowing wrapped that value to near black. Keep
the original integer scale and saturate the result before storing the byte.

In `check-zalpha-20261228T1724420913270Z` a translucent white gradient produced
571 dark pixels with zimg 2.5.0 and 563 with 3.0.6 across five filters. The
corrected bridge gave a minimum channel of 253 with both versions in
`check-zcandidate-20261228T1726191547651Z`. The viewer test now exercises
every output pixel of the same odd-sized gradient. It reproduced the failure
in `zimg/runs/20261228T1729332420730Z` and passed after the clamp in
`zimg/runs/20261228T1730179375063Z`.

### Resampling compatibility

All 54 Windows x64 translation units in zimg's upstream Makefile matched the
objects in `zim-test`. The compiler generated separate Debug and Release paths.
A clean build using the new defaults in `zimg/runs/20261228T1722313518555Z`
changed three of twelve resize hashes. The [upstream changelog](https://github.com/sekrit-twc/zimg/blob/release-3.0.6/ChangeLog)
explains the bicubic switch to Catmull-Rom. Set B and C to 1/3 for the previous
Mitchell-Netravali filter on both RGB and translucent images.
`check-cubic-20261228T1726533644749Z` reproduces the edge response before the
adjustment. `check-spline-20261228T1728131891100Z` isolates the remaining RGB
Spline16 difference to a green sample rising from 11 to 12 at x = 31.

The larger synthetic comparison in `check-zcandidate-20261228T1726428427543Z`
covered 50 combinations of odd and even sizes, upscaling, downscaling, color,
alpha and kernel. With the corrected bridge on both sides, 48 outputs differed.
The largest difference after premultiplying for display was 10 levels out of
255. Before premultiplication, the maximum difference was 219. Disabling SIMD
in `check-zcandidate-20261228T1727357049088Z` reproduced the differences.
Do not require the two upstream resamplers to produce identical bytes.

The viewer failure in `zimg/runs/20261228T1729332420730Z` included both
bicubic edge checks. The corrected bridge passed
`zimg/runs/20261228T1731098747546Z` and the clean
`zimg-fixed/runs/20261228T1731367510596Z` build. Package verification is in
`package-checks/20261228T1737173430631Z`. The six pairs in
`zimg-fixed/runs/20261228T1737240614179Z` retained both bicubic hashes,
the three adjustment hashes, the 18 decoded images and the shortcut map.
Only the RGB Spline16 check differed in this fixture set.

## Desktop integration

All four [Qt helper submodules](../.gitmodules) are BSD-2-Clause and remain pinned
to their upstream tips. These projects have no newer tagged release.
The [package script](../scripts/package-windows.ps1) copies the corresponding
notices from each submodule. The helper code is linked into the application
or association dialog.

| Component | Pin | Integration check |
| --- | --- | --- |
| [qactionmanager](https://github.com/kanryu/qactionmanager/commit/f44f273c4c93247b3876f057607bfe03e5c34d56) | `f44f273` | Compare the shortcut map between versions. Exercise navigation and retain the next-page shortcuts through a language change. |
| [qfullscreenframe](https://github.com/kanryu/qfullscreenframe/commit/d5e076efb86c11dc8e9eeac12cc2943008f83a98) | `d5e076e` | Enter and leave fullscreen in the viewer test. Check taskbar and multiple monitors on a real desktop before release. |
| [qlanguageselector](https://github.com/kanryu/qlanguageselector/commit/18dead921794e4769961cae111163f766c27c47f) | `18dead9` | Load English and Spanish catalogs through the real menu. Verify the File menu in both languages and restore the initial selection. |
| [qnamedpipe](https://github.com/kanryu/qnamedpipe/commit/ce437d300af2c1f4954e63d1cee935cca43a4be5) | `ce437d3` | Open a Unicode filename through a second process. Check exit status, title and painted page. Phase 2 moved the Windows listener to [Qt local sockets](../QuickViewer/src/main.cpp). The original helper remains in the unverified non-Windows path. |

The file association, window activation, Recycle Bin and MAPI helpers
use Windows SDK APIs. Check the [dialog](../AssociateFilesWithQuickViewer/fileassocdialog.cpp)
without calling its elevated registration routines. The dialog tests include
the command and icon paths and whether the four optional extensions are
offered. Under `zimg-fixed/runs/`, both plugins passed in
`20261228T1750526837926Z`, JXL alone in `20261228T1751447667717Z`, HEIF alone
in `20261228T1752060753496Z` and neither in `20261228T1752277463949Z`. The latter
three used separate runtime copies excluding the respective plugins and DLLs.
The earlier [codec checks](#image-plugins) cover the corresponding builds.
Phase 2 checked removal of the viewer’s ProgIDs and capability entries on
deselection with file-backed settings. See [the Windows review](phase2.md).
Windows defaults, alternate credentials and Explorer behavior need a disposable
host. No real file registrations were changed.

Both checked-in and package-generated translations passed in
`zimg-fixed/runs/20261228T1740571555649Z` and
`zimg-fixed/runs/20261228T1741564092602Z`. The Windows viewer embeds
[qt-win.conf](../QuickViewer/qt-win.conf). A standalone Qt probe may use
the SDK's translation directory instead.

The first combined test in `zimg-fixed/runs/20261228T1742518089839Z`
delivered the file, but the catalog worker drain timed out. The listener
occupies a global thread for its lifetime. Give the handoff check a separate
process and profile, leaving the catalog and timing checks unchanged.

### Invalid file next to a forwarded image

The separate file handoff trial closes its main window as soon as the
forwarded page has painted. In `zimg-fixed/runs/20261228T1744259299365Z`,
`20261228T1745293332245Z` and `20261228T1745550674786Z`, the process
continued for about 4.6 seconds after the window closed. A probe of the
named pipe alone in `check-pipe-20261228T1746525034538Z` did not show
this delay. The viewer had queued the adjacent truncated JPEG for prefetch.

The direct regression in `zimg-fixed/runs/20261228T1748253705962Z` recorded
100 failed reads and 4,615 ms spent on one immutable buffer. Stop after the
first failed decode. In `zimg-fixed/runs/20261228T1749084983395Z` the same
test took under 1 ms and the handoff process exited 66 ms after close.
The timeout assertion is deliberately generous to allow normal scheduling
variation. It detects the previous forced sleep of at least 3.96 seconds.
The staged runtime check in `zimg-fixed/runs/20261228T1749390679666Z`
exited 60 ms after close.

### Folder change during an image open

The first page of a new folder could use the previous folder's rotation
table. In `desktop/runs/20261228T1753060058967Z` a handoff check failed
after switching from one page to twenty pages. The 16th launch in
`20261228T1759531218048Z` captured a rotated, displaced image. The test
that checks the order of the volume and paint signals failed immediately
in `20261228T1803006991307Z`.

Build the new volume in a worker using the view size captured on the UI
thread. Adopt only the latest request on the UI thread, announce its folder
before painting and guard rotation lookups. The first 30 consecutive
routing trials passed in `20261228T1809156598014Z`. The viewer test also
covers a pending file open followed immediately by a cached selection.

The clean build in `desktop-fixed/runs/20261228T1813559721576Z` passed
with both plugins. The [package check](verification.md#packaged-runtime)
in `package-checks/20261228T1819088782865Z` verified 119 files and
four native launches. The helper notices matched the pinned sources. The
six pairs in `desktop-fixed/runs/20261228T1819159529126Z` retained all
18 decode hashes, 12 resize and three adjustment results and the shortcut
map against the preceding zimg build. All 100 isolated handoffs from the staged
runtime passed in `desktop-fixed/runs/20261228T1820512119881Z`.

### Legacy Windows deployment

The [1.5.0 qmake install target](https://github.com/juhaase/quickviewer/blob/v1.5.0/QuickViewer/QuickViewer.pro) also refers to
external projects. These are absent from this checkout and the package.
They have no local version, digest or license file to verify.

- The sibling `qrawspeed` directory supplied `qrawspeed0`, `qapng`, `qjp2`,
  `qdds` and `qjpegxr`. There is no pinned origin for these binaries.
  Do not assume that extensions in the legacy icon list have working readers.
  Require a verifiable source, license and decode fixtures before adding them.
- The old HEIF opt-out installed an unrelated `qavif6` from a sibling
  directory if present. That fallback has been removed. The release build
  uses libheif for AVIF and rejects duplicate handlers.
- The [translation generator](../QuickViewer/translations/maketransconf.qbs)
  uses Qt Creator's copy of [Qbs](https://github.com/qbs/qbs/tree/9fc17f67080944afa7349ef10566a75b9a0b5eff)
  (3.4.1 candidate, LGPL and GPL with exceptions). The tested packaging
  path uses `lrelease` and the checked-in language index. Check Qbs against
  the language selector's generator if that index needs regeneration.

### Other deployment hosts

The Unix packaging commands in [the CMake install rules](../cmake/Install.cmake)
look for system tools and do not pin releases. The latest published builds
of [linuxdeployqt](https://github.com/probonopd/linuxdeployqt/releases)
(`5af5737e72046234daa1c855f1f4397da9979a75`, GPLv3 and LGPLv3 notices)
and [appimagetool](https://github.com/AppImage/appimagetool/releases)
(`11d54c9acc7f246df1398050a4b880314ac76862`, MIT with per-file exceptions)
are continuous snapshots. Reviewed both source revisions. Test and pin
compatible AppImage tooling on a native Linux builder before distributing
a bundle. macOS uses the [macdeployqt tool](https://doc.qt.io/qt-6/macos-deployment.html)
from the selected Qt kit. Verify it and the matching macOS SDK on that host.
None of these tools is installed or bundled by the Windows scripts.

## Optional source trees

Four of the fourteen [submodules](../.gitmodules) were uninitialized at the
start. All four have updated pins. The [file loader](../fileloader/CMakeLists.txt)
now uses zlib's Deflate64 sources and `zutil.c`. The [CMake project](../CMakeLists.txt)
does not build the standalone zlib or QuaZip targets. Their earlier build
probes below refer to the qmake wrappers retained in the 1.5.0 tag.

| Source | Old → selected | Use and disposition |
| --- | --- | --- |
| [Exiv2 v0.28.9](https://github.com/Exiv2/exiv2/tree/b0859fc61fea5dedfc898aece6b15893ddf4314e) | `fa449a4` → `b0859fc` | GPL-2.0-or-later. No build reference. The viewer reads metadata through easyexif and the image plugins. |
| [Expat 2.11.0](https://github.com/libexpat/libexpat/tree/bbdb35e85b68284cb20ad8876c56e9b80175babb) | `56b64ca` → `bbdb35e` | MIT. XML parser with no active build reference. Keep both of these source-only pins out of the package. |
| [zlib 1.4](https://github.com/madler/zlib/tree/99623ef7097352da7993ba614161fd6a311e046e) | 1.2.11 `cacf7f1` → `99623ef` | zlib license. Build the [1.5.0 standalone library](https://github.com/juhaase/quickviewer/blob/v1.5.0/zlib/zlib.pro) from the 15 portable C units. The old assembler files are gone. |
| [QuaZip v1.7.2](https://github.com/stachenov/quazip/tree/3108956647d02547615d4b9aca71b0c517f6dda1) | [fork](https://github.com/kanryu/quazip/commit/6cc7516f65f20e59739c629fe95a0eac7953260e) → `3108956` | LGPL-2.1 with the static linking exception, MiniZip under zlib terms. The [1.5.0 qmake target](https://github.com/juhaase/quickviewer/blob/v1.5.0/quazip/quazip.pro) uses native Qt 6 conversion. Upstream now handles the UTF-8 ZIP flag that motivated the fork. |

The Release probe `check-optional-20261228T1824391388125Z` built both
standalone libraries and compiled the disabled loader translation unit.
With Latin-1 forced as the fallback encoding, the test opened
[deflate-utf8.zip](../qvtest/data/deflate-utf8.zip), located
`サンプルフォルダ/test.bmp`, decoded 600×600 pixels from 1,080,054 bytes
and checked the status on close. The Phase 1 archive tests exercised Qt7z.

A clean clone at `9f7bba6` fetched all 14 pinned commits from the listed
upstreams and built the SDKs from a fresh extraction of verified archives.
Under `p1/src/build/`, see `rel/runs/20261228T1828441006124Z` and
`package-checks/20261228T1834352930687Z`. The six pairs against the
previous desktop build in `rel/runs/20261228T1834446075075Z` and
the six against phase 0 in `rel/runs/20261228T1836242057967Z`
matched all 18 decode hashes and the default shortcut map. After verifying
the upstreams, the four empty source directories in the development
checkout were initialized at the same revisions.

Four additional source pins belong to upstream build options. The
[Qt renderer project](../cmake/Rendering.cmake) uses its own
Qt painter and XML parser. It does not initialize or link
[Boost headers](https://github.com/dirkschulze/boost_variant_property_tree/tree/da1b7bdfc3c50a127b7388e0d2271a359718739d)
(Boost Software License 1.0), [cpp-base64](https://github.com/ReneNyffenegger/cpp-base64/tree/6420804f7ba10e8c3049c6e3b59ec88c88d808a6)
(zlib-style terms) or [Stylesheet](https://github.com/adobe/stylesheet/tree/98e92bd6c675a2c4dd78833875c7fb1e70aad4a1)
(GPL and LGPL notices). [GoogleTest](https://github.com/google/googletest/tree/703bd9caab50b139428cea1aaff9974ebee5742e)
(BSD-3-Clause) is for zimg's own tests. The clean checkouts used none
of these four. Revisit their pins with the owning projects if enabling
those options.

### Separate maintenance tools

The [database recreation batch file](../QuickViewer/database/recreatedb.bat)
uses an unpinned `sqlite3` shell. The build ships the existing empty database
and Qt's SQLite driver. The [3.55.0 shell](https://www.sqlite.org/download.html)
is a public-domain candidate for a future schema rebuild. The batch file deletes
its target first. Only test it on a copy when regenerating that database.

The [legacy site](jekyll-theme-merlot.gemspec) has a separate Ruby build.
Neither CMake nor the installer invokes it. No Ruby lockfile, browser asset
checksums or deployment environment are supplied. Leave this site out of
the viewer build and verify it independently before publishing it.

- The customized Merlot 0.0.3 theme (CC0) requests Jekyll `~> 3.3` (MIT).
  The old Travis recipe uses Ruby 2.2 and unpinned Bundler. Compare with
  [GitHub Pages](https://pages.github.com/versions/) (Merlot 0.2.0, Jekyll
  3.10.0, Ruby 3.3.4) for a hosted build. [Jekyll 4.4.1](https://rubygems.org/gems/jekyll)
  falls outside the declared range.
- Both HTML entry points use jQuery 1.7.1, a custom Modernizr 2.5.2
  (MIT/BSD, Git blob `434b0af`) and a bundled Headsmart plugin (no separate
  pin or license in the file, blob `16da97a`). [jQuery 4.1.0](https://jquery.com/download/)
  and [Modernizr 3.13.1](https://github.com/Modernizr/Modernizr/releases/tag/v3.13.1)
  are MIT-licensed upgrade candidates. Verify the Headsmart dependency,
  custom feature detection and version-check page in that project before
  adopting a different major version.

## Combined Windows checks

Both clean clones used the same previously downloaded archives. Each
installation verified them before extraction. Both builds used fresh build
directories, SDKs and profiles. Only the download cache, verified samples and benchmark
inputs were reused. The second clone built `4a0129e` with
all 14 submodules initialized. Paths in the table are under `p1k/src/build/`.

| Check | Evidence | Result |
| --- | --- | --- |
| Release x64 | `rel/runs/20261228T1842466806781Z` | Archive 14, JPEG XL 10, HEIF 12, viewer 27 and handoff 4 passed. Counts include Qt Test setup and cleanup. |
| Debug x64 | `dbg/runs/20261228T1852304097500Z` | All three component suites, two complete viewer sessions and the file handoff passed with the local Debug CRT. |
| Release without optional codecs | `min/runs/20261228T1857157991498Z` | Archive 14, two viewer sessions of 27 and handoff 4 passed. JPEG XL and HEIF suites were skipped by configuration. |
| Installer payload | `package-checks/20261228T1848170820256Z` | All 119 files matched. Four native launches passed with developer paths removed. |
| Previous batch | `rel/runs/20261228T1848263634885Z` | Six pairs with the preceding clean build. All decode, resize and adjustment checks matched. |
| Corrected baseline | `rel/runs/20261228T1850126300243Z` | Six pairs with phase 0. No shortcut or decode changes. Host CPU medians were 92% for the baseline and 88% for the candidate. |
| Extended browsing | `rel/runs/20261228T1851490053817Z` | Two 3,800-turn sessions passed. Each sampled 309 handles throughout navigation. Browsing working sets stayed between 89.96 and 90.29 MiB. |

The five isolated installer checks under `build/setup-p1k-*` repeated the
[baseline scenarios](baseline.md#installer-checks) with this stage. They
covered default scope, silent selection, upgrade of the extracted 1.3.0
payload, keep, import, reset, locked-file rollback, the two-process
handoff without elevation and uninstall. The four synthetic backup files
matched after restoring them to a copy. The three test registrations and
shortcuts were absent after uninstall. The [real-machine checks](../plans/modernization.md#6-validate-and-prepare-a-release)
remain open. Neither a clean clone nor a restricted PATH removes Windows
components already installed on this host.

### Lower-load comparison

With HandBrake paused, the [paired test](verification.md#measurement-protocol)
ran on the Balanced power plan. The two Release builds used the same
fixtures, including the [local lossless pairs](baseline.md#workload).
Each process started with a fresh profile. Launch order alternated.
The first pair is excluded. Read the other ten pairs from
`p1k/src/build/rel/runs/20261228T1901461039203Z` with
[measure-viewer.ps1](../scripts/measure-viewer.ps1). The reference is
the corrected `baseline-fixed/runs/20261228T1531122179894Z`. Median
host CPU before each launch was 8.5% (range 7–17%) for the reference and
10.5% (3–14%) for the updated build.

| Workload | Samples per build | Phase 0 median / p95 | Phase 1 median / p95 |
| --- | ---: | ---: | ---: |
| Startup (ms) | 10 | 152.315 / 157.949 | 147.51 / 155.976 |
| Open to first page (ms) | 10 | 13.891 / 22.255 | 6.031 / 6.639 |
| Forward (ms) | 1900 | 0.618 / 0.801 | 0.712 / 0.902 |
| Reverse (ms) | 1900 | 0.612 / 0.753 | 0.707 / 0.87 |
| Slider jump (ms) | 60 | 0.596 / 0.743 | 0.688 / 0.784 |
| Legends JPEG XL decode (ms) | 30 | 76.988 / 82.473 | 76.257 / 82.366 |
| Legends PNG decode (ms) | 30 | 160.141 / 173.995 | 157.736 / 169.296 |
| Catalog covers/s | 10 | 382.552 / 394.927 | 407.988 / 428.438 |
| First cover (ms) | 10 | 0.936 / 1.305 | 0.888 / 57.526 |
| Peak working set (MiB) | 10 | 296.461 / 297.715 | 299.398 / 300.496 |

Opening a volume reached the expected first page sooner in every measured
pair. Median forward and reverse turn times rose in all ten pairs. The difference
in forward medians ranged from 0.057 to 0.115 ms.
Individual turns ranged from 0.468 to 1.49 ms on the baseline and 0.565 to
1.738 ms on the updated build. In one run the first cover took 57.526 ms
and throughput fell to 140.7 covers/s. With ten runs the p95 for a
single observation per run is the maximum. The small differences in
decode times are within the observed variation.

**Phase 2 clarification.** The historical “First cover” row above measured
the first progress text. It could be emitted for the parent directory
before a cover was ready. The [updated measurement procedure](verification.md#measurement-protocol)
reports it separately from the first decoded thumbnail.

The [Qt-only comparison](#qt-validation) used one executable with the
original kit and the new kit. See
`qt6121/runs/20261228T1903372404064Z-same-driver-quiet`. After the first
pair, pre-launch host CPU ranged from 14% to 42% on the original kit and
21% to 29% on the new kit. Compare the two kits within that run.

| Workload | Samples per build | Qt 6.9.0 median / p95 | Qt 6.12.1 median / p95 |
| --- | ---: | ---: | ---: |
| Open to first page (ms) | 6 | 21.524 / 27.902 | 8.208 / 9.29 |
| Forward (ms) | 1140 | 0.707 / 0.887 | 0.84 / 1.036 |
| Reverse (ms) | 1140 | 0.702 / 0.836 | 0.832 / 1.008 |
| Slider jump (ms) | 36 | 0.704 / 0.842 | 0.824 / 0.981 |

The change of Qt kit reproduced the increase in median turn time and
the decrease in open time in all six measured pairs. Both comparisons
had 100% of requested pages ready, zero intermediate frames during the
turns, identical default shortcuts and matching decoded pixels for all
18 inputs. These are offscreen widget measurements. Check the cost of
painting on the native Windows platform in phase 4 before drawing
conclusions about visible latency.

## Building the codecs from source

The original binary comparison uses the [phase 1 package](#combined-windows-checks).
All checks use the same test images as the [paired comparison](#lower-load-comparison).

### JPEG XL

The first trial replaced only the five JPEG XL and Brotli runtime DLLs
in a copy of the package (`p1k/src/build/rel/runs/20261228T1922515360707Z`).
All 18 decoded images matched. CPU usage reached 100% in both groups.
Across 15 repeat decodes the respective medians were 154.5 and 156.7 ms.
That spread does not establish a performance change.

The [CMake settings](../qjxl/libjxl.cmake) retain runtime CPU dispatch
and use skcms for color conversion. The MSVC linker flag `/Brepro` made
all five shipped DLLs identical by SHA-256 across two build directories.
See `codec-checks/20261228T1927166590389Z` and
`codec-checks/20261228T1927252310725Z`. The Release build at `fc569a0`
passed the component suites, two viewer sessions and file handoff in
`source-jxl/runs/20261228T1928591065103Z`. All 113 staged files and all
four native launches passed in `package-checks/20261228T1934343396382Z`.

### HEIC, HEIF and AVIF

The three-DLL trial in `p1k/src/build/rel/runs/20261228T1934045648795Z`
matched all 18 decoded images over six alternating pairs. With host CPU
at 82–94% before the repeat launches, the HEIC, HEIF and AVIF medians
were close. There were only five repeat decodes per format.

The trial built libde265, dav1d and libheif from their release sources.
All three runtime DLLs in `codec-checks/20261228T1938410349734Z` matched
the trial by SHA-256. Together they occupy 3.52 MiB, down from 13.31 MiB
for the five DLLs in the former Windows package. The build retains
libde265's platform-specific SIMD defaults and dav1d's x86 assembly.
Upstream emits a warning about symbol visibility on MSVC and a C4805
warning about comparing the color range flag with a byte in libheif.

In `codec-checks/20261228T1941330354222Z`, CMake rejected configurations
missing either decoder. The Windows scripts diagnosed an uninitialized
libjxl tree and rejected a corrupt libde265 download while retaining the
existing SDK.

The combined Release build at `1db5a75` passed the component suites, two
viewer sessions and file handoff in `source-heif/runs/20261228T1940362117332Z`.
The extracted package in `package-checks/20261228T1945522016161Z` matched
all 109 files and passed four native launches with developer paths removed.

### Standard build checks

Before the change, qmake silently omitted missing SDKs and ignored requests
to exclude installed SDKs (`codec-checks/20261228T1941100770739Z`).
Afterwards, qmake rejected a missing SDK, `brotlidec.dll` or `dav1d.dll`
(`codec-checks/20261228T1946420394645Z`). Both SDK paths also worked with
spaces (`codec-checks/20261228T1956240409441Z`).

Separate Release builds at `b7c91fd` exercised both opt-outs together
(`std-min/runs/20261228T1948052903317Z`), JPEG XL alone
(`std-jxl/runs/20261228T1948102533314Z`) and HEIF alone
(`std-heif/runs/20261228T1951244252684Z`). Each passed the archive tests
and its enabled codec suites. The minimal viewer also passed navigation
and file handoff. Windows qmake generated the expected deployment rules
for all four selections on each of Linux AppImage and macOS
(`codec-checks/20261228T1955552931702Z`). Native builds on those two
platforms remain unverified.

A fresh local clone fetched all 16 top-level submodules and the three
needed libjxl dependencies from upstream (`codec-checks/20261228T1948264919329Z`).
Comparing separate checkouts exposed absolute source paths in JPEG XL
diagnostics. With MSVC `/d1trimfile`, all 33 JPEG XL and 35 HEIF SDK
files matched by SHA-256 across the two checkouts. Compare
`codec-checks/20261228T1955423274908Z` and `codec-checks/20261228T1938410349734Z`
with `cv/src/build/codec-checks/20261228T1957115094303Z` and
`cv/src/build/codec-checks/20261228T1952133979152Z`, respectively.

At `7c07f5d`, Debug (`std-debug/runs/20261228T1956584392930Z`) and fresh
Release (`cv/src/build/release/runs/20261228T1958130328849Z`) passed all
component tests, two viewer sessions and file handoff. The fresh package
matched all 109 files and opened HEIC, AVIF, JPEG XL and BMP without
developer paths (`cv/src/build/package-checks/20261228T2002591514908Z`).

### Codec comparison

The [paired viewer test](verification.md#measurement-protocol) in
`cv/src/build/release/runs/20261228T2003071789790Z` compared the phase 1
package to the fresh Release package with HandBrake paused. Both used
Qt 6.12.1, the Balanced power plan, identical inputs and ten navigation
cycles. The viewer launched 11 times per build in alternating order.
All 18 decoded images, rendered checkpoints and shortcut lists matched.

The table excludes the first pair. It reports decode time for the three
[Legends pairs](baseline.md#workload) and one sample of each HEIF type.
Median host CPU usage before launch was 31% for both groups.

| Workload | Samples per build | Prebuilt median / p95 | Source median / p95 |
| --- | ---: | ---: | ---: |
| JPEG XL (ms) | 30 | 88.867 / 95.274 | 92.227 / 97.357 |
| HEIC (ms) | 10 | 17.52 / 18.136 | 17.717 / 20.116 |
| 12-bit HEIF (ms) | 10 | 2.336 / 2.583 | 2.374 / 2.958 |
| AVIF (ms) | 10 | 4.154 / 4.383 | 3.917 / 4.227 |
| PNG control (ms) | 30 | 167.59 / 179.908 | 167.893 / 179.404 |

JPEG XL took longer on two of the three images in all ten pairs. The
third image had mixed results. HEIC and HEIF medians rose slightly and
AVIF's fell. With ten samples per HEIF type the p95 is the slowest
observation. These measurements describe this workload only.

A separate MSVC link-time optimization trial
(`codec-checks/20261228T2007116916078Z`) swapped only the JPEG XL and
Brotli DLLs. In `cv/src/build/release/runs/20261228T2008545741388Z` the
median across 30 repeat decodes went from 100.714 to 102.151 ms. Host CPU usage
was 94–100%. Paired timings varied in both directions for every image.
Keep the standard Release settings until a repeatable gain is demonstrated.
