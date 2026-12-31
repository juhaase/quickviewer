# Windows verification

Use PowerShell 7.2 or newer in a Qt 6 MSVC x64 developer shell. Check
`Get-Command cmake.exe, ninja.exe, cl.exe, qtpaths.exe` before building. Use the same
kit and configuration to build QuickViewer and its tests. Follow the
[setup instructions](../HowToBuild.md) for the submodules, SDKs and samples.
Use PowerShell 7.4 or newer for dependency setup. Run the
[archive SDK installer](../scripts/install-libarchive.ps1) before configuring
and use the HEIF installer's `-WithTestImages` option. On first run the
[fixture script](../scripts/prepare-archive-fixtures.ps1) caches pinned
test books in `build/downloads/archive-tests`. It also uses Windows tar
and makecab. The [archive tests](archive-reader.md) compare image contents,
metadata, cache behavior, open failures, handle release and rename on Windows.

## Clean builds

From the repository root, choose unused shadow directories. The runner
refuses to overwrite a build with `-Build`. Omit that switch to test an
existing build. After changing application sources, use `-Rebuild` to run
`cmake --build` before the tests. Ninja refreshes the build rules as needed.
Keep the same kit, configuration and codec options. Set `-Jobs` to limit
concurrent build jobs. Use `-ViewerChecks` to exercise the widgets, catalog
and single-instance behavior without timed workloads. This is also the
default CTest entry on Windows. Reserve `-ViewerRuns` for the separate
[measurement procedure](#measurement-protocol).

```powershell
& ./scripts/test-windows.ps1 -BuildDir build/verify-release -Build -ViewerChecks
& ./scripts/test-windows.ps1 -BuildDir build/verify-debug -Build -Configuration Debug
& ./scripts/test-windows.ps1 -BuildDir build/verify-minimal -Build -WithoutCodecs
& ./scripts/test-windows.ps1 -BuildDir build/verify-jxl -Build -WithoutHeif
& ./scripts/test-windows.ps1 -BuildDir build/verify-heif -Build -WithoutJxl
```

The default verifies all three Qt Test projects. For each enabled codec,
a clean build first checks that CMake rejects a missing SDK and names it
in the error. The `missing-*` commands must have nonzero exit codes and
the diagnostic in `expectedError`. The real configuration must succeed.

The switches pass [explicit exclusions](../HowToBuild.md#image-codecs)
to CMake. The minimal build rejects unexpected JXL and HEIF plugins and
records the two excluded suites as intentional skips. It still runs the archive tests.
The two single-plugin builds verify independent selection. The loader suite
checks the enabled and disabled extensions against Qt's live format list and
the application filter. Pass the same switches when retesting a build.
With a configured MSVC redist, CMake also copies the matching CRT into
`bin/`. The runner places a copy beside each test executable, including
the additional Debug CRT for Debug builds. Windows can select an older
system library before directories on PATH. Keep Debug files out of packages.
The ZIP fixtures exercise both UTF-8 and untagged Japanese filenames. On
Windows, the latter use the host OEM code page. A successful extraction
does not guarantee Japanese text displays correctly on a non-Japanese host.

## Packaged runtime

For the [#153 regression](https://github.com/kanryu/quickviewer/issues/153),
finish a clean full MSVC x64 Release build, then run
`cmake --build build/verify-release --target package-windows` from the repository root. Use an empty output location without a
pre-existing portable tree. Expect a new `package-*/QuickViewer` stage
and an installer under `dist` with no manual file copies. Continue with
the stage and installer checks below.

After [packaging](../HowToBuild.md#windows-x64-installer), give the runner
the exact staged directory containing `QuickViewer.exe`. For example, when
there is a single staging directory in the release build, run

```powershell
$stage = Get-Item build/verify-release/package-*/QuickViewer
if (@($stage).Count -ne 1) { throw 'Select exactly one stage' }
& ./scripts/test-windows.ps1 -BuildDir build/verify-release -RuntimeDir $stage.FullName
```

The test process searches the selected runtime first. It verifies the loaded
paths of both archive readers, the viewer's image plugins and their primary codec DLLs.
The test executables still use Qt Test from the SDK. To check the installer
itself, use PowerShell 7.4 or newer and 7-Zip (or pass `-SevenZip`).

```powershell
$setup = Get-Item build/verify-release/dist/*-setup.exe
if (@($setup).Count -ne 1) { throw 'Select exactly one installer' }
& ./scripts/test-package-windows.ps1 -Stage $stage.FullName -Installer $setup.FullName
```

This extracts the NSIS payload to `build/package-checks/<timestamp>/`. It
compares every file with the stage, checks x64 PE headers and writes hashes,
versions and loaded module paths to `package.json`. It opens HEIC, AVIF,
JPEG XL, ZIP, solid RAR4, CBR and compressed TAR in the real viewer. It checks their names and sizes
in the window title and waits for clean shutdown. The child uses the Windows
platform plugin, a private profile and only Windows directories on PATH.
The JPEG XL sample is the tiny lossless test image embedded in the repository.
The [archive checks](../scripts/archive-checks.ps1) inspect the generated
link inputs, static library members, DLL imports and packaged files. The
test also rejects obsolete modules loaded from anywhere.

Run the production NSIS file macros against a clean directory and, when
available, previously published installers identified by their hashes.
Pass the paths of any verified local installers in `$previous`. Omit
`-PreviousInstaller` to exercise just the clean case.

```powershell
$previous = @('build/rel130/dist/QuickViewer-1.3.0-windows-x64-setup.exe')
& ./scripts/test-viewer-files.ps1 -Stage $stage.FullName -PreviousInstaller $previous
```

This checks installed hashes, removal of obsolete archive files, the
generated uninstall file list, and preservation of settings, reading
progress, catalog data and unrelated files. Results are in
`build/file-checks/<timestamp>/files.json`. These isolated tests skip
system registration, elevation, profile selection and shortcuts. Repeat the
[installer scenarios](../plans/modernization.md#6-validate-and-prepare-a-release)
on a disposable Windows system before releasing.

## Viewer smoke tests

Use `-ViewerChecks` for functional checks. This prepares the same fixtures
and captures, leaves out repeated measurements and reports timing-only tests
as skipped. The measurement reader rejects functional receipts.

Pass `-ViewerRuns 1` for one measured run or use a larger count to stress navigation
and catalog creation. For example, after the Release build above, run

```powershell
& ./scripts/test-windows.ps1 -BuildDir build/verify-release -ViewerRuns 5
```

CMake builds the [viewer sources](../QuickViewer/CMakeLists.txt) with `QV_VERIFY` as a separate
`tst_viewer.exe`. The shipped binary has no test driver. Each run gets an
empty portable profile, a copy of the stock catalog and a Qt offscreen window.
It saves screenshots, action shortcuts, an XML report and raw measurements in
`viewer-<n>/`. The screenshots characterize the Qt widgets on the offscreen
platform. Native title bars and monitor changes need a separate Windows check.

The [test fixture](../qvtest/tst_viewer.h) declares the running order.
Add each case there and put its implementation in the matching file
under [qvtest/viewer](../qvtest/viewer/). Keep data rows beside their
case. The [driver](../qvtest/tst_viewer.cpp) creates fixtures before the
cases run and writes the final report. Use the fixture's `liveFolders`
directory for books that the viewer can still be watching at the end of
a case. The [workloads](../qvtest/viewer/workloads.cpp) use the same
driver. Keep timing-only cases out of `-ViewerChecks`.

The live folder tests use temporary directories. They check in-place edits,
atomic replacements, partial writes, sorting, two-page spreads, nested
folders, bulk moves, switching folders and empty folders that fill again.
They also navigate to a removed image before its notification arrives.
When `-WorkloadDir` contains at least two JPEG XL images, the empty-folder
test replaces the first image with the second using temporary copies.

Each invocation with viewer trials also runs an isolated `viewer-routing-1`
trial. Only the routing profiles enable single-instance mode. The driver
and its client share a fresh pipe name through a process-local `USERNAME`.
Copies of the real viewer forward an absolute Unicode path and a relative
filename from a different working directory. During the relative file
request, another client asks to raise the window. All clients must exit
normally. The receiver must announce the new folder before painting its
pages, display both requested images and release the global image workers
while waiting for another launch. A page timeout saves
`unexpected-page.png` alongside the XML log. To stress the handoff, set
`-ViewerRuns 1 -RoutingRuns 30`. Routing trials use separate profiles and
are excluded from the measurement summary. The regular trial also checks
that a pending file open cannot supersede a later cache hit.

The driver checks the language menu with the deployed catalogs when testing
a package, or the repository catalogs in a developer build. It also checks
the association dialog's choices with file-backed settings. These tests
leave the user's registry and default apps alone.

The driver generates its own images from geometric shapes, solid colors,
EXIF fields and a two-frame GIF. The fixtures can be recreated and shared
with the tests. Checks include dimensions, color, rotation, transparency,
animation, Unicode filenames, malformed input, rapid page changes, zoom,
dual view, fullscreen, repeated EXIF closure and persisted reading positions.
The [fit mode checks](../qvtest/viewer/rendering.cpp) bind temporary keys,
verify a centered height fit and switch between tagged and untagged images.
The [resolution checks](../qvtest/viewer/decoding.cpp) cover JPEG EXIF and
JFIF, PNG, BMP, TIFF byte order and WebP metadata. The
[restart checks](../qvtest/viewer/profiles.cpp) open a small image directly
in fullscreen at 100% and 150% display scaling. With enlargement disabled,
Fit to width must keep the original pixel dimensions and center the image.
A separate launch checks Fit to window. The print-size test uses a one-inch
square with unequal horizontal and vertical resolutions at 150% scaling.
It measures the transformed page in screen pixels and verifies that the
next session restores the selected height fit.

The catalog regression queues twelve distinct covers on three threads and
checks each thumbnail against its own directory. The Debug build also
checks the order in which the dialog connects its watcher and starts the
worker. Wait for the completion signal before checking for late catalog
notifications. The [Phase 2 checks](phase2.md#diagnostics-and-repeated-operation)
cover retries, interruptions and shutdown with work outstanding.

Do not copy personal images into the fixture tree. The HEIF downloads stay
in the local build and retain the upstream terms listed by their source
projects.

| Fixture source | Expected result |
| --- | --- |
| [Viewer driver](../qvtest/tst_viewer.cpp), generated for these tests | Twenty distinct pages, JPEG orientation 6, invalid truncated JPEG, sRGB PNG, 4096 × 3072 half-transparent PNG, BMP, TIFF and WebP color checks, SVG and compressed SVG, two animated frames |
| Same driver, generated bitmaps | A 16 × 16 tile in PBM, PGM, PPM, WBMP, XBM, XPM, ICO, CUR and ICNS, plus red and green TGA pixels |
| [Archive tests](../qvtest/tst_fileloadertest.cpp) and existing [ZIPs](../qvtest/data/) | Exact names and payload checks for Deflate and Deflate64, repeated nonsequential reads from a solid archive |
| [pages.7z](../qvtest/data/pages.7z) and [pages.cbz](../qvtest/data/pages.cbz), generated here | Twelve numbered 24-bit BMPs under `chapter 1/`, with the viewer driver's page colors, increasing sizes and decreasing timestamps. Page 2 in the solid archive is dated 2020-06-11 12:00 UTC. |
| [Embedded JPEG XL](../qvtest/tst_jpegxl.cpp), generated with cjxl | Known pixels and frames, malformed or oversized inputs rejected |
| [Downloaded HEIF samples](../scripts/install-libheif.ps1) | Pinned upstream inputs for [still, animation, color, orientation and limit checks](../qvtest/tst_heif.cpp) |

For an extra six-second pause before navigating back through the CBZ,
set `$env:QV_TEST_IDLE_ARCHIVE = '1'` for the viewer run.

Generated test content can be redistributed with this project. The inherited
archive fixtures remain in their original location. Keep downloaded images
and private workloads local. The run record hashes the files and generated
fixtures. The test sources at the recorded revision identify embedded bytes.

## Measurement protocol

Use the same Release kit, power settings, storage, display settings and
workload for both builds unless one of these is the change under test.
For example, run a first launch followed by five repetitions in new processes.

```powershell
& ./scripts/test-windows.ps1 -BuildDir build/verify-release -ViewerRuns 6 -NavigationCycles 10
$runDir = (Get-ChildItem build/verify-release/runs -Directory | Sort-Object Name -Descending | Select-Object -First 1).FullName
& ./scripts/measure-viewer.ps1 -RunDir $runDir | Format-Table
```

An optional `-WorkloadDir` adds a **local folder of images only** for decoding.
Every top-level file is read and hashed. The tool records its name but does
not copy it into the project or modify it. Use a separate ignored folder for
private workloads. To compare lossless JXL with PNG, put matched pairs in
that folder and check the normalized pixel hashes in each `viewer.json`.

- Each launch starts with a unique portable profile and a fixed 600×900 image.
  `startup.elapsedMs` runs from process creation to the first verified display.
  The first launch is reported separately from repeats. Windows may cache
  files between processes. Label a cold OS-cache test only after a controlled
  cold start. The runner does not flush the system cache.
- A cycle turns 19 pages forward and 19 back. Timing ends at a processed
  viewport paint with the expected color. The viewer also tests nonsequential
  slider jumps and an eight-page burst. Cache readiness counts already
  completed page requests before scheduling. Intermediate paints can include
  the preceding frame. Offscreen times exclude display scanout.
- The decode table separates reads (including extraction for the ZIP member),
  Qt decoding with orientation, conversion to 8-bit sRGB/ARGB and a reference
  smooth scale. Conversion may be a no-op. Each row has a normalized pixel
  digest. The GIF alternates at 100 ms per frame. Raw frame intervals expose
  stalls and repeats. The driver also times zoom and window resizing.
- Catalog measurements cover twelve indexed books, event-loop gaps and
  cancellation of a second request. `firstProgressMs` marks the first text
  notification. The reader also uses that name for older `firstCoverMs`
  entries, which could occur before any thumbnail existed. `firstThumbnailMs`
  measures from starting the request through the first successful decode of
  a thumbnail retrieved from the completed catalog. It excludes painting.
  Older logs have no direct observation of this event. The runner samples
  thread counts at 100 ms intervals. CPU time, working set and handle counts
  are process snapshots, including one after closing the windows. Use
  `-NavigationCycles 100` for a longer session.
- The reader reports per-run sample counts, median, nearest-rank p95 and range.
  It rejects failed runs and inconsistent decoded pixels within a run. Compare
  matching input hashes and check cross-build pixel changes explicitly.
  Alternate the order of baseline and candidate for at least five pairs.
  Check host CPU load and the spread before drawing conclusions. Repeat
  ambiguous results on a quieter system. Never use Debug timings for speed claims.

The timed viewer saves `opening.png` immediately after the requested pixels
appear. Controls can still be waiting for the folder index. It saves
`viewer.png` with the settled controls on returning to the first page.
The functional driver also compares the preview and indexed viewport
pixel for pixel. When a Direct3D comparison runs, `beforeGpuCheck` and
`afterGpuCheck` give working set, peak working set and handle counts
around the forced device test. Use the browsing samples for steady turns.

To compare a candidate with a previous successful run, pass the run directory
as `-ReferenceRun`. Use trusted local runs. Keep the referenced runtime and Qt
kit in place. Use the same `-WorkloadDir` for both if one was supplied.

```powershell
& ./scripts/test-windows.ps1 -BuildDir build/candidate -ViewerRuns 6 -NavigationCycles 10 `
    -ReferenceRun $runDir
```

The runner verifies the saved driver, runtime hashes, input files, kit
version and workload settings before replay. It uses each build's own Qt
and plugins, copies fresh profiles and alternates the order in each pair.
Read the candidate's new run with `measure-viewer.ps1`. Compare `repeat.*`
with `reference.repeat.*` and review any warnings about differences in
decoded pixels. The two `first.*` sets include warm-up costs.

### Profiling a change

For a breakdown of the time spent in page selection, painting, catalog
indexing and decoding, use a separate Release build with `-ProfileViewer`.
The [profiling driver](../qvtest/viewer/profiling.cpp) runs the common
navigation, view, animation, decode and catalog workloads, then opens the
CBZ and 7z fixtures, scales large opaque and translucent images, and tests
parallel image decoding. The normal viewer and test builds omit the probes.

```powershell
& ./scripts/test-windows.ps1 -BuildDir build/probe -Build -ProfileViewer -ViewerChecks
# Run only after background tasks have been paused.
& ./scripts/test-windows.ps1 -BuildDir build/probe -ProfileViewer -ViewerRuns 6 -NavigationCycles 10
$probe = (Get-ChildItem build/probe/runs -Directory | Sort-Object Name -Descending | Select-Object -First 1).FullName
& ./scripts/measure-viewer.ps1 -RunDir $probe | Where-Object Metric -Like 'repeat.trace.turns.*.meanUs'
```

Each `viewer.json` stores `stages.<interval>.<stage>` with call count,
total and maximum nanoseconds and peak simultaneous calls. The reader
projects totals and maxima in milliseconds and per-launch averages in
microseconds. Nested work and simultaneous workers overlap. Do not sum
those durations. A worker crossing a boundary counts in the interval
where it finishes. `turns` includes both directions, `navigation` covers
the final burst, `index` ends after fetching covers and `catalog` includes
cancellation. Paint, layout and queued events include work triggered
by the test's own pixel checks. `turns/`, `batch/` and `scale/` rows use
milliseconds.

To measure folder comparison, use a profiling build with
`-ProfileViewer -ProfileFocus Comparison -ViewerRuns 5`. The driver generates
1800 × 2520 images, opens a JPEG pair, waits 750 ms for read-ahead, steps
forward eight pairs and back, then opens a JPEG and PNG together. The
timer starts after listing the folders. The offscreen viewport reports the
first paint showing either original, both originals and the complete row
with the normalized difference. A paint may satisfy multiple stages.
In `measure-viewer.ps1`, see `comparisonMs/{open,forward,reverse,mixed}/{first,both,complete}`.
`differenceMs/<mode>` measures subtraction separately for all four modes
on decoded images. These samples exclude display and file I/O.

For folder navigation, `paintMs/open`, `paintMs/forward` and
`paintMs/reverse` stop at the first completed viewport paint of the requested
file. They share the original timer with `openMs`, `forwardMs` and
`reverseMs`, which include the rest of that event-loop pass. The driver
checks that the paint precedes the original sample, then verifies the page
color as before. Use the original metrics to compare with older drivers.
The separate `singleTurns` interval measures ten turns each way, starting
each request after the preceding page's slider has caught up. It reports
`singlePaintMs/` and `singleMs/` for the same two endpoints. The wait for
controls falls outside both measurements. The `idleTurns` interval repeats
the requests after another 30 ms of event processing before each request,
with the `idle-` prefix on each direction.

The separate `scrollMs/` and `scrollPaintMs/` intervals measure 47 turns
forward and 47 in reverse in a 64-file folder. Only the opening window
gets a chance to fill before the test starts. Each requested filename and
displayed color must agree. `scrollReady/` counts how many of the 47 pages
in each direction were already decoded on arrival. The driver uses the
same 20 test images under different filenames and reverses before reaching
the end of the folder.

Add `-WorkloadDir` for the optional local PNG and JXL workload. After
the parallel decode test, `book-png` and `book-jxl` trace the association
worker opening the first file of that type. `firstPage/`, `twoPages/` and
`book/` give elapsed milliseconds to the requested page, the next page
(if present) and up to six consecutive pages in the folder, wrapping at
the end. These measure page availability in the cache, before painting.

`-LargeStartup` uses a generated 2980 × 4160 PNG for the initial launch
in a profiling run. Use the same switch on both sides. The normal launch
continues to use the 600 × 900 fixture. The input hash is checked.

The `archiveMs/` rows measure ten parallel batches of twelve member
reads per launch, verified byte for byte against the serial reader.
`cacheMiB/` measures the working-set increase from eight full-size
4096 × 3072 pages before and after saving the current position in an
inactive volume. `leaveMs/spread` measures just the synchronous work on
switching away, before worker cleanup. `resumeMs/spread` measures access to
the saved page and its neighbor, checking their pixel values and cache
keys. The test waits for further prefetch only after sampling that time.

Use the same mode for both sides of `-ReferenceRun`. Use `-ByTrial` with
the reader in either mode to report each launch separately. For example,
`reference.2.forwardMs` and `2.forwardMs` are the first repeat pair.
Keep the full driver for acceptance checks and end-to-end comparisons.

### Scaling filter checks

`-ViewerChecks` covers both Scaling menus, shortcuts and profile migration.
Check the visible order and labels, then exercise the hidden actions through
their original shortcut IDs. In the background zoom check, turn previews off
and zoom twice before processing events. Expect the previous page bounds
and scroll area until the final raster is ready. Turn previews back on and
check that the scale changes immediately.
The checks in [filters.cpp](../qvtest/viewer/filters.cpp) compare the
production resamplers with independent calculations on small patterns.

- MKS uses the quadratic Magic Kernel and the seven coefficients in
  [equation 35 of Costella’s paper](https://johncostella.com/magic/mks.pdf#page=7).
  The [sharpening pass operates on the output grid](https://johncostella.com/magic/)
  in both directions. Check the impulse response against separate passes.
- The EWA kernels use the [libplacebo preset parameters](https://github.com/haasn/libplacebo/blob/master/src/filters.c).
  LanczosSharp uses a windowed Jinc. RobidouxSharp uses a radial cubic.
  Compare quantized squared distances against direct double-precision
  weights, including unequal horizontal and vertical ratios.
- Box / Area integrates exact fractional overlaps. A 3-to-2 reduction of
  levels 0, 120 and 240 gives 40 and 200. Whole-number enlargement repeats
  pixels. Check transparency without bleeding hidden colors into the result.

The numerical checks allow one level in opaque channels and two in
premultiplied channels. The original integer Direct3D filters must match
CPU output exactly for the same input and target. [Rendering checks](../qvtest/viewer/rendering.cpp)
exercise fresh pages, a reused upload and switching between one-pass
and two-pass filters. A machine without suitable graphics hardware can
still run the CPU checks.

#### Sigmoidal upscaling

With the toggle enabled, enlarge a gray step from 45 to 210 by 4×.
Check both extremes against the double-precision preview, including
the reversed edge and a constant near-black channel. Check tiny images,
transparent edges and unchanged pixels for reductions, mixed-axis scaling,
1:1 and other filters. A late background result must leave the current
selection intact. The viewer always applies the curve for EWA LanczosSharp
enlargements, including profiles that disabled it. Check the optional
curve with ordinary Lanczos3. At the kernel level, switching the curve
off and back on must reuse the uploaded source.

The [shared curve](../zimg/sigmoid.h) converts sRGB to linear light and
applies the inverse normalized logistic curve with slope 6.5 and midpoint
0.5. Filter premultiplied colors and opacity, then unpremultiply before
applying the forward curve and encoding sRGB. CPU workers use a small
ring of source rows. The [compute shaders](../zimg/resize.hlsl) share
converted EWA samples within each workgroup. Lanczos 3 keeps its two
axes and stores signed half floats between them. Neither path adds a
full-frame conversion pass. For these floating-point paths, compare
premultiplied CPU and GPU channels within two byte levels.

#### Viewport checks

`windowFilters` compares full renders with crops at the same scale on
opaque and transparent patterns. It exercises fractional zoom, single
columns, corner crops and internal edges. The Direct3D checks compare
offset EWA and sigmoid Lanczos3 windows with the matching portion of
a full GPU output, including a one-pixel strip.

`viewportPans` paints the scene at a sequence of overlapping and disjoint
positions, including reversals and rotation. `zoomControls:viewport`
checks actual viewport captures after rapid zoom changes with quick
previews on and off. Both compare visible pixels with full-image output.
Run `-ViewerChecks` in the normal and CPU-only configurations.

#### Viewport results on Windows

The Windows builds at `9778db1` use Qt 6.12.1. The Release check
(`20261230T1211533542763Z`) passed the full-image comparisons above,
including rotated pan reversals. The existing viewer, dual-page and
EXIF screenshots matched `8528603`. The two profiling builds passed
the functional checks with Direct3D (`20261230T1211156226480Z`) and
without it (`20261230T1213046508206Z`). The combined HEIF and JXL
package passed isolated verification (`20261230T1214188427560Z`).

The window applies to manual single-page zoom when the full output
has at least 1,048,576 pixels and the padded view covers at most half.
It extends each side by one eighth of the visible dimension, clamped
to 64–384 pixels. Separable filters keep the full raster if they cannot
align a crop within 16 output pixels. EWA and Box / Area support
arbitrary enlargement ratios. When panning outruns the margin, painting
waits for complete coverage. This can delay a frame on a large jump.

In the paired comparison, Gigapixel shared the machine with the
RTX 4090 build. The first Direct3D run (`20261230T1208014926646Z`)
exposed a regression at 2× with ordinary Lanczos3. Cropping the source
lost GPU texture reuse. The revised path slices the two GPU weight
tables and retains the original upload. A rapid-pan check also caught
a one-level color difference when a strip switched to the CPU during
GPU activity. Regional GPU work now waits for the device lock.

The table reports repeat-launch medians in milliseconds for **full
image / padded window / pan refill**. See the [viewport workload](#first-paint-and-scaling)
for image and display sizes. The Direct3D figures below predate the
Lanczos3 upload fix. The CPU-only path is unchanged
(`20261230T1208237158311Z`). These are raster times. A pan within
a cached full image needs no refill.

| Filter | Zoom | Direct3D enabled, before Lanczos3 fix | CPU only |
| --- | ---: | ---: | ---: |
| 2D Lanczos3 | 2x | 6.151 / 3.333 / 2.242 | 44.800 / 12.867 / 2.871 |
| 2D Lanczos3 | 4x | 16.961 / 5.378 / 5.732 | 162.638 / 48.910 / 10.794 |
| 2D Lanczos3 | 6x | 369.889 / 10.776 / 11.084 | 250.590 / 68.236 / 15.116 |
| Lanczos3 | 2x | 3.545 / 4.087 / 2.150 | 7.267 / 3.854 / 1.837 |
| Lanczos3 | 4x | 24.843 / 14.362 / 6.758 | 21.190 / 11.844 / 5.120 |
| Lanczos3 | 6x | 68.050 / 37.435 / 18.856 | 34.719 / 18.306 / 9.555 |
| Bicubic | 2x | 9.448 / 4.996 / 2.772 | 8.717 / 3.711 / 1.866 |
| Bicubic | 4x | 27.802 / 14.845 / 6.756 | 34.269 / 19.341 / 10.097 |
| Bicubic | 6x | 42.281 / 20.129 / 9.791 | 41.276 / 20.147 / 10.876 |
| Box / Area | 2x | 1.224 / 0.753 / 0.714 | 0.951 / 0.516 / 0.514 |
| Box / Area | 4x | 3.667 / 1.128 / 1.194 | 3.945 / 1.103 / 1.271 |
| Box / Area | 6x | 6.589 / 1.967 / 1.940 | 6.838 / 2.017 / 2.004 |

Full 6× 2D Lanczos3 exceeded the 192 MiB GPU texture budget and ran on
the CPU. The smaller window still fit on the GPU. The largest observed
CPU/GPU difference in these comparisons was one level per 8-bit
channel. The same-backend checks require identical pixels.

### First paint and scaling

Use a separate Release build with `-ProfileViewer`. The optional
`-ProfileFocus` choices select smaller workloads in that test executable.
Use the same focus and launch size on both sides of `-ReferenceRun`.
The [reader](../scripts/measure-viewer.ps1) reports individual trial
medians with `-ByTrial`, or separate first and repeat samples by default.

- `-ProfileFocus Display -LargeStartup` opens a patterned 2980 × 4160
  PNG in a fresh profile for each of ten filters, including hidden ones. The same
  viewer opens the requested image among 1,024 entries, jumps outside
  the six-image cache to a 3600 × 2400 JPEG and opens a CBZ. The driver
  observes completed viewport paints, checks the expected page and
  center color and hashes the final viewport. `firstMs` and `finalMs`
  include launch overhead for the startup case. Other cases start at
  the request. `readyMs` records when indexed navigation was available.
  Direct file opens must draw the selected page before that signal.
  The fixture creation and hashes are outside the measured intervals.
- `-ProfileFocus Scale` reduces a 4096 × 3072 pattern and enlarges a
  720 × 540 crop to 1440 × 1080 with all eight resamplers, each in RGB
  and straight alpha. Enlargement keys include `/up/`. `scale` measures
  the first request and `repeatScaleMs` measures five more. `newImageMs`
  measures three source changes of the same size, including any
  transfers. `changingSizeMs` measures six new target sizes with
  unchanged input. The first filter rotates across warm trials and
  the two formats alternate. Each repeat must match the first raster.
  The reader checks hashes across runs, including changing sizes when
  both drivers supply them. Inspect `viewer.json` under `gpu` for the
  adapter, completed frames, uploads and retained texture bytes on
  Direct3D builds. Separable filters wait for repeated requests before
  preparing an upload. EWA can warm the device in the background on the
  first request and use it immediately for later pages.
- `-ProfileFocus Viewport` compares full and windowed enlargement of a
  1280 × 960 opaque pattern at 2×, 4× and 6×. The visible regions are
  1280 × 720, 2560 × 1440 and 3840 × 2160 respectively. One warm-up
  precedes six pairs in alternating order per filter and zoom. Read
  `scale/<filter>/<zoom>/full` and `/window` for the two raster times.
  `/pan` measures a horizontal jump of one sixth of the viewport width,
  including copying overlap and filling the missing strip. Integer Box
  zooms regenerate the window directly instead. A fully cached
  image needs no filtering for a pan. These timings exclude display and
  fixture setup. Check `maxChannelError` and the window hashes in
  `resizing` alongside the [functional checks](#viewport-checks).

These modes are disabled for `-ViewerChecks`. Use the normal driver for
workload comparisons across phases. A new process or profile does not
imply cold storage.

### Scaling results on Windows

The December 2026 run used the scaler at `acbee88` on an
AMD Ryzen 9 9950X3D and NVIDIA GeForce RTX 4090 with Qt 6.12.1.
Gigapixel was running on the same machine. Treat these as local observations.
The table shows median milliseconds for **CPU only / GPU enabled**.
The viewer still chooses the CPU for Box / Area and small-source MKS
enlargement. Variation there reflects run-to-run noise.

| Filter | 2× enlargement | Reduction | Fractional zoom |
| --- | ---: | ---: | ---: |
| Lanczos 3 | 3.33 / 3.14 | 3.33 / 2.66 | 3.90 / 3.30 |
| MKS 2021 | 0.56 / 0.50 | 3.62 / 3.85 | 1.48 / 0.99 |
| EWA LanczosSharp | 5.97 / 1.51 | 14.12 / 9.96 | 6.85 / 2.23 |
| EWA RobidouxSharp | 3.71 / 1.30 | 6.52 / 6.47 | 3.69 / 1.66 |
| Box / Area | 0.45 / 0.44 | 3.76 / 3.36 | 1.86 / 1.58 |

The first two columns each use nine fresh copies of an opaque image
from trials 2–4 of four alternating pairs. Enlargement starts at 720 × 540 and
reduction at 4096 × 3072. Both end at 1440 × 1080. The last column
covers 18 changes of target width from 1280 through 1600 using the
same 720 × 540 input. Transfers and readback count toward scaling time.
The CPU and GPU builds agreed on all 224 output hashes for these
workloads, including alpha. Timings for transparent images varied more.

With a 2980 × 4160 PNG, the four new filters had median startup
times of 143–153 ms to the first image and 149–201 ms to the final image.
These are offscreen observations across three repeat launches per
filter, including process startup. EWA LanczosSharp took the longest
to finish. The original image remains visible until then.

Reproduce with the [first-paint and scaling workloads](#first-paint-and-scaling)
and `-ViewerRuns 4`. For the CPU comparison configure a second profiling
build with `-DQV_WITH_D3D11=OFF` and use its Scale receipt as
`-ReferenceRun`. The local run IDs were `20261229T2300214862980Z`
for Scale and `20261229T2301396805017Z` for Display.

## Evidence

Each invocation creates `runs/<UTC timestamp>/` inside the supplied build
directory. Keep these records with the build. They can contain local paths.
`run.json` records the source revision, working changes, submodules, kit,
host, configuration, input SHA-256 digests, commands, durations, exits,
suite counts and final result. Counts include Qt Test initialization and
cleanup. Each process has a log and each test suite has a Qt XML report.
On failure, inspect the failing command's log and rerun after fixing it.
Use a new clean build for changes to a kit, SDK or configuration.
