# Windows source and notice audit

The local Windows x64 build uses the project's [GPLv3](../LICENSE).
This audit describes the materials assembled for review. The [release record](archive-release-review.md)
covers the 1.5.0 rebuild and withdrawal of the earlier installers.

## Produce and check the matching source

Use the same committed checkout, [submodules](../.gitmodules) and
[Windows tools](../scripts/windows-tools.json) as the full Release build.
Run these commands from the repository root in PowerShell 7.4 or newer.

```powershell
& ./scripts/export-source.ps1
```

The [exporter](../scripts/export-source.ps1) reads committed Git objects.
Working changes are excluded. It writes the ZIP, a SHA-256 sidecar and
the staging tree under a new `build/source-<UTC>` folder. `source.json`
contains the commit, submodule pins, file digests and omitted prebuilt
filters. The current Windows build regenerates those filters from the
included Luminor source. The export includes all top-level submodules
and the Brotli, Highway and skcms revisions used by libjxl. It omits
unused nested test suites, optional renderers and disabled codec backends.

For an independent check, copy just the ZIP and sidecar to an empty
directory with a short Windows path. Run the following in that directory.

```powershell
$zip = Get-Item QuickViewer-*-source.zip
if (@($zip).Count -ne 1) { throw 'Select exactly one source archive' }
$digest = (Get-Content "$($zip.FullName).sha256" -Raw -Encoding utf8).Split(' ')[0]
if ((Get-FileHash $zip.FullName).Hash -ne $digest) { throw 'ZIP checksum mismatch' }
[IO.Compression.ZipFile]::ExtractToDirectory($zip.FullName, $zip.DirectoryName)
Set-Location -LiteralPath $zip.BaseName
. ./scripts/source-state.ps1
$state = Read-SourceState $PWD.Path
if ($state.changes.Count) { throw 'Source file mismatch' }
$state.revision
```

Use [the build guide](../HowToBuild.md#set-up-the-windows-x64-toolchain)
for prerequisites, including Git for applying the easyexif patch, the
Windows compiler, SDK and Qt tools. Skip the clone and submodule steps.
Installer prerequisites and some test-only samples require network access
on first use. A matching existing `build/tools` tree can be reused. Start
with no `build/deps`, shadow build or installed viewer in the source tree.

```powershell
& ./scripts/install-windows-tools.ps1
. ./scripts/enter-windows.ps1
& ./scripts/install-libarchive.ps1
& ./scripts/build-luminor.ps1
& ./scripts/install-libjxl.ps1
& ./scripts/install-libheif.ps1 -WithTestImages
& ./scripts/test-windows.ps1 -BuildDir build/release -Build -ViewerRuns 1
& ./scripts/package-windows.ps1 -BuildDir build/release
$stage = Get-Item build/release/package-*/QuickViewer
$setup = Get-Item build/release/dist/*-setup.exe
& ./scripts/test-package-windows.ps1 -Stage $stage.FullName -Installer $setup.FullName
```

Inspect the [run receipts](verification.md) for the actual source revision
and changes. The test runner checks the exported files even when the
ZIP is unpacked inside another Git repository. The exporter includes
dependency sources under `build/downloads`. Generated outputs, Windows
tool binaries, private workloads, application profiles, local logs and
the old installers are outside the export.

## Materials checked

| Component | Source and package record |
| --- | --- |
| Viewer, helper and installer | Project sources, UI forms, SQL, translations, resources, [installer](../QuickViewer/Install.nsi), NSIS include, scripts and tests. The installed root contains the project license and README. |
| Qt 6 | Dynamic libraries and plugins. The package carries the matching Qt Base, SVG, Image Formats and Translations binary SPDX files, plus license texts and bundled library notices. [Source inputs](../scripts/distribution-sources.json) include [the Qt release archives](https://download.qt.io/official_releases/qt/6.12/6.12.1/submodules/) and Qt Tools. Review [Qt's open source guidance](https://www.qt.io/development/open-source-lgpl-obligations) when selecting kits and modules. |
| Assets | Both [FlowLayout](../QuickViewer/src/widgets/flowlayout.cpp) files carry the Qt BSD example header. The [dark stylesheet](../QuickViewer/themes/Dark.qss) credits Philippe Groarke under GPLv2 or later. Their notices and [translation credits](../QuickViewer/translations/Contribution.md) ship in `licenses`. The Greek Qt catalog is rebuilt from the credited source. The other Qt catalogs come from the kit. |
| Render and utility code | The source includes four BSD 2-clause Qt helpers. The Windows target uses Qt local sockets for single-instance launches. The qnamedpipe notice remains with those for the other three helpers for upgrades and the non-Windows sources. The package carries the easyexif notice, the ResizeHalf and zimg COPYING files, Luminor MIT license, [Halide](https://github.com/halide/Halide/releases/tag/v22.1.0) generator runtime license and SVG Native Viewer Apache 2.0 terms. The [signed EXIF patch](../easyexif/signed-rationals.patch) applies to a build copy. The Windows build uses the Qt SVG Native backend. |
| Image and archive codecs | See the [dependency inventory](dependencies.md) and [reader audit](archive-reader.md). The source includes the enabled upstream code, the [decoder](../scripts/heif-sources.json) and [archive](../scripts/archive-sources.json) tarballs, the SDK scripts and CMake options. The package includes the corresponding license files under `licenses/libheif`, `licenses/libjxl` and `licenses/archive`, including JPEG XL's author list and patent grant. |
| Packaging | The [NSIS license](https://nsis.sourceforge.io/License) covers the compiler's installer components, including the separate LZMA terms. The source tarball matches the version used to create setup. The compiler, SDK, Microsoft CRT and build-only 7-Zip utility are distinct from the viewer's archive reader. The CRT is taken from the selected redistributable directory. |

## Owner checks before offering a download

- Check artwork provenance against the upstream history. The icon sets,
  theme SVGs and shader resources are in the source tree. A full-history Git check including merge commits traced the
  99 files in the two icon directories, themes and shaders to additions
  by kanryu6, kanryu and Rurigk. This identifies the contributors who
  added those files. Individual copyright and license statements are
  missing for parts of the older artwork. Confirm permissions or replace
  unresolved assets. Review the
  Microsoft redistribution terms for the actual kit used for publication.
- Build from a clean revision, verify that the source manifest and release
  receipt identify that same revision, check the installed files and run
  [the remaining installer scenarios](verification.md#packaged-runtime).
  Retain the ZIP and hashes with the installer and its build records.
- At an authorized release provide equivalent access to the matching
  source at no additional charge alongside the binary. Verify the public
  link, download, hash, extraction and rebuild. See [GPLv3 section 6](https://opensource.org/license/gpl-3-0)
  and the [earlier release review](archive-release-review.md) for the
  separate withdrawal, source access and follow-up decisions.
