# How to build

Since I was told before that it is hard to understand how to build from this source code, I wrote this document.

With GPLv 3, if you have cloned this source code, the freedom of building it yourself is guaranteed. So please build it if you are interested in this application.

If you have something you do not recognize or aware of by way of building, please send me an e-mail or open an [issue](https://github.com/kanryu/quickviewer/issues) in the project's page.


## 1. Setup

### Set up the source

For [1.5.0](https://github.com/juhaase/quickviewer/releases/tag/v1.5.0),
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

Keep Git on PATH during compilation. The [easyexif project](easyexif/easyexif.pro)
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
Get-Command cl.exe, nmake.exe, rc.exe, qmake.exe, makensis.exe, cmake.exe, ninja.exe, meson.exe, nasm.exe
qmake.exe -query QT_VERSION
```

The [kit manifest](scripts/windows-tools.json) pins the archives by SHA-256.
These scripts keep versioned kits under `build/tools` and change only the
current process environment. Even a Qt-only install extracts the matching
MSVC release runtime beside qmake so the tools find it before searching
system directories. The installer keeps existing kits. Move a versioned
directory aside to reinstall it from a fresh extraction. Use a
separate shadow build after changing the compiler, SDK or Qt.

Alternatively, in a configured MSVC 2022 or 2026 x64 developer prompt
use a matching [Qt SDK](https://www.qt.io/download-open-source/) with Base
(qmake, Qt Test, SQLite and windeployqt), SVG, Image Formats, Tools and
Translations. To get just the pinned Qt kit, run
`./scripts/install-windows-tools.ps1 -Component qt` and prepend
`build\tools\qt-6.12.1\bin` to PATH. Keep tools and DLLs from the same kit.


### Image adjustment filters

After checkout, enter the x64 compiler environment and run the following
from the repository root before qmake.

```powershell
& ./scripts/build-luminor.ps1
```

The [tool installer](scripts/install-windows-tools.ps1) includes the Halide
C++ SDK. Use `-Component halide` to add it to an existing kit. The build
generates the Luminor filters, a shared static runtime and matching headers
under `build/deps/luminor`. Use a new shadow directory when switching SDKs.
The generators target baseline x64 and stay on the build machine.

Without the generated files, qmake can still use the checked-in Luminor
binaries. This is also the path for Windows x86, Linux x64 and macOS x64.
Do not mix runtime headers or libraries from different generations.
The x64 installer requires regenerated filters when Luminor is enabled
so its license and matching [source bundle](docs/distribution.md) cover the runtime.

### Archive readers

Enter the x64 MSVC environment and initialize the zlib submodule. Run the
following before qmake, including for builds without optional image codecs.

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
running qmake on `QVproject.pro`. On Windows, run both scripts below in
the x64 compiler environment. Rebuild them after changing source pins or
compilers. Prebuilt SDK directories from older checkouts may be incomplete.

For a deliberately limited build, add `CONFIG+=qv_without_jxl` or
`CONFIG+=qv_without_heif` to the qmake command. Pass both to exclude both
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
Before running qmake, run this once from the repository root in PowerShell.

```powershell
& .\scripts\install-libjxl.ps1
```

Use `./scripts/install-windows-tools.ps1 -Component cmake,ninja` and re-enter
the environment when updating an older kit. The script builds the pinned
[libjxl submodule](qjxl/libjxl) and its three dependencies from source.
The two codec scripts use fresh directories, keeping the previous SDK under
`build/deps/` when replacing it. The [JPEG XL](qjxl/runtime.txt) and
[HEIF](qheif/runtime.txt) DLL lists drive both qmake and packaging.

Rerun qmake on `QVproject.pro` after installing the SDK. The normal build
puts `qjxl.dll` in `bin/imageformats`, the
codec DLLs alongside `QuickViewer.exe`, and the notices in `bin/licenses/libjxl`.
Keep those files together when copying the viewer to another machine. The
viewer needs no system installation of libjxl or command-line decoder.

On Linux and macOS, use the system `libjxl` and `libjxl_cms` development
packages or build the pinned sources with the same [CMake options](qjxl/libjxl.cmake).
For a local prefix, keep `PKG_CONFIG_PATH` set while running qmake and make the
installed libraries available to the system loader when running the viewer.

```sh
cmake -S qjxl/libjxl -B build/jxl -G Ninja -C qjxl/libjxl.cmake \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_INSTALL_PREFIX="$PWD/build/codecs"
cmake --build build/jxl --target install
export PKG_CONFIG_PATH="$PWD/build/codecs/lib/pkgconfig:${PKG_CONFIG_PATH:-}"
```

To run the JPEG XL tests in a Qt/MSVC developer shell, start in the release
build directory (the one containing `bin`). The example assumes `build/x64`.

```powershell
$env:QT_PLUGIN_PATH = "$PWD\bin"
$env:PATH = "$PWD\bin;$env:PATH"
New-Item -ItemType Directory -Force jxl-test | Out-Null
Set-Location jxl-test
qmake ../../../qvtest/jpegxl.pro "CONFIG+=release" "CONFIG-=debug_and_release"
nmake
.\tst_jpegxl.exe
```

### HEIC, HEIF and AVIF

The `qheif` plugin reads HEVC and AV1 images through
[libheif](https://github.com/strukturag/libheif). It displays the primary
image of a collection and plays image sequences through Qt's movie reader.
The viewer uses 8-bit sRGB output with transparency. The plugin is read-only.

For **Windows x64**, use the [Qt and MSVC kit](#set-up-the-windows-x64-toolchain).
Run this in PowerShell from the repository root before running qmake.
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

To run the tests, download the samples with the script above. In a Qt/MSVC
developer shell, start in the release build directory (here `build/x64`).

```powershell
$env:QT_PLUGIN_PATH = "$PWD\bin"
$env:PATH = "$PWD\bin;$env:PATH"
New-Item -ItemType Directory -Force heif-test | Out-Null
Set-Location heif-test
qmake ../../../qvtest/heif.pro "CONFIG+=release" "CONFIG-=debug_and_release"
nmake
.\tst_heif.exe
```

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
New-Item -ItemType Directory -Force build/release-x64 | Out-Null
Push-Location build/release-x64
qmake -recursive ../../QVproject.pro "CONFIG+=release" "CONFIG-=debug_and_release"
nmake
Pop-Location
& .\scripts\package-windows.ps1 -BuildDir build/release-x64
```

Optional overrides include `-MakeNSIS` for the path to `makensis.exe` and
`-RuntimeDir` for the matching x64 `Microsoft.VC*.CRT` folder.
The script checks the executable version against `QuickViewer.pro`, stages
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


## 2. Make a project to build

Note: For Linux builds [linuxdeployqt](https://github.com/probonopd/linuxdeployqt) and [appimagetool](https://github.com/AppImage/AppImageKit) are required.


### For QtCreator

Open `QVproject.pro` with the configured kit. For the full Windows x64
MSVC Release build, run the normal build first. Add `install` as a
subsequent Make step to invoke the [Windows packaging script](#windows-x64-installer).
Both approaches stage the executable from the shadow build’s `bin` directory.
Look for the installer in `dist` under that build directory. This step
only creates the installer. It leaves installed copies alone.

### For command line builders

```shell
$ cd ../
$ mkdir build
$ cd build
$ [QTSDK]/bin/qmake -o Makefile -recursive ../quickviewer/QVProject.pro
```
Makefile for compiler will be generated to build QuickViewer. All you have to do is build it with that Makefile.


#### MinGW

```shell
$ mingw32-make
$ mingw32-make install
(created QuickViewer distribution)
```

#### VisualStudio2015

You need nmake instead of MinGW make. Of course there are distinct versions: x86 / x64.

```shell
$ [amd64]/vsvars64.bat
$ nmake
$ nmake install
(created QuickViewer distribution)
```

### For Visual Studio 2015

Normal project generation method consist of following steps:

1. Install VisualStudio2015Community, QtSDK(msvc2015 or msvc2015_64), QtVSTools
1. Select menu [Qt VS Tools] -> [Open Qt Project File(.pro)]
1. Select QVProject.pro

However, I think it would be better to run qmake in the command line. With this method it is hard to make a mistake:

```shell
$ cd ../
$ mkdir build
$ cd build
$ [QTSDK]/bin/qmake  -tp vc ..\quickviewer\QVProject.pro -recursive QMAKE_INCDIR_QT=$(QTDIR)\include QMAKE_LIBDIR=$(QTDIR)\lib QMAKE_MOC
=$(QTDIR)\bin\moc.exe QMAKE_QMAKE=$(QTDIR)\bin\qmake.exe
```

If you debug the x64 version of QuickViewer, you may encounter an error that QtCored.dll is missing.
In this case, drag and drop of the "QuickViewer.exe" which you built onto [QtSDK]/bin/windeployqt.exe will copy required DLLs.


## 3. Directory structure at time of build

You can find the directories in the build directory named e.g. *'build-QVproject-Desktop_Qt_5_7_1_MSVC2015_64bit-Debug'* after building completed. (VisualStudio won't make [build])

- bin
- lib
- (each sub projects)

**lib** has static libraries built from each subproject.

**bin** has executable programs built from each subproject.

To experience all the functions of QuickViewer, please do following:

```shell
$ cd [build]/bin
$ ln -s ../../quickviewer/QuickViewer/database database
$ ln -s ../../quickviewer/QuickViewer/shaders shaders
$ ln -s ../../quickviewer/QuickViewer/translations translations
```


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


## 5. Selection of rendering method

QuickViewer renders images primarily in three ways:

1. Standard rendering method of each OS
   - on Windows, it is Windows GDI
1. OpenGL
1. Direct2D

If you want to use QuickViewer with OpenGL, you need to comment out the **QV_WITHOUT_OPENGL** switch in QuickViewer.pro.

I read a document that Windows GDI doesn't use hardware acceleration in Windows Vista and later, but in bilinear interpolation drawing of 2D graphics, there is no difference from GPU and it is not necessary to transfer it to drawing texture, so it is even faster.

Direct2D is implemented as a QPA plugin, and rendering method is automatically changed when plug-in is enabled at application startup.

Although it was not tested yet, in other OSs it should be possible to change the drawing method by other QPAs.


## 6. Portable or System Standards

There will be different opinions whether an application should be able to start on any PC from your USB flash drive or as a part of the system of the PC.

In QuickViewer, QV_PORTABLE in QVproject.pri makes possible to select these two policies.

When QV_PORTABLE is defined, it becomes an application that can copy to your USB flash drive. Would you like to store data files such as `.ini` files and `.DB`s in the same drive as much as possible? For Linux and Mac, they are output as `.AppImage`, `.dmg` respectively.

If not, QuickViewer will be built as an application embedded in the system. On Windows it will be installed into "C:\Program FIles".
On Linux it will be /usr/local/bin. That may be executed with the system-specific shared libraries (e.g. libarchive).



Enjoy! :)
