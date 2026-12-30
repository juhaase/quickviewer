### [日本語](README_jp.md#日本語--english) / English

## QuickViewer for Windows

This fork continues KATO Kanryu's QuickViewer. [Download the latest Windows x64 installer](https://github.com/juhaase/quickviewer/releases/latest) or see the [build instructions](HowToBuild.md).

QuickViewer 1.8.1 lets you [compare two folders](#compare-folders) side by
side, browse a thumbnail grid and copy or move images to favorite folders.
It also fixes missed shortcuts and automatic panning after switching windows.
The Windows x64 installer includes HEIF and JPEG XL.
The [release downloads](https://github.com/juhaase/quickviewer/releases/tag/v1.8.1)
include the installer, matching source ZIP and SHA-256 checksums.

### Upgrading to 1.8.1

Close QuickViewer and run the Windows x64 installer. Keep the detected
installation scope and **Keep existing settings** to upgrade in place.
Choosing the other scope installs a separate copy. A new installation
defaults to **Just for me**. **All users** requires administrator access.

To start fresh, clear **Keep existing settings**. Setup saves a dated
backup of the existing profile. See the
[backup and recovery instructions](https://github.com/juhaase/quickviewer/blob/v1.8.1/HowToBuild.md#restoring-a-profile-backup)
and [release notes](https://github.com/juhaase/quickviewer/releases/tag/v1.8.1).

### Fit modes

Open **Image → Fit mode**. Assign either command under **Help → Key Config**.
Both start without a shortcut.

- **Fit to real size** uses the image’s print resolution and the physical
  density of the current monitor. A 300-pixel image tagged at 300 DPI spans
  one inch. If either measurement is unavailable, the viewer uses 1:1
  (one image pixel per screen pixel). The next tagged image returns to print
  size automatically. Accuracy depends on the image and monitor metadata.
- **Fit to height** scales the page to the viewing area’s height. Wider
  pages start centered, and you can pan to either edge. To enlarge small
  images too, clear
  **Image → Don't enlarge small images on Fitting**. This option has no
  effect on physical print size.

### Copy as path

Right-click the image and choose **Copy as path** or press
**Ctrl+Shift+C**. QuickViewer copies the full path in double quotes
as plain text. For an archive page, the path includes the member name.
To paste the file itself, use **Edit the image → Copy File to clipboard**.
You can assign either command under **Help → Key Config**.

### Compare folders

Choose **File → Compare folders…** and select a left and a right folder.
QuickViewer pairs the first image in each folder, then the second, and so
on. It uses natural filename order (`card2` before `card10`) independently
on each side and ignores subfolders. A missing file in the middle shifts
all later pairs. The shorter list ends with placeholders.

Use the usual page controls to move one pair at a time. Both images share
the same zoom and pan. **Show a difference panel** adds a third image
when the pixel dimensions match. QuickViewer subtracts the left image
from the right before scaling. Unchanged pixels are 50% gray (RGB 128).
Lighter channels increased and darker channels decreased.

| Difference scale | When to use it |
| --- | --- |
| Direct | Inspect small changes at their original strength. Large differences can clip. |
| Half strength | Compare large changes without clipping the extremes. |
| Normalized | Stretch the largest absolute channel change in the pair to the full range in both directions. |
| Logarithmic | Bring out subtle changes even when a few pixels differ greatly. |

The last two scales use one peak across all three color channels for each
pair. For a consistent scale across a whole folder, choose Direct or Half
strength. Transparent pixels are compared over neutral gray. Animated
images use the first frame.

Reopen **Compare folders…** to change the scale or refresh the lists.
Keeping the same folders preserves your position. Open another image or
close QuickViewer to end the comparison. The dialog remembers both
folders and your difference settings.

### Scaling filters

Choose **Scaling** in the menu bar or the right-click menu. This menu
was called **Shader** in 1.7.0. The selection applies to both zoom directions.

| Filter | When to try it |
| --- | --- |
| Nearest Neighbor | Inspecting individual pixels without blending. |
| Box / Area | Pixel art at whole-number zoom levels or an exact area average when shrinking. |
| Bilinear | Fast, smooth browsing. This is the default. |
| Bicubic | Smoother gradients and a little more detail than Bilinear. |
| Lanczos3 | Fine detail using separate horizontal and vertical filters. |
| EWA LanczosSharp | Text and artwork on the same page. It weights pixels within an ellipse around each output sample. |

To compare your filter with **Box / Area**, assign **Toggle Box / Area**
under **Help → Key Config → Scaling**. It has no default shortcut.
Press it again to return to the previous filter, even after restarting.
If there is no previous selection, QuickViewer returns to Bilinear.

**Background high-quality scaling** is on by default. When you zoom,
QuickViewer shows a quick preview while it finishes filtering. Turn it
off to keep the current view until the new zoom is ready. You can still
change the zoom again or turn the page while waiting.

At large manual zoom levels on a single page, QuickViewer filters the
visible area and a margin around it. As you pan, it reuses the overlap
and prepares the next strip near an edge. A jump outside the cache
can take longer because the viewer fills the new area before drawing it.
Smaller enlargements keep the full raster. Nearest Neighbor and Bilinear
continue to use the graphics view directly.

**EWA LanczosSharp** always uses a 50% sigmoid midpoint when enlarging. This
changes how colors blend near edges. It leaves 1:1 and reductions unchanged.
The **Sigmoidal upscaling** shortcut controls Lanczos3, EWA Mitchell
and EWA RobidouxSharp. Under **Help → Key Config → Scaling** you can
assign shortcuts to Spline16, Spline36, Magic Kernel Sharp 2021,
EWA Mitchell and EWA RobidouxSharp.
Existing filter selections and bindings still work. Old Lanczos 4
selections become Lanczos3 on load.

### Original author's notice

[This project has been discontinued due to my fatal illness.](https://github.com/kanryu/quickviewer/discussions/206) If you wish to continue this project, please create a new repository and form a new team.

QuickViewer
===========


An image/comic viewer for Windows, Mac, and Linux. It can show images very fast!

![github tag](https://badgen.net/github/tag/juhaase/quickviewer)
![github downloads](https://badgen.net/github/assets-dl/juhaase/quickviewer)
![github last commit](https://badgen.net/github/last-commit/juhaase/quickviewer)
![opencollective backers](https://badgen.net/opencollective/backers/quickviewer)
![opencollective contributors](https://badgen.net/opencollective/contributors/quickviewer)
![opencollective balance](https://badgen.net/opencollective/balance/quickviewer)
![opencollective yearly](https://badgen.net/opencollective/yearly/quickviewer)
[![Join the chat at https://gitter.im/kanryu/quickviewer](https://badges.gitter.im/kanryu/quickviewer.svg)](https://gitter.im/kanryu/quickviewer?utm_source=badge&utm_medium=badge&utm_campaign=pr-badge&utm_content=badge)

## Project Website (in English/Japanese)

- GitHub (Official, source code repository)
    - https://kanryu.github.io/quickviewer/
- OSDN (Second official, in Japanese)
    - https://ja.osdn.net/projects/quickviewer/


## Summary

 - Fast viewing (using OpenGL)
 - Cross-platform (Windows, macOS, Linux)
 - Portable (no installer needed, does not write to registries, does not need external libraries)
 - Double-page spread view (displaying of two images at once: handy for digital books/comics)
 - Direct reading of archives (zip/7z/rar/cbz/cb7/cbr/cab/tar.gz/tar.bz2/tar.xz, and more)
 - View many different types of images (bmp/png/jpeg/ico/dds/tga/tiff/gif)
   - Supports modern formats (WebP / JPEG 2000 / JPEG XR)
   - Reads HEIC, HEIF and AVIF images and image sequences with the [libheif plugin](HowToBuild.md#heic-heif-and-avif)
   - Reads still and animated JPEG XL files with the [libjxl plugin](HowToBuild.md#jpeg-xl)
   - Supports Animated PNG (APNG) and GIF
   - Auto-rotation (using JPEG Exif)
 - View RAW images from digital cameras:
   - Canon (crw/cr2)
   - Nikon (nef)
   - Sony (arw)
   - Ricoh (dng)
   - more
 - Create/view/search through the catalogs from thousands of your digital books
 - Multilingual support (English/Spanish/French/Greek/Japanese/Arabic/Russian/Simplified Chinese)


## Download

[Windows x64 releases of this fork](https://github.com/juhaase/quickviewer/releases)

[Original project archives](https://github.com/kanryu/quickviewer/releases)

 - Windows `.zip` (x86/x64)
 - Mac `.dmg` (x64) (until v1.1.1)
 - Linux `.AppImage` (x64) (until v1.1.1)


## Contributing

Contributions go far beyond pull requests and commits to the code. We would love to give you an opportunity to put your stamp on QuickViewer. We also are thrilled to receive a great variety of other contributions, including:

- Documentation updates, enhancements, designs, or bugfixes
- Spelling or grammar corrections
- Addition of another language translations, especially of your native language — this is very easy
- `README.md` corrections or redesign
- Adding unit or functional tests
- Testing GitHub issues — especially determining whether an issue still persists and is reproducible
- Blogging, chatting, tweeting

We contracted with OpenCollective to allow this project to accept donations. Your one-time or ongoing financial contributions will help us improve QuickViewer's capabilities and make it easier to use on each device.

https://opencollective.com/quickviewer


## Screenshots

### Single page view

![1 page viewing](https://github.com/kanryu/quickviewer/wiki/images/singleview.jpg)

### Double-page spread view

![Spread viewing](https://github.com/kanryu/quickviewer/wiki/images/dualview.jpg)

### Stripped view

If you want, you can remove all attached bars, and display images alone.
Hidden bars are displayed automatically upon hovering over the top or bottom of the program window.

![Stripped viewing](https://github.com/kanryu/quickviewer/wiki/images/stripped.jpg)


## How to use

- Execute QuickViewer and then drag and drop an image, folder, or archive onto the window.
- Create a shortcut to QuickViewer and then drag and drop an image, folder, or archive onto it.


## Features

- Next Page (press 'Right Arrow Key', 'Mouse wheel down', 'Mouse forward button', or click left edge of the window)
- Previous Page (press 'Left Arrow Key', 'Mouse wheel up', 'Mouse back button', or click right edge of the window)
- Fullscreen (press 'F11 Key', click Mouse wheel, or 'Esc Key' (to windowed only))
- Auto load the view (restore last book when application is executed)
- Fitting (fit images to the size of the window)
- Double-page spread view (show two images simultaneously)
    - Bound to the right side (e.g. Japanese Style)
- Pages' pre-loading (since v0.2.0)
- Exif Information (since v0.3.0)
- Open location of the current image with Windows Explorer
- Put the current image into your mailer
- Shader Program Filters (since v0.5.1):
    - Nearest Neighbor
    - Bilinear
    - ~~Bicubic by GPU~~ (obsolete since v0.9.3)
    - ~~Lanczos~~ (obsolete since v0.9.3)
    - Bicubic by CPU
    - Lanczos3 by CPU (since 1.0.9)
    - Spline16 and Spline36
    - MKS 2021, EWA LanczosSharp, EWA RobidouxSharp and Box / Area (development builds)
- Catalog (since v0.6.0)
    - Database for your digital books, can manage thousands of volumes: quick view and search
- File Associations (since v0.8.3)
- Retouching (change Brightness, Contrast, Gamma value) (since 1.0.8).


## Screen operations

You can perform screen operations with the main menu, toolbar, mouse button, wheel, keyboard, and so on.

| Operation   | Device   | Input   | Remarks |
|:------------|:---------|:--------|:--------|
| Next Page   | Keyboard | Right Key(→) | |
|             | Keyboard | Space Key | |
|             | Mouse Wheel | Downward scrolling | |
|             | Mouse    | Forward Button   | |
|             | Touch Panel | Swipe left | At the bottom of the screen |
| Prev Page   | Keyboard | Left Key(←) | |
|             | Keyboard | BackSpace Key | |
|             | Mouse Wheel | Upward scrolling | |
|             | Mouse    | Back Button | |
|             | Touch Panel | Swipe right | At the bottom of the screen |
| First Page  | Keyboard | Home Key | |
| Last Page   | Keyboard | End Key | |
| Next Volume | Keyboard | Page Down Key | Open neighboring folder/archive |
| Prev Volume | Keyboard | Page Up Key | Open neighboring folder/archive |
| Fullscreen  | Keyboard | F11 Key | |
|             | Mouse    | Wheel Clicked | A Middle Button |
|             | Keyboard | ESC Key | Fullscreen mode only |
|             | Touch Panel | Swipe up with two fingers | |
| Exit App    | Keyboard | ESC Key | Except in Fullscreen mode |
| Scale Up    | Keyboard | Ten keys(+) | Do nothing with Fitting |
| Scale Down  | Keyboard | Ten keys(-) | Do nothing with Fitting |
| Fitting     | Keyboard | F12 Key |  |
|             | Keyboard | Ten keys(-) | |
|             | Mouse  | Right Button + Wheel Clicked | |
|             | Mouse  | Ctrl + Wheel Clicked | |
| Image to trash box   | Keyboard | Delete Key | Move the Image of current page to trash box |
| Rename Image | Keyboard | F2 Key |  |
| Copy Image   | Keyboard | Ctrl+C Key | Copy Image of current page |
| Zoom in     | Mouse Wheel | Right Button + Upward scrolling | |
|             | Mouse Wheel | Ctrl + Upward scrolling | |
| Zoom out    | Mouse Wheel | Right Button + Downward scrolling | |
|             | Mouse Wheel | Ctrl + Downward scrolling | |


## System Requirement

- Operating System
    - Windows Vista, 7 or newer
    - Windows Sever 2008 or newer
    - Linux Distributions (Ubuntu, Kubuntu, Fedora, etc.)
- CPU
    - minimum Dual Core (the more the better; with internal or external GPU)
    - strongly recommended an x64 architecture
- RAM
    - more than 1GB of free memory.


## Looking for contributors!

- Portuguese/Hindu/Bengali/Malay speakers
- Mac/Linux software developers.


## Report issues

Public Project Issues:
https://github.com/kanryu/quickviewer/issues

Please report issues along with configuration details of your QuickViewer's
working installation at <k.kanryu@gmail.com>.

Your feedback is always welcome at KATO Kanryu <<k.kanryu@gmail.com>>.


## Project Source Code Repository

https://github.com/kanryu/quickviewer

To build from the source code, visit: [HowToBuild.md](HowToBuild.md).


## License

This program is distributed in hopes to be useful and to be used, but WITHOUT ANY WARRANTY—without even implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See GNU General Public License for more details.

https://github.com/kanryu/quickviewer/blob/master/LICENSE
