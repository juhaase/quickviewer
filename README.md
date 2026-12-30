<img align="right" src="docs/quickviewer.png" width="84" height="84" alt="">

# QuickViewer

I forked QuickViewer from [kanryu/quickviewer](https://github.com/kanryu/quickviewer).
Thank you, **KATO Kanryu**, for creating QuickViewer and sharing the source,
and thanks to everyone who helped build the original viewer.

[README before 1.3](docs/history/README-pre-1.3.md) · [旧版の日本語ガイド](README_jp.md)

**[Latest release](https://github.com/juhaase/quickviewer/releases/latest)** · [Viewer guide](docs/README.md) · [Changelog](CHANGELOG.md)

Open an image and use the mouse wheel to browse its folder. QuickViewer
shows the image you picked first, then prepares nearby images so you can
scroll forward or back without waiting for the whole folder to load.

## What you can do

- **Find an image.** Hover over the page bar for a preview or open
  **View → Thumbnail grid…** to jump to a file in a folder or archive.
- **Compare two folders.** View original and processed images side by side
  at the same zoom. For matching dimensions, add a third panel where
  unchanged pixels appear gray. [How comparison works](docs/README.md#compare-folders)
- **Inspect detail.** Pan by moving the pointer, check individual pixels
  with Box / Area or try EWA LanczosSharp for artwork with text.
  [Scaling filters](docs/README.md#scaling-filters)
- **Sort photos.** Assign shortcuts to copy or move files to as many as
  eight favorite folders. [File shortcuts](docs/README.md#organize-files)
- **Read comics.** Open ZIP, 7z, RAR, CBZ, CB7 and CBR archives directly.
  Switch between single pages and two-page spreads.

## Install or upgrade

> **Untested on Linux and macOS.** I’ve tested this fork on Windows x64.
> See the [build guide](HowToBuild.md#other-platforms) for other platforms.

The [latest release](https://github.com/juhaase/quickviewer/releases/latest)
includes the source code and a Windows x64 installer with support for
HEIF, AVIF, JPEG XL, JPEG, PNG, GIF, WebP, TIFF and other formats.

Close QuickViewer before upgrading. Keep the detected installation scope
and select **Keep existing settings** to preserve your preferences,
reading progress and catalog. [Installation and recovery](docs/README.md#install-or-upgrade)

## Default controls

| Action | Keyboard | Mouse |
| --- | --- | --- |
| Next or previous image | `→` or `←` | Scroll down or up |
| Zoom in or out | `K` or `J` | Hold `Ctrl` and scroll |
| Zoom to 100%, 200%, 300% or 400% | `1`, `2`, `3` or `4` | Right-click → **Fit method** |
| Fit to print size, width or window | `8`, `9` or `0` | Right-click → **Fit method** |
| Toggle fitting | `M` | `Ctrl` + middle click |
| Toggle fullscreen | `F11` | Middle click |
| Copy the path | `Ctrl+Shift+C` | Right-click → **Copy as path** |

Customize shortcuts under **Help → Keyboard shortcuts**. Press `F9` if the menu
bar is hidden.

Choose **Help → Language** to switch between [15 interface languages](docs/README.md#change-the-interface-language).

## Issue reports and development

I work on this fork alone and build it for my own use. You can
[report an issue](https://github.com/juhaase/quickviewer/issues/new).
Please include your QuickViewer and operating system versions, along with
steps to reproduce the problem. I can’t promise a reply, a fix or a new feature.
Pull requests are limited to collaborators.

The [pinned upstream review](https://github.com/juhaase/quickviewer/issues/1)
tracks fixes, open requests and platform-specific reports from the original project.

## Made with AI

I use OpenAI Codex to help write, test and document changes in this fork.
AI-generated code and documentation can contain mistakes.

## Build and license

QuickViewer uses C++, Qt 6 and CMake. See the [build guide](HowToBuild.md)
for dependencies and build commands, and the [verification guide](docs/verification.md)
for the tests I run.
To build a published version, use the matching `QuickViewer-…-source.zip`
from its release. GitHub’s automatic archives omit the pinned dependencies.

QuickViewer is distributed under the [GNU General Public License v3](LICENSE).
See [third-party sources and notices](docs/distribution.md) for bundled components.
