# How to build

Build QuickViewer with CMake 3.24 or newer, the single-configuration
Ninja generator, Git, a C++20 or newer compiler and Qt 6. The verified platform is
Windows x64 with the [pinned kit](scripts/windows-tools.json).
The build selects the newest mode CMake and the compiler advertise up
to C++26 (`/std:c++latest` on the pinned MSVC kit). The vendored
rendering libraries stay on C++17.
Use a separate build directory per configuration and codec selection.

## 1. Setup

### Set up the source

For [1.6.0](https://github.com/juhaase/quickviewer/releases/tag/v1.6.0),
choose the attached QuickViewer source ZIP. GitHub’s automatic archives omit
the pinned submodules and dependency sources.

If you have the matching [Windows source ZIP](docs/distribution.md), verify
and extract it first. It already contains the pinned submodules. For a Git
checkout use the commands below.

```shell
git clone https://github.com/juhaase/quickviewer
cd quickviewer
git submodule update --init
git -C qjxl/libjxl submodule update --init --depth 1 -- third_party/brotli third_party/highway third_party/skcms
```

For an existing checkout that initialized the old QuaZip fork, run
`git submodule sync -- quazip/quazip` before updating submodules.
This switches the registered URL to the maintained upstream. The
[optional sources](docs/dependencies.md#optional-source-trees) are
outside the viewer build.

Keep Git on PATH during compilation. The [easyexif build rule](cmake/Rendering.cmake)
applies a [signed EXIF field patch](easyexif/signed-rationals.patch) to a
copy in the build directory. The submodule stays at its pinned revision.

### Set up the Windows x64 toolchain

The pinned build uses MSVC 2026, the Windows 11 SDK, Qt 6, NSIS, CMake and Ninja.
Use PowerShell 7.4 or newer, 7-Zip and Windows tar. The AV1 build uses
NASM and Meson. Have [uv](https://docs.astral.sh/uv/) and Python 3.10 or
newer available for the local Meson environment. The Windows build was
tested with Python 3.12. Review the
[tool versions and license links](docs/dependencies.md) before installing.
From the repository root, run the installer once, then enter the environment
in each new PowerShell session.

```powershell
& ./scripts/install-windows-tools.ps1
& ./scripts/enter-windows.ps1
Get-Command cl.exe, rc.exe, qtpaths.exe, makensis.exe, cmake.exe, ninja.exe, meson.exe, nasm.exe
qtpaths.exe --query QT_VERSION
```

The [kit manifest](scripts/windows-tools.json) pins the archives by SHA-256.
These scripts keep versioned kits under `build/tools` and change only the
current process environment. Even a Qt-only install extracts the matching
MSVC release runtime beside qtpaths so the tools find it before searching
system directories. The installer keeps existing kits. Move a versioned
directory aside to reinstall it from a fresh extraction. Use a
separate shadow build after changing the compiler, SDK or Qt.

Alternatively, in a configured MSVC 2022 or 2026 x64 developer prompt
use a matching [Qt SDK](https://www.qt.io/download-open-source/) with Base
(qtpaths, Qt Test, SQLite and windeployqt), SVG, Image Formats, Tools and
Translations. To get just the pinned Qt kit, run
`./scripts/install-windows-tools.ps1 -Component qt` and prepend
`build\tools\qt-6.12.1\bin` to PATH. Keep tools and DLLs from the same kit.


### Image adjustment filters

After checkout, enter the x64 compiler environment and run the following
from the repository root before configuring.

```powershell
& ./scripts/build-luminor.ps1
```

The [tool installer](scripts/install-windows-tools.ps1) includes the Halide
C++ SDK. Use `-Component halide` to add it to an existing kit. The build
generates the Luminor filters, a shared static runtime and matching headers
under `build/deps/luminor`. Use a new shadow directory when switching SDKs.
The generators target baseline x64 and stay on the build machine.

Windows builds use the regenerated x64 filters. Use `-DQV_WITH_LUMINOR=OFF`
to omit the adjustments. The Linux and macOS paths use the existing x64
objects. Keep their headers and runtime together.

### Archive readers

Enter the x64 MSVC environment and initialize the zlib submodule. Run the
following before configuring, including for builds without optional image codecs.

```powershell
& ./scripts/install-libarchive.ps1
```

This builds the [archive SDK](docs/archive-reader.md) from verified sources.
Use a new shadow directory when changing readers. The application loads
`archive.dll` and `unarr.dll`. The independent 7-Zip command-line tool
is used only for build setup and installer inspection.
On Unix install the development packages for libarchive and libunarr
with pkg-config metadata. Native Linux and macOS builds remain unverified.

### Image codecs

A normal build requires both [JPEG XL](#jpeg-xl) and
[HEIC, HEIF and AVIF](#heic-heif-and-avif). Prepare the SDKs before
configuring [QuickViewer](CMakeLists.txt). On Windows, run both scripts below in
the x64 compiler environment. Rebuild them after changing source pins or
compilers. Prebuilt SDK directories from older checkouts may be incomplete.

For a deliberately limited build, add `-DQV_WITH_JXL=OFF` or
`-DQV_WITH_HEIF=OFF` to the CMake command. Pass both to exclude both
readers. Use a fresh shadow directory so old plugins cannot survive a change.
The Windows release installer always requires both readers.

The Linux AppImage stages these plugins in `usr/plugins/imageformats`.
The macOS bundle uses `Contents/PlugIns/imageformats`, relative to the
[Qt bundle prefix](https://doc.qt.io/qt-6/qt-conf.html). The deployment
commands pass each plugin to
[linuxdeployqt](https://github.com/probonopd/linuxdeployqt) or
[macdeployqt](https://doc.qt.io/qt-6/macos-deployment.html)
so its shared library dependencies can be found. Verify the bundled
readers and their dependencies on each target before distribution. For
a non-portable Linux install, Qt can find the plugins in `imageformats`
beside the executable.

### JPEG XL

The `qjxl` plugin reads still and animated `.jxl` files through Qt's
image reader. It accepts both bare codestreams and JPEG XL containers. The
viewer displays 8-bit sRGB with alpha, including when the source has higher
bit depth. The plugin does not encode files.

For **Windows x64**, use the [Qt and MSVC kit](#set-up-the-windows-x64-toolchain).
Before running CMake, run this once from the repository root in PowerShell.

```powershell
& .\scripts\install-libjxl.ps1
```

Use `./scripts/install-windows-tools.ps1 -Component cmake,ninja` and re-enter
the environment when updating an older kit. The script builds the pinned
[libjxl submodule](qjxl/libjxl) and its three dependencies from source.
The two codec scripts use fresh directories, keeping the previous SDK under
`build/deps/` when replacing it. The [JPEG XL](qjxl/runtime.txt) and
[HEIF](qheif/runtime.txt) DLL lists drive both CMake and packaging.

Rerun CMake after installing the SDK. The normal build
puts `qjxl.dll` in `bin/imageformats`, the
codec DLLs alongside `QuickViewer.exe`, and the notices in `bin/licenses/libjxl`.
Keep those files together when copying the viewer to another machine. The
viewer needs no system installation of libjxl or command-line decoder.

On Linux and macOS, use the system `libjxl` and `libjxl_cms` development
packages or build the pinned sources with the same [CMake options](qjxl/libjxl.cmake).
For a local prefix, keep `PKG_CONFIG_PATH` set while running CMake and make the
installed libraries available to the system loader when running the viewer.

```sh
cmake -S qjxl/libjxl -B build/jxl -G Ninja -C qjxl/libjxl.cmake \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_INSTALL_PREFIX="$PWD/build/codecs"
cmake --build build/jxl --target install
export PKG_CONFIG_PATH="$PWD/build/codecs/lib/pkgconfig:${PKG_CONFIG_PATH:-}"
```

The Windows runner builds and runs `tst_jpegxl` with the selected plugin.

### HEIC, HEIF and AVIF

The `qheif` plugin reads HEVC and AV1 images through
[libheif](https://github.com/strukturag/libheif). It displays the primary
image of a collection and plays image sequences through Qt's movie reader.
The viewer uses 8-bit sRGB output with transparency. The plugin is read-only.

For **Windows x64**, use the [Qt and MSVC kit](#set-up-the-windows-x64-toolchain).
Run this in PowerShell from the repository root before running CMake.
Omit `-WithTestImages` to skip downloading the test images.

```powershell
& .\scripts\install-libheif.ps1 -WithTestImages
```

For an existing kit, add `-Component meson,nasm` to the Windows tool
installer command and re-enter the environment. The script downloads the
[libde265 and dav1d sources](docs/dependencies.md#image-plugins), checks
SHA-256 before extraction and builds them with the [libheif submodule](qheif/libheif).
The SDK lives in `build/deps/libheif`. Use a new shadow build when moving
from the older prebuilt SDK. Keep `bin/imageformats/qheif.dll`, the three
codec DLLs beside `QuickViewer.exe` and `bin/licenses/libheif` together.

On Linux and macOS, use libheif 1.23.7 or later with HEVC and AV1 decoders.
To build the pinned sources, install the libde265 and dav1d development
packages and make them visible to CMake. The [CMake options](qheif/libheif.cmake)
require both and link them directly. Use [CMake 3.22 or newer](https://cmake.org/cmake/help/latest/variable/CMAKE_REQUIRE_FIND_PACKAGE_PackageName.html).

```sh
cmake -S qheif/libheif -B build/heif -G Ninja -C qheif/libheif.cmake \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_INSTALL_PREFIX="$PWD/build/codecs"
cmake --build build/heif --target install
export PKG_CONFIG_PATH="$PWD/build/codecs/lib/pkgconfig:${PKG_CONFIG_PATH:-}"
```

Use the installer's `-WithTestImages` option before running `tst_heif`.

### Repeatable Windows verification

See [Windows verification](docs/verification.md) for clean Release, Debug,
codecs-disabled and packaged test runs with per-run logs and results.

### Windows x64 installer

Build both image plugins as described above. Use a Qt 6 MSVC x64 developer
shell with `windeployqt`, `lrelease` and the [pinned NSIS compiler](scripts/windows-tools.json)
on PATH. Use the matching Qt kit with the binary SPDX files under `sbom/`.
Packaging downloads missing [source inputs](scripts/distribution-sources.json)
to `build/downloads/distribution` and checks their SHA-256 digests even
on cache hits. It compiles the viewer translations and the historical Greek
Qt catalog. The package includes the Qt license texts and binary notices
for Base, SVG, Image Formats and Translations, installer terms, theme and
translation credits, and the Qt FlowLayout example notice. It uses the
MSVC redistributable DLLs from `VCToolsRedistDir` and both
[archive readers](docs/archive-reader.md) from the tested build. Their
digests must match the SDK. Packaging checks the viewer's link inputs,
static library members, DLL imports and staged files.
See the [dependency inventory](docs/dependencies.md) for the source pins,
[codec comparison](docs/dependencies.md#codec-comparison) and platform checks.

Start at the repository root and use a clean shadow build for releases.

```powershell
& ./scripts/test-windows.ps1 -BuildDir build/release-x64 -Build -ViewerChecks
cmake --build build/release-x64 --target package-windows
```

The target runs [package-windows.ps1](scripts/package-windows.ps1).
For a custom tool location run that script with `-BuildDir build/release-x64`
and `-MakeNSIS` or `-RuntimeDir` for the matching x64 CRT directory.
The script checks the executable version against `CMakeLists.txt`, stages
the release files in a new directory, and writes the installer to
`build/release-x64/dist`. It prints the SHA-256 hash of the unsigned installer.

Setup preselects the existing installation's scope. An all-users installation
in Program Files keeps **All users** selected and requires administrator
access to update. A per-user installation keeps **Just for me** selected
and reuses its installation folder. Choosing the other scope creates a
separate copy. For a fresh install or when both copies exist, setup selects
**Just for me**. You can change the selection before continuing.

Silent setup with `/S` uses the same default. If an all-users upgrade
needs elevation, setup exits with code 1. Run `/S /AllUsers` from an
elevated shell to force a machine-wide install or `/S /CurrentUser`
to force a per-user install.

Each scope registers its own Start menu shortcut and uninstall entry.
Setup checks the selected profile after you choose the destination. If it
finds settings, reading history or the default catalog, **Keep existing
settings** is checked by default. Clear it to start fresh. Setup moves
these files into a dated `QuickViewer-backup-YYYYMMDD-HHMMSS` folder
inside the installation folder for **Just for me** or inside
`%APPDATA%\QuickViewer` for **All users**. This affects only the account
running setup. Custom catalog files and other users' profiles stay in place.

If the destination has no profile, setup offers to copy settings and
reading history from the other scope. Clearing the checkbox skips the
copy. The source stays intact. With no profile in either location,
setup skips the question.

Silent upgrades always keep existing data. Silent per-user setup can
import a Roaming profile into an empty destination. Silent all-users
setup installs only the program. Uninstalling leaves profile data and
backups in place.

### Restoring a profile backup

Close QuickViewer before restoring files. Keep the dated backup intact and
make a separate copy of the current profile first. Copy `quickviewer.ini`
and `progress.ini`, when present, from the dated folder to its parent.

If the backup contains a catalog, restore it as a set. Set aside the current
`thumbnail.sqlite3.db` and any `-wal`, `-shm` and `-journal` files, then copy
the corresponding files from the dated backup. For **Just for me**, the
catalog goes in the installation's `database` subfolder. For **All users**,
it goes beside the INI files in `%APPDATA%\QuickViewer`. Reopen the viewer
and check the settings, reading positions and catalog.


## 2. Configure and build

From the repository root, after preparing the SDKs and samples above,
run the following in the same developer shell. For automated checks use
the [Windows runner](docs/verification.md) instead of configuring by hand.

```powershell
cmake -S . -B build/x64 -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/x64 --parallel 12
ctest --test-dir build/x64 --output-on-failure
```

For Debug use another directory and `-DCMAKE_BUILD_TYPE=Debug`.
The Windows CTest entry runs the functional suites with disposable profiles.
It skips timing workloads. To build just the applications, configure with
`-DBUILD_TESTING=OFF`. For Qt Creator, open [CMakeLists.txt](CMakeLists.txt)
with a kit matching the developer shell and select Ninja. Use
`-DCMAKE_PREFIX_PATH=<Qt prefix>` if Qt is outside the search path.

### Other platforms

On Linux and macOS, use the same configure and build commands with a
native Qt 6 kit, pkg-config, libarchive, libunarr and the enabled codecs.
The checked-in adjustment filters are x64. Disable them on other architectures.
The [installation rules](cmake/Install.cmake) define `package-appimage` on
Linux with linuxdeployqt and appimagetool and `package-dmg` on macOS with
macdeployqt. Each stages files in the build tree. For a conventional Linux
prefix, configure with `-DQV_PORTABLE=OFF` and use
`cmake --install build/x64 --prefix <destination>`. Check the plugins,
translations, catalog initialization and bundle on a native host before
distribution. These paths have not been tested on the Windows build host.

## 3. Directory structure at build time

- `build/tools` holds the pinned Windows toolchain. Generated dependencies
  live under `build/deps`. Download caches are separate from build outputs.
- `<build>/bin` contains the viewer, Windows helper, test executables and
  Windows runtime libraries. Qt image plugins go into `bin/imageformats`.
- `<build>/lib` holds static and import libraries. The Windows runner stores
  evidence under `<build>/runs`. The installer target copies only release
  files into a fresh stage and writes setup under `<build>/dist`.

## 4. Directory structure at runtime

### For Windows

- **[database]**
    - SQLite database which contains Catalogs and thumbnails
- **[shaders]**
    - Fragment Shaders for image resizing (obsolete)
- **[translations]**
    - multi-language qm files
- **QuickViewer.exe**
    - Application main
- **AssociateFilesWithQuickViewer.exe**
    - Set the association of image formats with UAC
- **quickviewer.ini**
    - Main configuration file. Includes keyboard and mouse settings
- **progress.ini**
    - Record the last displayed image in volume.


### For Linux (.AppImage)

Note: For Linux builds [linuxdeployqt](https://github.com/probonopd/linuxdeployqt) and [appimagetool](https://github.com/AppImage/AppImageKit) are required.

- **[QuickViewer-XXX-AppDir]**
    - Base directory making up AppImage
    - It is extracted on /tmp at runtime
- **[AppDir/usr/bin]**
    - Destination of executable installation
- **[AppDir/usr/lib]**
    - Destination of shared libraries installation
- **[AppDir/translations]**
    - Destination of multi-language qm files, and languages.ini
- **AppDir/QuickViewer.desktop**
    - open desktop configulation
- **$HOME/.quickviewer/quickviewer.ini**
    - Main configuration file. Includes keyboard and mouse settings
- **$HOME/.quickviewer/progress.ini**
    - Record the last displayed image in volume
- **$HOME/.quickviewer/thumbnail.sqlite3.db**
    - SQLite database which contains Catalogs and thumbnails.

**AppDir/usr/bin/qt.conf** is currently not used.

> Successfully built example (not `.AppImage`) may be found [here](https://github.com/kanryu/quickviewer/issues/158#issuecomment-814652108).


## 5. Rendering

On x86, QuickViewer uses AVX2 to convert packed pixel rows for the
high-quality CPU filters when the processor and OS support it. Other
targets and partial rows use [portable C++](zimg/pixelrows.cpp).
Configure with `-DQV_WITH_AVX2_ROWS=OFF` to test the portable converters
on x86. The underlying zimg filters keep their own CPU dispatch.

For large reductions the [parallel resizer](zimg/reduction.cpp) can
select AVX-512 at runtime on supported MSVC builds. Configure with
`-DQV_WITH_AVX512=OFF` to omit the wide variants. The regular zimg graph
remains available for unsupported sizes or a busy resizer.

MSVC on Windows can also build the optional [Direct3D 11](zimg/gpu.cpp)
resizer. CMake looks for `fxc.exe` on the build path and compiles the
[shaders](zimg/resize.hlsl) into the binary. The pinned Windows SDK
provides it. Missing compiler, unavailable hardware and device loss use
CPU scaling. Pass `-DQV_WITH_D3D11=OFF` for a CPU-only build. This path
accelerates repeated large resizes with the same pixels. It needs no
separate shader files or GPU driver SDK on the target machine.

Windows uses the standard Qt Widgets backend by default. Direct2D can be
selected in the application settings. The experimental OpenGL path requires
`-DQV_WITH_OPENGL=ON` and compatible private Qt APIs. It is unverified with
the current Qt kit.

## 6. Profiles

The Windows profile location depends on the installation directory. See
[restoring a profile backup](#restoring-a-profile-backup). The portable
Linux build stages an AppDir with a launcher that initializes the catalog
under `$HOME/.quickviewer`. Keep that directory when replacing the AppImage.
