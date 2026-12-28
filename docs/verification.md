# Windows verification

Use PowerShell 7.2 or newer in a Qt 6 MSVC x64 developer shell. Check
`Get-Command qmake.exe, cl.exe, nmake.exe` before building. Use the same
kit and configuration to build QuickViewer and its tests. Follow the
[setup instructions](../HowToBuild.md) for the submodules, SDKs and samples.
The full test run needs the HEIF installer script's `-WithTestImages` option.

## Clean builds

From the repository root, choose unused shadow directories. The runner
refuses to overwrite a build with `-Build`. Omit that switch to test an
existing build. Set `-Jobs` to change the per-project MSVC parallelism.

```powershell
& ./scripts/test-windows.ps1 -BuildDir build/verify-release -Build
& ./scripts/test-windows.ps1 -BuildDir build/verify-debug -Build -Configuration Debug
& ./scripts/test-windows.ps1 -BuildDir build/verify-minimal -Build -WithoutCodecs
```

The default verifies all three Qt Test projects. The minimal build passes
absent SDK paths to qmake, rejects unexpected JXL and HEIF plugins and records
the two excluded suites as intentional skips. It still runs the archive tests.
The ZIP fixtures exercise both UTF-8 and untagged Japanese filenames. On
Windows, the latter use the host OEM code page. A successful extraction
does not guarantee Japanese text displays correctly on a non-Japanese host.

## Packaged runtime

After [packaging](../HowToBuild.md#windows-x64-installer), give the runner
the exact staged directory containing `QuickViewer.exe`. For example, when
there is a single staging directory in the release build, run

```powershell
$stage = Get-Item build/verify-release/package-*/QuickViewer
if (@($stage).Count -ne 1) { throw 'Select exactly one stage' }
& ./scripts/test-windows.ps1 -BuildDir build/verify-release -RuntimeDir $stage.FullName
```

The test process searches the selected runtime first. It verifies the loaded
paths of 7-Zip, the viewer's image plugins and their primary codec DLLs.
The test executables still use Qt Test from the SDK. Separately test the
viewer on a machine without developer tools before releasing.

## Evidence

Each invocation creates `runs/<UTC timestamp>/` inside the supplied build
directory. Keep these records with the build. They can contain local paths.
`run.json` records the source revision, working changes, submodules, kit,
host, configuration, input SHA-256 digests, commands, durations, exits,
suite counts and final result. Counts include Qt Test initialization and
cleanup. Each process has a log and each test suite has a Qt XML report.
On failure, inspect the failing command's log and rerun after fixing it.
Use a new clean build for changes to a kit, SDK or configuration.
