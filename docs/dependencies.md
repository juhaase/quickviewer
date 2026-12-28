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
