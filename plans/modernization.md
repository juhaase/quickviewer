# QuickViewer modernization plan

**Status** — [Phase 4](#4-optimize-for-speed) is complete for the Windows x64
raster viewer. The [report](../docs/phase4.md#results-at-a-glance) covers
the optimizations, [paired measurements](../docs/phase4.md#paired-measurements)
and [final checks](../docs/phase4.md#final-windows-checks).
[Phase 4b](#4b-first-image-and-advanced-scaling) is complete on Windows x64.
See the [folder comparisons](../docs/phase4b.md#final-folder-results),
[scaling results](../docs/phase4b.md#balanced-scaling-comparisons) and
[Phase 5 reference](../docs/phase4b.md#phase-5-reference).
[Phase 3b](#3b-architectural-cleanup) is complete on Windows x64.
The [architecture report](../docs/phase3b.md) covers the new ownership rules,
[build and package checks](../docs/phase3b.md#final-windows-checks) and
[paired measurements](../docs/phase3b.md#paired-measurements) for
[Phase 4](#4-optimize-for-speed). The [Phase 3 results](../docs/phase3.md)
cover the migration to CMake and Ninja. See the
[baseline](../docs/baseline.md), [verification procedure](../docs/verification.md),
[combined checks](../docs/dependencies.md#combined-windows-checks) and
[paired measurements](../docs/dependencies.md#lower-load-comparison).
The [Phase 2 reference](../docs/phase2.md) records the verified fixes,
source rebuild and remaining distribution checks.
The clean Windows deployment and real installer checks below are still open.
Native Unix and macOS builds and the private OpenGL path remain unverified.

**Starting point** — `b69cb43` on `master`. This includes the Windows installer changes
after the published 1.3.0 release (`d73c3b1`). Keep both available for comparison.
Use the former for development benchmarks and the latter for real upgrade tests.
Decide the next version at release time.

The goal is a faster, easier-to-maintain viewer with a refreshed interface. Preserve
the compact image-first layout, keyboard and mouse workflows, supported files,
reading positions, catalogs and installation choices throughout the work.

## Branch and commit workflow

1. **Start each unit of work on a new branch from the current `master`.**
   This applies to every phase, including documentation, tests, dependency
   updates and fixes. Never work or commit directly on `master`. Split a large
   phase into several independently reviewable branches.
2. **Commit in reviewable increments.** Give each commit one coherent purpose
   and include the relevant tests and documentation. Separate unrelated fixes,
   formatting and refactoring. Use a specific, imperative subject that describes
   the change. Explain the reason and any important trade-offs in the body
   when they are not obvious from the diff.
3. **Finish and verify the branch.** Review the complete diff against `master`,
   run the checks for the affected behavior and resolve blocking findings.
   Record the commits, affected paths, checks, remaining findings and next step.
   Link to the underlying results instead of duplicating measurements.
4. **Merge the completed branch into `master` before starting the next one.**
   Verify the merged result, then create a fresh feature branch from the
   updated `master` for the next unit of work. Never branch the next task from
   the previous feature branch or reuse a merged branch.

Preserve the last known-good build and unrelated working-tree changes. Start
with the phase 0 build and test inventory when implementation is requested.

## Order of work

| Phase | Deliverable | Ready to advance when |
| --- | --- | --- |
| 0. Baseline | Repeatable build, tests, workload and measurements | A second run reproduces the results or explains the variance |
| 1. Dependencies | Updated, pinned build and runtime components | Every dependency has a recorded disposition and the packaged viewer works on a clean machine |
| 2. Review and repair | Review all open upstream issues, then the full codebase | Every reproducible Windows bug from the issue review is fixed and listed, critical defects are resolved and remaining findings have a recorded disposition |
| 3. Refactoring | Migrate to CMake and Ninja, then shorten the source | Behavior matches phase 2, the build matrix passes and source lines excluding the build system do not increase |
| 3b. Architecture | Separate navigation, rendering, application state and catalog responsibilities | Behavior and source budget are preserved, and performance work has a verified reference |
| 4. Performance | Measured improvements to viewer responsiveness | Gains repeat on representative workloads without material regressions |
| 4b. First image and scaling | Prioritize the requested frame and accelerate resizing | Measured gains preserve final image quality, navigation and portable fallbacks |
| 5. Interface | Modernized Qt Widgets experience | Usability, accessibility, compatibility and performance checks pass |
| 6. Release | Validated packages, migration results and release notes | A clean deployment and supported upgrade paths pass the release checklist |

Keep the application usable between phases. Fix a confirmed crash, data-loss risk
or build blocker as soon as it prevents safe progress. Preserve its reproducer
and keep that fix separate from dependency, cleanup or design changes.

## 0. Establish the baseline

- [x] Record the starting commit, working tree, submodule revisions, OS, CPU,
  memory, GPU, display scaling, compiler, Windows SDK, Qt kit and packaging tools.
  Keep the original release, local baseline package and benchmark outputs separate.
- [x] Follow [HowToBuild.md](../HowToBuild.md) in a clean shadow build. Use
  Windows x64, Qt 6, MSVC, qmake and nmake as the primary release path. Build
  Debug for diagnostics and Release for performance. Test both the full
  release package and a clean build with JPEG XL and HEIF disabled.
- [x] Check the existing Unix and macOS project branches. Record which builds
  can actually run, which are unverified and which already fail. Preserve working
  configurations. Missing access to a platform is not evidence that its code is dead.
- [x] Add a PowerShell test entry point under `scripts/` that reuses the configured
  build and runs each Qt Test project below. The [CMake project](../CMakeLists.txt)
  now includes these tests in its default build. Resolve plugins and DLLs
  from the build under test and check their loaded paths. Fail on missing expected
  plugins, missing required samples or failed assertions. Report skips separately.

| Existing suite | Initial checks and gaps |
| --- | --- |
| [File loader](../qvtest/tst_fileloadertest.cpp) | ZIP filename encodings, Deflate64 and out-of-order solid 7z reads. Convert test-only `Q_ASSERT` checks to Qt Test assertions that also run in Release. |
| [JPEG XL](../qvtest/tst_jpegxl.cpp) | Plugin discovery, page reader, bare and container inputs, grayscale, high bit depth, animation, invalid input and allocation limits. |
| [HEIF](../qvtest/tst_heif.cpp) | Use the verified samples from `install-libheif.ps1 -WithTestImages`. Cover HEIC, HEIF and AVIF stills, sequences, invalid input and allocation limits. |

- [x] Build a small, redistributable fixture set for remaining formats, archives,
  EXIF orientation, alpha, color profiles, Unicode paths, large dimensions and
  incomplete files. Record source, permitted use, hashes and expected output.
  Use the local Legends JXL folder as an optional real workload. Keep private
  images, user profiles and machine-specific paths out of Git and automated tests.
- [x] Add smoke tests for open, rapid navigation, zoom, rotation, double-page mode,
  animation, fullscreen, catalog creation, progress persistence and shutdown.
  Include repeated **Show EXIF information → Close → Reopen**, both with and
  without metadata. Record screenshots and default shortcuts before changing the UI.
- [x] Capture the workloads in phase 4 before changing dependencies. Run the
  installer scenarios in phase 6 with disposable profiles. Distinguish the existing
  simulated all-users checks from a real elevated install.
- [ ] Complete the outstanding [real-machine installer checks](../docs/baseline.md#installer-checks)
  on disposable Windows systems with separate user accounts.

**Evidence.** Keep one run record per build under ignored `build/` output. Include
the revision, configuration, dependency and fixture identities, commands, exit codes,
test counts, raw timings, environment and links to logs. Retain the original results
when rerunning. Use the same runner locally and in any later CI job. Record known
failures before attributing them to new work.

## 1. Update all dependencies

The [dependency inventory](../docs/dependencies.md) records the candidates,
decisions, validation runs and known limitations.

Use the latest stable upstream releases available when this phase runs. Verify
versions and compatibility against official release notes and distribution sources.
Record each direct, transitive, vendored, optional and build-time dependency with
its current version or revision, upstream source, candidate, use, license, checksum
or commit, decision and test result. Include the binaries in the staged installer.

| Batch | Components and work |
| --- | --- |
| Inventory | Reconcile [submodules](../.gitmodules), [shared options](../CMakeLists.txt), project files, vendored trees, prebuilt libraries, scripts and actual loaded DLLs. Trace the original 14 submodules and the two new codec submodules. Check the uninitialized Exiv2, Expat, QuaZip and zlib paths against every supported configuration. |
| Toolchain and Qt | Check compiler, SDK, runtime redistributables, Qt modules, image plugins, SQLite driver, translation tools, `windeployqt` and NSIS. Test the compiler and Qt transitions separately where compatible. Check use of Qt private headers and version-dependent qmake conditions. |
| Image codecs | Update [libjxl](../scripts/install-libjxl.ps1) and [libheif](../scripts/install-libheif.ps1) independently, including their color, compression and decoder libraries. Check libde265, dav1d, libaom and libsharpyuv. Verify Qt format selection with and without each plugin. |
| Archive readers | Treat Qt7z, lib7zip, bundled 7-Zip sources, deployed `7z.dll` and UnRAR as distinct inputs. Verify runtime compatibility, names, random access, solid archives and error handling. |
| Rendering and metadata | Check easyexif, ResizeHalf, zimg, Luminor, Halide runtime, SVG Native Viewer, local patches and architecture-specific binaries. Compare image output and adjustment controls. |
| UI and integration | Review qactionmanager, qfullscreenframe, qlanguageselector, qnamedpipe, file associations and any remaining platform helpers. Check shortcuts, language switching, fullscreen and second-instance file opening. |

- [x] For each batch, compare the pinned revision with upstream and preserve
  required fork patches. If the latest release is incompatible, test the upgrade
  path or a maintained replacement. Document any remaining pin, blocker and
  condition for revisiting it. Never silently treat an old fork as current.
- [x] Prefer repo-local SDKs and dependencies in `build/`. Keep downloads verified.
  Use fresh extraction and staging directories so retired DLLs cannot mask errors.
  Check x64 architecture, runtime linkage and Debug/Release compatibility.
- [x] Update the owning scripts, qmake conditions, DLL lists, license notices and
  build documentation together. Verify the [packaging script](../scripts/package-windows.ps1)
  deploys all required components and no unintended duplicate handlers.
- [x] Rebuild and run affected tests after each small change. Run the full suite,
  packaged smoke test without developer paths, and baseline performance comparison
  after each batch. Isolate regressions before combining further updates.
- [x] Build the [codec libraries from pinned sources](../docs/dependencies.md#building-the-codecs-from-source).
  Require both readers by default. Check missing SDK diagnostics, explicit
  opt-outs, deployed DLLs and decoded pixels against the packaged binaries.
- [ ] Verify the packaged viewer on a fresh Windows system without development
  tools or preinstalled Qt and codec SDKs. In particular, verify the
  [Windows ICU dependency](../docs/dependencies.md#qt) on the oldest supported
  version. See also the [installer scenarios](#6-validate-and-prepare-a-release).

## 2. Review the codebase and fix defects

Use `5d0f85b` as the [Windows reference](../docs/phase2.md#corrected-windows-reference).
The [issue ledger](../docs/fixed-upstream-issues.md) covers the original reports.
The [archive reader](../docs/archive-reader.md) and local rebuild passed the
Windows checks. The [release review](../docs/archive-release-review.md) was
read-only. Keep distribution on hold pending the [owner checks](../docs/distribution.md#owner-checks-before-offering-a-download).

- [x] **Start with the [original QuickViewer issue tracker](https://github.com/kanryu/quickviewer/issues).**
  Record the review date and read every open issue across all pages, including
  the discussion. Treat the original repository as read-only. Do not comment
  on, edit, label, close or otherwise update any upstream issue.
- [x] For each issue, decide whether it describes a bug that could affect
  Windows, even if reported on another platform. Try to reproduce each such
  bug on the current Windows build. Fix every one that reproduces in this
  fork and verify it using the regression procedure below. Record why each
  remaining report needs no fix or could not be reproduced.
- [x] Maintain `docs/fixed-upstream-issues.md` in this fork. For each verified
  fix, list the original issue number and link, a short description of the
  fix and the regression test or manual check. Include all issue numbers
  when several reports share one fix. To refresh the
  [pinned review in this fork](https://github.com/juhaase/quickviewer/issues/1),
  run `./scripts/format-upstream-issue.ps1 | Set-Clipboard` in PowerShell
  from the repository root and replace the existing issue body. The
  [formatter](../scripts/format-upstream-issue.ps1) resolves file links
  and avoids creating backlinks on the original reports.

Then review the full codebase, including areas without upstream reports.
Track coverage by directory and component using the tracked file list. Record
what was reviewed, findings, reproduction steps, severity, affected builds,
regression test and resolution. Include C++, headers, Qt forms, resources,
SQL, scripts, installers and platform-specific code. Review third-party provenance,
local modifications and integration separately from application-owned code.

| Review area | Behaviors to investigate |
| --- | --- |
| Main window, dialogs and actions | QObject ownership, delete-on-close behavior, stale pointers, signal connections, queued callbacks, focus, repeated opening and shutdown. |
| Page, volume and cache models | Work that outlives a volume, stale results after rapid navigation, cancellation, ordering, cache eviction and synchronization. |
| Thumbnail and catalog work | Check reference captures in `thumbnailmanager.cpp`, worker lifetime, SQL connection ownership, transactions, locks, interrupted indexing and consistent counts. |
| All image readers and rendering | Inventory registered extensions, content detection, picker filters and file associations. Check dimensions, allocation limits, stride, orientation, transparency, color, animation timing, truncated data and direct versus archived input. |
| File and archive operations | Missing or locked files, non-ASCII names, duplicate entries, solid extraction order, errors during rename or removal, and cleanup of temporary files and handles. |
| Settings and integration | Inspect `QVApplication`, progress storage, portable versus Roaming locations, custom catalog paths, single-instance routing, shortcuts, registry scope, upgrade and uninstall behavior. |

- [x] Prioritize data loss, crashes, hangs and incorrect image or progress data.
  Follow with resource leaks, visual defects and usability issues. Treat the
  table as review questions until a finding is demonstrated.
- [x] Reproduce each fixable defect on the affected revision. Add a failing
  regression test when practical, apply the smallest fix, then rerun the test
  and related suites. Capture a scripted manual case for GUI-only failures.
- [x] Use compiler diagnostics, supported memory diagnostics and repeated
  open/navigate/close cycles to check lifetimes. Exercise slow I/O and shutdown
  during indexing. Keep diagnostic timings separate from release benchmarks.

### Resolve archive licensing before distribution

**Release blocker identified on 2026-12-28.** The 1.4.1 Windows build
[statically builds UnRAR](https://github.com/juhaase/quickviewer/blob/v1.4.1/unrar/unrar.pro) and
[links it into QuickViewer](https://github.com/juhaase/quickviewer/blob/v1.4.1/QuickViewer/QuickViewer.pro). This also
occurred at `b69cb43`. The [UnRAR terms](https://github.com/juhaase/quickviewer/blob/v1.4.1/unrar/unrar/license.txt) restrict
developing a compatible archiver and recreating the RAR compression algorithm.
The project treated this restriction as a compatibility risk under
[GPLv3](../LICENSE) §§5 and 10. The [packaged 7z.dll](https://github.com/juhaase/quickviewer/blob/v1.4.1/scripts/package-windows.ps1)
also contained [restricted RAR code](https://github.com/juhaase/quickviewer/blob/v1.4.1/Qt7z/Qt7z/windll/License.txt).
Adding notices would have left both code paths in place.

**Archive replacement and withdrawal completed on 2026-12-29.** QuickViewer
retains GPLv3. The [1.5.0 release record](../docs/archive-release-review.md)
documents the affected downloads, replacement build, hashes and withdrawals.

- [x] Inventory the published Windows installers and preserve their release
  metadata, hashes and source revisions.
- [x] Replace both readers with libarchive 3.8.12 and a shared unarr 1.2.1
  fallback for single-volume solid RAR4. Pin sources and checksums, review
  codec licenses and compare against the previous reader. The [reader audit](../docs/archive-reader.md)
  records coverage and limitations, including unverified split solid RAR4.
- [x] Remove static UnRAR and the restricted 7-Zip runtime from the viewer
  and package. Check link inputs, runtime loads and package contents.
  Keep the independent 7-Zip utility for build tasks only.
- [x] Update [dependency and asset notices](../docs/distribution.md#materials-checked),
  including Qt FlowLayout. Rebuild from the source export with pinned
  submodules, dependency sources, patches and build and installation scripts.
- [x] Publish [1.5.0](https://github.com/juhaase/quickviewer/releases/tag/v1.5.0)
  with matching source and checksums. Verify the public downloads and
  upgrade the local 1.4.1 installation without changing the user profile.
- [x] Return 1.3.0, 1.4.0 and 1.4.1 to draft with owner authorization.
  Verify that the old downloads are unavailable and the source tags still
  resolve. Point historical changelog links to those tags.

**Remaining licensing work**

- [ ] Keep affected binaries unpublished and honor earlier source offers.
  Check historical SDKs, nested dependencies and build inputs for each
  affected revision. Have a qualified reviewer assess earlier distribution,
  any exceptions and GPLv3 §8 obligations. See the [owner follow-up](../docs/archive-release-review.md#release-owner-follow-up).
- [ ] Confirm permissions for [older artwork](../docs/distribution.md#owner-checks-before-offering-a-download)
  missing individual notices or replace unresolved assets. Contributor
  history identifies who added a file but does not establish permission.

### Verify the corrected reference build

- [x] Recheck outstanding findings and rerun phase 0. Preserve this corrected
  build as the behavior reference for refactoring.

## 3. Refactor and remove obsolete code

- [x] Complete the five steps on Windows x64. The
  [source count](../docs/phase3.md#source-budget) is below the Phase 2 limit.
  See the [final checks](../docs/phase3.md#final-windows-checks) and
  [measurements](../docs/phase3.md#paired-measurements) before Phase 4.

**Shorten the source while preserving behavior.** The final source line
count **must not exceed** the count on `master` at the end of phase 2.
More files are allowed. **Exclude the build system from both counts.**

1. **Migrate from qmake to CMake with Ninja.** Record the starting commit and
   line count before the first change. Port the viewer, plugins, helpers,
   tests, dependency setup and packaging. Preserve Qt Widgets, the default
   codecs and explicit opt-outs. Verify clean Debug and Release builds,
   tests and packaged output against phase 2. Once they match, switch the
   build and verification scripts and documentation to CMake and Ninja,
   remove duplicate configuration and retire the project's qmake files.
2. **Remove proven dead paths.** Trace references through CMake, generated UI
   connections, plugins, Qt resources, translations, runtime loads and packaging.
   Remove unused files, stale flags, dependencies and duplicate scripts only after
   validating affected configurations. Keep portability decisions explicit.
3. **Unify format handling.** Trace discovery from Qt plugins through file
   filters, archive handling, metadata, thumbnails and associations. Give shared
   format rules one owner and keep codec-specific work in the existing plugins.
   Test deliberate exclusions and a missing runtime plugin separately.
4. **Clarify lifetimes and state.** Make ownership of images, pending work,
   cache entries and catalog connections explicit. Use Qt parent ownership or
   scoped C++ resources as appropriate. Define when navigation, resizing,
   file changes and settings changes invalidate cached results.
5. **Separate presentation from behavior.** Start with tested workflows in
   `mainwindow.cpp`, `imageview.cpp`, `qvapplication.cpp` and the page, volume
   and thumbnail managers. Keep widgets responsible for presenting state and
   dispatching actions. Consolidate duplicated settings defaults and persistence
   rules while retaining existing keys and user customizations.

Use the same counter, version and rules for both revisions. Count nonblank,
non-comment lines in tracked first-party sources, including new files, plugins,
helpers, tests, Qt forms and shaders. Omit qmake, CMake and Ninja files,
build and packaging automation, generated files, third-party code, documentation
and assets. Record the command, both commits, totals and difference. Preserve
readability and test coverage when reducing the count.

Make each change independently reviewable and reversible. Add characterization
tests around the behavior being moved. Keep Qt Widgets working throughout.
Compare output, stored profiles, test results and representative timings with
the pre-refactor build. Avoid introducing a framework or rewriting a subsystem
unless a concrete maintenance or performance problem warrants it.

## 3b. Architectural cleanup

Completed on Windows x64 at `96e1533`. The [Phase 3b report](../docs/phase3b.md)
maps the source, records the regression tests and lists the
[remaining checks](../docs/phase3b.md#remaining-work). We retained the
Phase 2 source ceiling, Phase 3 Windows kit, Qt Widgets interface,
profile and bookmark formats, binding IDs, translation contexts and
catalog schema. The report explains the corrected two-page caption.

The work also separated input routing and caption formatting from the
main window, gave each page ownership of its scene items, unified the
rules for reusing scaled pixels and split the viewer tests by subject.
Measured tuning and UI redesign belong to the following phases.

- [x] **Modern C++ and build boundaries.** Use the newest language mode
  supported by the pinned compiler for first-party code. Prefer standard
  value types, algorithms and scoped lifetimes where they simplify the code.
  Keep vendor requirements separate. Document the portable minimum.
- [x] **Viewport and decoding.** Send viewport dimensions and decode
  options to the work that needs them. Remove back-pointers from volumes
  to the page manager and from the manager to widgets. Keep worker inputs
  independent of GUI lifetime. Check resize and decoder invalidation.
- [x] **Navigation.** Give the page manager one description of the visible
  spread. Derive forward and backward moves, jumps, one-page shifts and
  slider bounds from the same rules. Separate page selection from cache
  prefetch. Cover first and last pages, wide images, reading direction,
  live folder changes and transitions between books.
- [x] **Application and presentation.** Bind Qt actions in the UI. Keep
  persisted action IDs stable. Separate profile data, history and bookmarks
  from application startup and translation. Prefer explicit inputs over
  global lookups. Keep each preference and its default in one place.
- [x] **Catalog.** Isolate title and tag parsing, volume scanning and cover
  generation from SQLite writes. Keep one connection per owning thread.
  Make progress, cancellation, rollback, shutdown and snapshot refresh
  explicit, with tests for the transitions.
- [x] **Extension points.** Keep location parsing and file-versus-archive
  decisions in one place. Make prefetch order testable separately from
  scheduling. Keep hot paths free of unnecessary copies and abstractions.
  Introduce a new type only when it owns a rule, a resource or state.
- [x] **Verify and preserve the result.** Add characterization tests before
  moving behavior. Repeat the clean build matrix, package checks and source
  rebuild. Compare captures, profiles and paired Release measurements with
  Phase 3 and the original baseline. Ask before running benchmarks. Record
  the final count and evidence in the [Phase 3b report](../docs/phase3b.md).

## 4. Optimize for speed

For this phase prioritize measured performance over line count. Keep the
[regression limits](../docs/phase4.md#limits-set-before-tuning), preserve
image quality and keep a portable fallback for any CPU-specific path.

Use the same workloads in phases 0, 1, 3, 3b, 4, 4b, 5 and 6. Measure user-visible
latency separately from time spent in the decoder. Compare the candidate with
both its immediate predecessor and the original baseline.

Start with the [Phase 3b paired runs](../docs/phase3b.md#paired-measurements).
Profile page turns, jumps and bursts against Phase 0. Check catalog time,
the first usable thumbnail and zoom against the saved Phase 3b build.
Keep the [Phase 3 reference](../docs/phase3.md#paired-measurements) for
comparison. Ask the user to pause background tasks before timing.

| Workload | Measurements |
| --- | --- |
| Launch and open | Process start to first correctly painted image, with cold and warm caches reported separately |
| Decode and display | Read, decode, color conversion, scale and paint time by format, dimensions and source type |
| Navigate | Input to correct frame for forward, reverse, random jumps and fast scrolling, including stale frames and stalls |
| Browse and index | Time to first useful thumbnail, items per second, cache hits, cancellation delay and responsiveness during indexing |
| Animate and resize | Frame pacing, missed frames, zoom and resize latency, output quality |
| Long session | Peak and steady memory, handles, CPU use, thread counts and retained resources after closing volumes |

- [x] Use matched Release builds, identical files and ordering, display settings,
  storage and power mode. Warm up separately. Alternate old and new builds in
  paired runs. Start with five paired runs and collect enough navigation events
  to report median and p95. Report sample counts, spread and background load.
  Label noisy or inconclusive comparisons and repeat them on a quieter machine
  before claiming a gain. Keep cold-start results separate from warmed runs.
- [x] Profile before optimizing. Inspect image copies, full-resolution work for
  thumbnails, blocking waits, archive reads and contention between QtConcurrent,
  the JXL decode pool and HEIF grid or codec threads.
- [x] Test one hypothesis per change. Prioritize visible pages, cancel obsolete
  work, tune prefetch and memory budgets, and evaluate scaling or GPU paths only
  where measurements justify them. Retain a working fallback for optional acceleration.
- [x] Set workload-specific regression limits from baseline variance before
  tuning.
- [x] Keep changes that reliably improve the target metric while preserving
  output quality, memory bounds, startup, tail latency and correctness elsewhere.
  Record rejected experiments to avoid repeating them.

The [Windows comparisons](../docs/phase4.md#what-changed) at `897c108`
showed repeatable gains over Phase 3b for navigation, usable thumbnails
and indexing. Phase 0 remains quicker on cached turns. Large JPEG XL
opens favor the first page at a small cost to whole-book completion.
The [inactive cache](../docs/phase4.md#inactive-books) trades some
read-ahead for a smaller working set. Ordinary zoom, resize and open
tail latency were variable. The [raster experiments](../docs/phase4.md#raster-painting)
record which alternatives were rejected.

First launches used fresh profiles and an unknown OS cache state.
Power policy was left unchanged and was not recorded. Offscreen tests
observe correct paints and animation intervals. Disk-cold startup and
physical display timing remain unverified. Use the
[Phase 4 reference](../docs/phase4.md#next-comparison) for the next phase.

## 4b. First image and advanced scaling

Build on [Phase 4](../docs/phase4.md#next-comparison). Prioritize the
first correct view and each single-image turn in a folder. Let the
read-ahead window follow each painted page. Keep decoded images in both
directions and use spare capacity at the ends. Spend memory where it
avoids waiting on a turn, respecting the configured image count. Keep the
chosen filter, original pixels, color, orientation and transparency.
Ask the user to pause background tasks before measurements.

- [x] Measure launch and in-app opening to the first visible frame and
  separately to the final-quality frame. Include large folders, archives,
  different formats, dimensions, scaling filters, cache misses and rapid
  changes of request. Check the requested content at paint time.
- [x] Start the requested file during UI construction. For a direct image,
  present the requested pixels before listing, sorting and checking the
  folder for edits. Preserve sort order, navigation and error handling.
- [x] Give page turns the same priority. Resolve and draw only the visible
  spread, then handle progress, controls, read-ahead and file watching.
  Coalesce rapid input and cancel obsolete work. Test single-worker,
  superseded request, replacement and shutdown paths. Recheck the
  [cost to full sequences](../docs/phase4b.md#turning-pages) after tuning.
- [x] Show an immediate preview during expensive scaling. Share matching
  background fits with the cache and reject stale results after changes
  to the page, viewport, filter, rotation, adjustments or file contents.
- [x] Compare nearest neighbor, bilinear, bicubic, Spline16, Spline36,
  Lanczos3 and Lanczos4. Evaluate reusable filter coefficients and scratch
  buffers, parallel work on large images, SIMD including AVX-512, and the
  cost of moving pixels between formats. Keep a portable CPU fallback.
- [x] Evaluate GPU acceleration for scaling and presentation. Include device
  startup, upload, synchronization, readback and memory in comparisons.
  Prefer reuse of resident data when it helps. Check results against CPU
  output, with a working fallback for unavailable or lost devices.
- [x] Beat the [original Phase 0 viewer](../docs/baseline.md) on the two
  primary workloads. Open a single image directly in a folder and show the
  correct first frame sooner. Flip to the next or previous single image
  faster when scrolling. Check each direction separately with the original
  timer and distinguish completed image paint from later UI work. An
  eight-page burst cannot substitute for a faster individual turn.
  The [final comparisons](../docs/phase4b.md#final-folder-results) cover
  both directions, idle turns and scrolling beyond a full cache. Keep
  other work secondary and investigate any slowdown approaching a
  doubling of elapsed time.
- [x] Verify the [Phase 4 limits](../docs/phase4.md#limits-set-before-tuning)
  and set limits for new workloads before tuning. Compare matched pairs
  against Phase 4 and the original baseline. Recheck resource use, quality,
  optional codecs, packaging and source rebuild. Record rejected experiments,
  platform limitations and a reference for [Phase 5](#5-modernize-the-interface).

### Fit modes before Phase 5

- [x] Add [Fit to real size and Fit to height](../docs/README.md#fit-modes)
  to both fit menus and the shortcut editor. Keep existing keys. Use 1:1 if
  the print size is unknown, and center wide images for the
  [upstream height request](../docs/fixed-upstream-issues.md#closed--wont-do-issues).
- [x] Verify [metadata, rendering and persisted settings](../docs/verification.md)
  on Windows x64. The decoder changes are in `ac5ef24`, the viewer and
  interaction checks in `f2fe7ac`, and the eight catalogs in `e4e5004`.
  The one-inch check on a 111 PPI monitor measured 111 × 111 screen pixels
  at 100%, 125%, 150% and 200% process scaling. A live move between two
  physical monitors remains unverified.
- [x] Restore centered 1:1 placement when **Fit to width** cannot enlarge
  a small image. The [fullscreen startup checks](../qvtest/viewer/profiles.cpp)
  and [placement checks](../qvtest/viewer/rendering.cpp) in `2e3e24f` cover
  the 1.6.0 regression. `e76345a` fixes the shared
  [layout](../QuickViewer/src/rendering/pagelayout.cpp) without changing
  the top alignment of pages that fill the width.

### Scaling filters before Phase 5

- [x] Add [MKS 2021, EWA LanczosSharp, EWA RobidouxSharp and Box / Area](../docs/README.md#scaling-filters)
  to both Shader menus. Apply the selection when enlarging and reducing.
  Keep Bilinear as the default. Migrate Lanczos 4 settings and bindings to
  Lanczos 3, preserving any explicit Lanczos 3 bindings.
- [x] Keep the source visible while workers filter large pages. Reuse
  resampling tables across pages of the same size. Use AVX2 for EWA
  when available and keep portable C++ and Windows Direct3D paths.
  Check [pixel accuracy, zoom and page changes](../docs/verification.md#scaling-filter-checks).
- [x] Record [Windows scaling results](../docs/verification.md#scaling-results-on-windows).
  `8f97996` connects `QuickViewer/src`, `zimg`, the test driver and the
  profiling script. `bcee1d8` updates the eight catalogs. `b8fadda`,
  `e3a1ee3`, `7f5475b`, `982eaa1` and `acbee88` tune CPU and GPU work.
  `3296902` covers older profiles with blank shortcut entries, and
  `c8007d5` keeps the vector code independent of x64-only extraction.
  Verified the combined Windows Release package and the CPU-only Debug
  fallback. Other operating systems remain untested. Phase 5 is next.
- [x] Add [Sigmoidal upscaling](../docs/verification.md#sigmoidal-upscaling)
  before Phase 5. `73ef63d` integrates the 50% curve into the CPU and
  Direct3D filters in `zimg`. `0a455ed` connects both Shader menus,
  shortcuts, profiles and background page fits in `QuickViewer/src`.
  The combined Windows Release passed the functional checks in `qvtest`,
  including RTX 4090 comparisons, and the isolated installer payload
  checks. The existing 1.7.0 screenshot and filter checks were unchanged.
  The new paths have no timing results yet. Native macOS and Linux
  verification remains open.
- [x] Simplify both [Scaling menus](../docs/README.md#scaling-filters).
  `50ce50e` updates `QuickViewer/src`, the eight translation catalogs and
  `qvtest/viewer`. Keep hidden filters and bindings. Use the 50% curve
  for 2D Lanczos3 enlargement and allow users to turn off zoom previews.
  The combined Windows Release passed the [scaling checks](../docs/verification.md#scaling-filter-checks)
  and isolated package checks. Only the menu title changed in the three
  reference screenshots. Phase 5 remains next.
- [x] Limit large single-page enlargements to a padded viewport.
  `2759902` adds regional sampling to `zimg`. `9778db1` reuses overlap
  and prepares pan updates in `QuickViewer/src`, with pixel comparisons
  in `qvtest` and a viewport workload in `scripts/test-windows.ps1`.
  The combined Windows Release, Direct3D and CPU-only profiles passed
  the [viewport checks](../docs/verification.md#viewport-checks). The
  isolated package passed its file and launch checks. See the
  [results and limitations](../docs/verification.md#viewport-results-on-windows).
  Native macOS and Linux verification remains open. Phase 5 is next.

- [x] Add [Copy as path](../docs/README.md#copy-as-path) and
  [Toggle Box / Area](../docs/README.md#scaling-filters). `c98d37e` updates
  `QuickViewer/src`, the eight translation catalogs and `qvtest/viewer`.
  The combined Windows Release passed `copyDisplayedFile`,
  `copyPathShortcuts` and `toggleArea`, including existing shortcut
  profiles and saving the previous filter. Isolated package checks passed.
  The follow-up Direct3D timing for viewport Lanczos3 remains unmeasured.
  Phase 5 remains next.

## 5. Modernize the interface

- [ ] Review baseline screenshots and frequently used workflows. Sketch the
  main viewer and one secondary panel first. Compare image area, control
  discoverability and interaction count before applying the design widely.
- [ ] Use Qt Widgets, system palette and font metrics, scalable icons, consistent
  spacing and visible focus. Cover light, dark and high-contrast modes. Avoid
  changing how the image itself is rendered when changing the application theme.
- [ ] Update the main window, menus, toolbars, status bar and fullscreen controls.
  Preserve action identifiers, custom shortcuts, mouse bindings, reading direction,
  double-page behavior and saved layouts.
- [ ] Apply the same conventions to folder and catalog views, thumbnails,
  EXIF information, adjustment controls, options and shortcut dialogs.
  Keep settings discoverable and ensure Cancel leaves stored values unchanged.
- [ ] Verify keyboard-only operation, accessible names, tab order, contrast,
  long translations, right-to-left layouts, 100–200% scaling and moving windows
  between monitors. Exercise fullscreen transitions, reopening panels and
  restoring windows after a display is disconnected.
- [ ] Compare screenshots and repeat the navigation, startup and frame-pacing
  tests after each group of UI changes. Keep translation catalogs and deployment
  resources synchronized.

## 6. Validate and prepare a release

**Current release policy** — Build one Windows release configuration
with both HEIF and JPEG XL (JXL) support enabled. Defer HEIF-only
and JXL-only release builds until the pace of releases slows. Optional
codec configurations remain available for compatibility checks.

Build from a clean checkout and documented inputs. Test the actual staged files
and installer on disposable systems without Qt, codec SDKs or developer paths.
Use dedicated test accounts and synthetic data for [installer](../QuickViewer/Install.nsi)
and file-association checks.

| Scenario | Required result |
| --- | --- |
| No prior installation | Defaults to Just for me. No settings question without a profile. No elevation for a local install. |
| Original 1.2.x all-users installation | Detect the legacy registration, default to All users, update in place and preserve each account's profile. |
| Published 1.3.0 per-user installation | Reuse the registered directory, preserve settings, reading history and catalog, and avoid a second copy. |
| Both installations or explicit scope change | Show the choice, default to the local copy when both exist, keep registrations independent and offer import only into an empty profile. |
| Keep, reset and recovery | Default to keep. Verify a dated backup and clean state after reset, no later re-import, rollback on locked files, and no changes to custom catalogs or other users. Verify restoration on a copy. |
| Elevation and silent setup | Exercise actual UAC consent, cancellation and different administrator credentials. Check `/S`, `/CurrentUser`, `/AllUsers`, exit codes, shell context and the original caller's profile. |
| Uninstall and reinstall | Remove only owned files, shortcuts and registration. Retain unrelated files, settings, catalog, backups and any other installation. |

- [ ] Run all automated and manual regressions, representative performance
  comparisons and extended browsing, indexing and shutdown tests. Verify
  associations, translation loading, SQL driver, archive DLLs and image plugins.
- [ ] Reconcile the package contents with the dependency inventory and notices.
  Confirm version consistency, record artifact hashes and signing status, and
  document any platform or compatibility limitations.
- [ ] Update the build guide, README, changelog and migration instructions.
  Include backup restoration steps, measured results and known limitations.
  Keep a tested recovery procedure and use only an installer cleared for
  redistribution. Keep withdrawn builds out of public recovery links.
- [ ] Review the release candidate against the phase criteria. Resolve blocking
  failures or revert the offending change and retest. Choose the release version,
  tag and publish only when release work is authorized.
