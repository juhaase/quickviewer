# QuickViewer guide

[Latest release](https://github.com/juhaase/quickviewer/releases/latest) · [Project overview](../README.md) · [Release history](../CHANGELOG.md)

[Install](#install-or-upgrade) · [Language](#change-the-interface-language) · [Browse](#browse-images) · [Compare folders](#compare-folders) · [Organize files](#organize-files) · [Fit modes](#fit-modes) · [Scaling filters](#scaling-filters)

## Install or upgrade

> **Untested on Linux and macOS.** I’ve tested this fork on Windows x64.
> See the [build guide](../HowToBuild.md#other-platforms) for other platforms.

On Windows, run `QuickViewer-…-windows-x64-setup.exe` from the [latest release](https://github.com/juhaase/quickviewer/releases/latest).
A new installation defaults to **Just for me**. **All users** requires
administrator access. The installer is unsigned. Each release includes
a SHA-256 checksum for the installer and another for the source ZIP.

Close QuickViewer before upgrading. Keep the detected installation scope
and **Keep existing settings**. Choosing the other scope installs a separate
copy. To start fresh, clear **Keep existing settings**. Setup saves a dated
backup of the existing profile. See [restoring a profile backup](../HowToBuild.md#restoring-a-profile-backup).

## Change the interface language

Choose **Help → Language**. The menus update immediately and QuickViewer
remembers your choice. **English** uses US spelling. Portuguese has separate
options for **Brazil** and **Portugal**.

The other languages are Arabic, Chinese (Simplified), Dutch, French, German,
Greek, Italian, Japanese, Korean, Polish, Russian and Spanish.

## Browse images

Drop an image, folder or archive onto QuickViewer. Scroll to move between
images. Use `Home` or `End` to jump to the first or last item. Press `F4`
to show the folder pane, `F7` for a slideshow or `F10` for a two-page spread.

- **Jump to a thumbnail.** Hover over the page bar to see a preview, filename
  and position. Open **View → Thumbnail grid…** to browse the folder or archive.
  Click a thumbnail or press `Enter` to open it. Press `Esc` to cancel.
- **Change the order.** Under **Navigation**, turn on **Loop through folder**
  to wrap around at either end. **Shuffle folder** works outside a slideshow.
  Turn it off to restore the previous order and keep the current image.
- **Keep your zoom.** Under **Image → Zoom on image change**, choose whether
  to retain your zoom, return to the selected fit mode or switch to 100%.
- **Use fullscreen.** Press `F11` to switch modes. The filename stays in
  the corner as you zoom and pan. **View → Hide folder pane in full screen**
  restores the pane when you leave fullscreen. **Hide scroll bars in windowed
  mode** is independent of that setting.

## Compare folders

Choose **File → Compare folders…** and select a left and a right folder.
QuickViewer pairs the first image in each folder, then the second, and so
on. It uses natural filename order (`card2` before `card10`) independently
on each side and ignores subfolders. A missing file in the middle shifts
all later pairs. The shorter list ends with placeholders.

Use the usual page controls to move one pair at a time. Both images share
the same zoom and pan. **Show a difference panel** adds a third image
when the pixel dimensions match. Right-click either image and toggle
**Difference** to show or hide that panel without reopening the dialog.
The setting is remembered, including when the current pair has different
dimensions. You can also assign **Difference** a shortcut.

QuickViewer subtracts the left image
from the right before scaling. Unchanged pixels are 50% gray (RGB 128).
Lighter channels increased and darker channels decreased.

QuickViewer loads both images in parallel. Whichever finishes first can
appear immediately. The other panel stays blank while it loads, and the
difference fills in when it's ready. You can zoom, pan or move to the
next pair without waiting. QuickViewer also prepares nearby pairs and
their differences in the background so you can step back and forth.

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

QuickViewer watches both folders. Saving a new version of either image
updates the pair and its difference automatically, keeping your zoom.
Adding, renaming or deleting files can change which images are paired.
QuickViewer keeps the current pair number when possible and moves to
the last available pair if the lists shrink. If both folders become
empty, the comparison stays open and resumes when images appear.

Reopen **Compare folders…** to change the difference scale or rescan
both folders manually. Keeping the same folders preserves your position.
Open another image or close QuickViewer to end the comparison. The
dialog remembers both folders and your difference settings.

## Organize files

Use **File → Copy to** or **File → Move to** and select **Configure destinations…**.
Choose up to eight folders. Both menus are also available when you right-click
the image. In **Help → Keyboard shortcuts**, you can assign a separate copy shortcut
and move shortcut for each folder.

These commands operate on image files on disk. If the destination already
contains a file with the same name, QuickViewer adds a number to the new
filename and leaves the existing file intact.

### Copy as path

Right-click the image and choose **Copy as path** or press
**Ctrl+Shift+C**. QuickViewer copies the full path in double quotes
as plain text. For an archive page, the path includes the member name.
To paste the file itself, use **Edit image → Copy file to clipboard**.
You can assign either command under **Help → Keyboard shortcuts**.

## Change a shortcut

Open **Help → Keyboard shortcuts** and select a command. Click **Record** and
press the key, or type the shortcut in the field. If the key is already in
use, the editor names the command that owns it.

To move `1` from **Return to 100% on image change** to **Zoom to 100% (1:1)**,
select the first command and click **Clear**. Select the second command,
click **Record**, press `1`, then click **Save** once for both changes.

- **Save** writes all pending changes and keeps the editor open. Look for
  **Shortcuts saved.** You can keep editing.
- **OK** saves pending changes and closes the editor. **Cancel** discards
  only the changes made since the last save.
- **Clear** removes the selected command’s shortcuts. **Reset** restores
  its default. **Restore Defaults** resets the entire list.

## Fit modes

Open **Image → Fit method** or right-click the image and choose **Fit method**.
You can [change these number-row defaults](#change-a-shortcut) under **Help → Keyboard shortcuts → Image**.

| Key | Action |
| --- | --- |
| `1` | Zoom to 100% (one image pixel per screen pixel) |
| `2`, `3`, `4` | Zoom to 200%, 300% or 400% |
| `8` | Fit to real size |
| `9` | Fit to width |
| `0` | Fit to window |

Pressing `1` through `4` sets the zoom immediately. Your preferred fit method
stays selected. **Image → Zoom on image change → Return to 100%** takes
effect when you switch images. Choose **Keep current zoom** to carry the
selected magnification across images.

- **Fit to real size** uses the image’s print resolution and the physical
  density of the current monitor. A 300-pixel image tagged at 300 DPI spans
  one inch. If either measurement is unavailable, the viewer uses 1:1
  (one image pixel per screen pixel). The next tagged image returns to print
  size automatically. Accuracy depends on the image and monitor metadata.
- **Fit to height** scales the page to the viewing area’s height. Wider
  pages start centered, and you can pan to either edge. To enlarge small
  images too, clear
  **Image → Don’t enlarge small images to fit**. This option has no
  effect on physical print size.

## Scaling filters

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
under **Help → Keyboard shortcuts → Scaling**. It has no default shortcut.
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
Smaller enlargements prepare the full image. Nearest Neighbor and Bilinear
continue to use the graphics view directly.

**EWA LanczosSharp** always uses a 50% sigmoid midpoint when enlarging. This
changes how colors blend near edges. It leaves 1:1 and reductions unchanged.
The **Sigmoidal upscaling** shortcut controls Lanczos3, EWA Mitchell
and EWA RobidouxSharp. Under **Help → Keyboard shortcuts → Scaling** you can
assign shortcuts to Spline16, Spline36, Magic Kernel Sharp 2021,
EWA Mitchell and EWA RobidouxSharp.
Existing filter selections and bindings still work. Old Lanczos 4
selections become Lanczos3 on load.

## Project documentation

- [Build instructions](../HowToBuild.md) and [verification procedure](verification.md)
- [Dependencies](dependencies.md), [archive support](archive-reader.md) and [distribution notices](distribution.md)
- [Upstream issue review](fixed-upstream-issues.md) and the [pinned tracker](https://github.com/juhaase/quickviewer/issues/1)
- [Modernization plan](../plans/modernization.md) and [performance results](phase4b.md#final-folder-results)
- [Pre-1.3 README](history/README-pre-1.3.md) and [legacy website theme](history/merlot.md)
