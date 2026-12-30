# Upstream Windows issue review

Reviewed the [original tracker](https://github.com/kanryu/quickviewer/issues)
on 2026-12-28 UTC against Windows x64, starting at QuickViewer 1.4.1
(`da68270`). The read-only snapshot contained 69 open issues and 161 comments.
Two open pull requests were excluded. No changes were made upstream.

The sections reflect decisions in this fork. **Fixed** identifies a verified
repair in the Windows build.
See the [verification procedure](verification.md) for running the
[viewer](../qvtest/viewer/) and [loader](../qvtest/tst_fileloadertest.cpp)
checks in isolated profiles. Generated images stand in for private photos.

## Open issues

Feature requests and one outstanding Windows installer check.

| Issue | Outcome | Behavior and evidence |
| --- | --- | --- |
| [#1](https://github.com/kanryu/quickviewer/issues/1) | Request | Help and user documentation. See [building](../HowToBuild.md) for the developer setup. |
| [#61](https://github.com/kanryu/quickviewer/issues/61) | Request | Lifting the bookmark limit requires a different menu or a favorites list. |
| [#69](https://github.com/kanryu/quickviewer/issues/69) | Request | Expand Olympus RAW coverage. The legacy external reader is outside the Windows package. |
| [#71](https://github.com/kanryu/quickviewer/issues/71) | Request | Add a config subdirectory for portable deployments. Windows Program Files installs already separate user data. |
| [#73](https://github.com/kanryu/quickviewer/issues/73) | Request | Use a translucent background at startup. |
| [#75](https://github.com/kanryu/quickviewer/issues/75) | Request | Preview individual image channels. |
| [#91](https://github.com/kanryu/quickviewer/issues/91) | Request | Support password prompts for encrypted archives. |
| [#93](https://github.com/kanryu/quickviewer/issues/93) | Request | Random and windowed slideshows. Random playback is already available. |
| [#97](https://github.com/kanryu/quickviewer/issues/97) | Request | Automatic volume advance. The existing next-page-or-volume action can be bound to a key. |
| [#107](https://github.com/kanryu/quickviewer/issues/107) | Request | A compact full-screen mode for browsing many volumes. |
| [#108](https://github.com/kanryu/quickviewer/issues/108) | Request | Open file playlists. |
| [#135](https://github.com/kanryu/quickviewer/issues/135) | Request | Add an all-drives tree and address bar. |
| [#142](https://github.com/kanryu/quickviewer/issues/142) | Request | **Navigation → Loop through folder** now wraps in both directions (`browsingOptions`). Toolbar customization, other slideshow options, subtitles or document readers and additional filters remain open. |
| [#156](https://github.com/kanryu/quickviewer/issues/156) | Request | Add a BPG decoder. |
| [#161](https://github.com/kanryu/quickviewer/issues/161) | Pending Windows check | The original portable ZIP creates no Windows registration. Checked the current [installer](../QuickViewer/Install.nsi) for the scope-specific Start menu shortcut, uninstall key and removal, and launched the extracted viewer. Confirm both registrations on a fresh Windows system before release. The isolated file-install test does not write those keys. |
| [#164](https://github.com/kanryu/quickviewer/issues/164) | Request | Overlay subtitles for comic books. |
| [#169](https://github.com/kanryu/quickviewer/issues/169) | Request | **Navigation → Shuffle folder** now works outside slideshows. `shuffleFolder` checks that turning it off restores the sort order and keeps the selected image. Command-line selection remains open. |
| [#195](https://github.com/kanryu/quickviewer/issues/195) | Request | Choose settings and cache roots for custom portable installations. See [profile selection](../HowToBuild.md). |
| [#196](https://github.com/kanryu/quickviewer/issues/196) | Request | Reverse the page bar direction. |

## Platform-specific issues

These reports need a native macOS or Linux build, test environment or release.

| Issue | Outcome | Behavior and evidence |
| --- | --- | --- |
| [#84](https://github.com/kanryu/quickviewer/issues/84) | Not reproduced | `languageMenu` switches to Spanish and checks the application menu, the standard Qt Cancel button and the switch back to English. Run against SDK and staged catalogs. Native macOS menu localization remains unverified. |
| [#85](https://github.com/kanryu/quickviewer/issues/85) | Platform | The report attributes transient artifacts to the macOS fullscreen desktop transition. Check resize effects on Windows separately. |
| [#89](https://github.com/kanryu/quickviewer/issues/89) | Legacy | The report concerns optional Qt 5 OpenGL and Linux packaging. The Windows build uses Qt 6 widgets and CPU filters. |
| [#120](https://github.com/kanryu/quickviewer/issues/120) | Platform | Linux p7zip API and lib7zip sample build failures. The Windows build now uses [libarchive](archive-reader.md). |
| [#130](https://github.com/kanryu/quickviewer/issues/130) | Platform | AppImage release availability on Linux. |
| [#157](https://github.com/kanryu/quickviewer/issues/157) | Platform | Distribute macOS binaries. |
| [#199](https://github.com/kanryu/quickviewer/issues/199) | Platform | Distribute macOS builds. |

## Closed / won't do issues

These reports are fixed, already supported, intentional or could not be reproduced on Windows.

| Issue | Outcome | Behavior and evidence |
| --- | --- | --- |
| [#32](https://github.com/kanryu/quickviewer/issues/32) | Fixed | The easyexif [build patch](../easyexif/signed-rationals.patch) reads signed shutter speed and exposure bias. `cameraFields` also verifies tagged distance, bit depth and 35 mm focal length, which already worked. Additional metadata families and RAW readers remain requests. |
| [#65](https://github.com/kanryu/quickviewer/issues/65) | Not reproduced | `exifShortcut` remaps Ctrl+E and exercises it with view and folder focus and in full screen. The EXIF action itself needed the repair under [#178](https://github.com/kanryu/quickviewer/issues/178). |
| [#68](https://github.com/kanryu/quickviewer/issues/68) | Implemented | Use **File → Copy to** or **Move to → Configure destinations…** to set up to eight folders. The same menus appear on the image context menu. Assign separate copy and move shortcuts in **Key Config**. Regular files keep their original names unless a duplicate needs a numbered suffix. `fileDestinations` and `unavailableDestination` check collisions, changed files and missing folders. |
| [#72](https://github.com/kanryu/quickviewer/issues/72) | Design | Qt-style separators in the folder pane are cosmetic. Check filesystem operations separately. |
| [#78](https://github.com/kanryu/quickviewer/issues/78) | Not reproduced | `archiveCatalog` indexed a solid 7z alongside an unreadable archive, checked the cover and opened the book in the folder pane. No original failing book was supplied. |
| [#79](https://github.com/kanryu/quickviewer/issues/79) | Not reproduced | `mismatchedExtension` opened GIF, TIFF and PNG files named as JPEG, verified the second animated frame and navigated onward. |
| [#87](https://github.com/kanryu/quickviewer/issues/87) | Fixed | Help opens the fork’s [plain-text release history](https://raw.githubusercontent.com/juhaase/quickviewer/master/CHANGELOG.md). `versionHelp` captures the destination locally. The old upstream page depended on scripts. |
| [#94](https://github.com/kanryu/quickviewer/issues/94) | Design | A multi-file drop opens the first item in its volume. A selection-only collection is a separate feature. |
| [#95](https://github.com/kanryu/quickviewer/issues/95) | Implemented | **Image → Fit mode → Fit to height** centers wide images and allows horizontal panning. `zoomControls:height` checks the shortcut, equal cropping, scrolling and resizing. |
| [#96](https://github.com/kanryu/quickviewer/issues/96) | Implemented | Hover over the page bar to preview the filename, position and image. `thumbnailBrowsing` checks rapid changes and both reading directions. |
| [#98](https://github.com/kanryu/quickviewer/issues/98) | Implemented | Both **Scaling** menus explain all six visible filters, including Lanczos3 and EWA LanczosSharp. `scalingChoices` checks their tooltips. |
| [#109](https://github.com/kanryu/quickviewer/issues/109) | Fixed | Correct the Chinese pointer-scroll label and remember the text translation preference, retaining binary translations when no text catalog exists. `chineseZoomLabel`, `missingTextCatalog` and `relaunch:text-translation` cover both labels and the preference. `zoomControls:wheel` zooms both ways with Ctrl and right-button modifiers when pointer scrolling is disabled. |
| [#112](https://github.com/kanryu/quickviewer/issues/112) | Fixed | Copy File provides native path text and a local file URL. Ctrl+Shift+C now runs Copy as path and copies quoted text. `copyDisplayedFile` verifies both with Unicode, spaces, `%` and `#`. Archive members copy as text only. |
| [#115](https://github.com/kanryu/quickviewer/issues/115) | Fixed | `copyDisplayedFile` verifies the same shortcut supplies a usable file URL with escaped reserved characters. Explorer paste on a real desktop remains a manual check. Drag-out is a separate request. |
| [#122](https://github.com/kanryu/quickviewer/issues/122) | Fixed | Keep the center relative to the actual page bounds when scrollbars appear. `zoomControls:center` zooms from fit, pans off center and checks the same point through four more zooms. |
| [#123](https://github.com/kanryu/quickviewer/issues/123) | Fixed | Fit to Window and Fit to Width enter fitting in one click. **Image → Zoom on image change** keeps the current zoom by default or returns to the selected fit mode or 100%. `zoomControls:fit` and `browsingOptions` cover manual zoom and page changes. |
| [#125](https://github.com/kanryu/quickviewer/issues/125) | Fixed | Elide against the status label’s actual width and refresh on resize. `zoomControls:elide` compares the displayed text to the font metrics at three widths. |
| [#126](https://github.com/kanryu/quickviewer/issues/126) | Fixed | Refresh the displayed scale even when scroll ranges do not change. `zoomControls:percent` checks a 60 × 45 image at 100%, 150%, 200% and back to fit. |
| [#127](https://github.com/kanryu/quickviewer/issues/127) | Fixed | Set the initial window flags without showing the default size. `relaunch` observes the first show in new processes for both restored and maximized windows. |
| [#128](https://github.com/kanryu/quickviewer/issues/128) | Available | AVIF support ships through libheif and dav1d. The HEIF suite and the [packaged runtime test](../scripts/test-package-windows.ps1) read AVIF. |
| [#132](https://github.com/kanryu/quickviewer/issues/132) | Not reproduced | `deleteLastPage` canceled the Delete prompt, then confirmed Shift+Delete on the last and only generated images. The preceding image and then the empty view appeared. The real Recycle Bin was left alone. |
| [#133](https://github.com/kanryu/quickviewer/issues/133) | Not reproduced | `mismatchedExtension` decoded WebP named as JPEG and navigated past unsupported data. WebM playback is outside the image format list. No original video was used. |
| [#134](https://github.com/kanryu/quickviewer/issues/134) | Design | With pointer following off, ordinary wheel events pan a scrollable image. Changing the priority of custom bindings is a request. |
| [#136](https://github.com/kanryu/quickviewer/issues/136) | Implemented | **View → Thumbnail grid…** shows the current folder or archive in page order. Click or press Enter to open a page and Escape to cancel. `thumbnailBrowsing` and `archiveThumbnails` check on-demand loading, reordering and live changes. |
| [#137](https://github.com/kanryu/quickviewer/issues/137) | Verified | The panel layout gives extra space to the page. `relaunch` restores a 235 px folder pane with both save-width and restore-state options on, then checks the width again after maximizing and across two more starts. |
| [#139](https://github.com/kanryu/quickviewer/issues/139) | Implemented | **View → Hide folder pane in full screen** restores the pane and its width on exit. `followFolderSelection` checks reopening and explicitly closing the pane too. |
| [#140](https://github.com/kanryu/quickviewer/issues/140) | Fixed | Keep zoom, rotation and the scroll range in original pixels when the decoder limits the raster. `largePage:portrait` checks a generated 3000 × 4484 JPEG, a 1024 px limit and 100% viewing. Full-resolution loading remains optional. |
| [#144](https://github.com/kanryu/quickviewer/issues/144) | Not reproduced | `cachedSortOrder` chose modified time without a volume and in a CBZ. `folderPaneChanges` used the folder pane’s date sort. `liveSizeOrder` exercises reordering after a file changes. |
| [#146](https://github.com/kanryu/quickviewer/issues/146) | Fixed | Apply the reader’s orientation before caching. `cameraOrientation` checks all four displayed corners and the aspect ratio for all eight tags, including 180° and reflections. |
| [#147](https://github.com/kanryu/quickviewer/issues/147) | Fixed | Use the original aspect ratio and constrain fitting in both axes. `largePage:landscape` checks a generated 7360 × 4700 JPEG with bilinear, nearest, bicubic, Lanczos and hybrid rendering. `resizeAspect` checks a wide image against a width-limited cache request. |
| [#148](https://github.com/kanryu/quickviewer/issues/148) | Design | When the image is scrollable and pointer following is off, arrow keys scroll it. Configurable scrolling bindings would change that policy. |
| [#151](https://github.com/kanryu/quickviewer/issues/151) | Not reproduced | `archiveNavigation:zip` traversed twelve pages in spreads and singles, including a six-second pause before reversing. The old idle-close timer is disabled in this fork. |
| [#152](https://github.com/kanryu/quickviewer/issues/152) | Not reproduced | `cachedSortOrder`, `archiveNavigation` and `catalogNavigation` open a multi-page folder, CBZ and 7z books, including one from a filtered catalog. Descending order paints the last page first and advances correctly. |
| [#153](https://github.com/kanryu/quickviewer/issues/153) | Fixed | Reproduced the missing executable at `windeployqt` during a shadow-build `nmake install`. The full MSVC x64 Release target now calls the same [packager](../scripts/package-windows.ps1) as the command line. The [install regression](verification.md#packaged-runtime) produced a working installer without a manual copy. |
| [#154](https://github.com/kanryu/quickviewer/issues/154) | Not reproduced | `fileDialogFormats` and the viewer’s `imageFilters` inventory match across the Windows source build and the packaged viewer. The reporter traced their Qt 5 slowdown to the external RAW plugin. This fork ships that plugin in neither build. A RAW speed comparison would require it. |
| [#155](https://github.com/kanryu/quickviewer/issues/155) | Fixed | The folder pane now refreshes after a deletion, preserving a surviving selection without reopening it. `folderPaneChanges` checks removal, insertion and random slideshow navigation. `deleteLastPage` and `removedBeforeNotification` check UI and external deletions. |
| [#160](https://github.com/kanryu/quickviewer/issues/160) | Not reproduced | `relaunch` restarts with a restored window and checks both menu state and wheel navigation for descending time and size orders against files with a different name order. |
| [#162](https://github.com/kanryu/quickviewer/issues/162) | Implemented | **View → Hide scroll bars in windowed mode** preserves panning. `browsingOptions` checks the setting independently of full screen. |
| [#172](https://github.com/kanryu/quickviewer/issues/172) | Not reproduced | `linkedFolders` opened local and NTFS junction paths with bicubic and Lanczos 3 and 4 selected. The reported long delay did not occur. This host used a directory junction. Recursively indexing its parent did duplicate books, now fixed. |
| [#173](https://github.com/kanryu/quickviewer/issues/173) | Not reproduced | `archiveNavigation:zip` used full screen, Y, four Space turns and Y again. Both page colors and the final single page matched. |
| [#177](https://github.com/kanryu/quickviewer/issues/177) | Implemented | The folder pane follows the visible image after paint without taking focus or reopening the file. `followFolderSelection` checks direct opens, page turns and returning from full screen. |
| [#178](https://github.com/kanryu/quickviewer/issues/178) | Fixed | Recognize JPEG metadata without optional size tags. Toggle the pane, reset its action when no metadata is available and clear stale copy text. See `exifWithoutDimensions`, `exifShortcut` and `exif`. |
| [#189](https://github.com/kanryu/quickviewer/issues/189) | Not reproduced | `recursiveSwitch` traverses 32 levels, then switches roots six times with opens pending. `liveNestedFolder` adds and removes images under an active recursive view. See the separate lifetime fixes in the repair log. |
