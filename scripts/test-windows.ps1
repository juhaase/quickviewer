#Requires -Version 7.2
# Run from a Qt/MSVC x64 developer shell. Each invocation gets its own evidence directory.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$BuildDir,
    [ValidateSet('Release', 'Debug')][string]$Configuration = 'Release',
    [switch]$Build,
    [switch]$Rebuild,
    [switch]$ViewerChecks,
    [switch]$ProfileViewer,
    [switch]$LargeStartup,
    [ValidateSet('Display','Scale','Viewport')][string]$ProfileFocus,
    [switch]$WithoutCodecs,
    [switch]$WithoutJxl,
    [switch]$WithoutHeif,
    [string]$RuntimeDir,
    [ValidateRange(0,100)][int]$ViewerRuns = 0,
    [ValidateRange(1,100)][int]$RoutingRuns = 1,
    [ValidateRange(1,100)][int]$NavigationCycles = 1,
    [string]$WorkloadDir,
    [string]$ReferenceRun,
    [ValidateRange(1,64)][int]$Jobs = 8
)

$ErrorActionPreference = 'Stop'
if ($Build -and $Rebuild) { throw 'Choose a clean build or an incremental rebuild.' }
if ($ProfileFocus -and (!$ProfileViewer -or !$ViewerRuns -or $ViewerChecks)) {
    throw 'Use -ProfileFocus with -ProfileViewer and a positive -ViewerRuns count.'
}
if ($LargeStartup -and (!$ProfileViewer -or !$ViewerRuns -or $ViewerChecks)) {
    throw 'Use -LargeStartup with -ProfileViewer and a positive -ViewerRuns count.'
}
if ($ViewerChecks) {
    if ($ViewerRuns -or $WorkloadDir -or $ReferenceRun -or $NavigationCycles -ne 1) {
        throw 'Use -ViewerChecks alone for functional tests or -ViewerRuns for measurements.'
    }
    $ViewerRuns = 1
}
$disabled = @()
if ($WithoutCodecs -or $WithoutJxl) { $disabled += 'jxl' }
if ($WithoutCodecs -or $WithoutHeif) { $disabled += 'heif' }
if (!$ViewerRuns -and ($WorkloadDir -or $ReferenceRun -or $NavigationCycles -ne 1 -or $RoutingRuns -ne 1)) {
    throw 'Set -ViewerRuns to a positive count for viewer workloads.'
}
$root = (Resolve-Path "$PSScriptRoot/..").Path
$buildPath = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($BuildDir)
if ($Build) {
    if (Test-Path -LiteralPath $buildPath) { throw 'Use an unused shadow directory for -Build.' }
    New-Item -ItemType Directory -Path $buildPath | Out-Null
}
$buildPath = (Resolve-Path -LiteralPath $buildPath).Path
$bin = if ($RuntimeDir) { (Resolve-Path -LiteralPath $RuntimeDir).Path } else { "$buildPath\bin" }
$cmake = (Get-Command cmake.exe).Source
$qtBin = Split-Path -Parent (Get-Command qtpaths.exe).Source
$qtRoot = (Split-Path -Parent $qtBin).Replace('\','/')
$settings = [ordered]@{
    CMAKE_BUILD_TYPE = $Configuration
    Qt6_DIR = "$qtRoot/lib/cmake/Qt6"
    BUILD_TESTING = 'ON'
    QV_WITH_JXL = if ('jxl' -in $disabled) { 'OFF' } else { 'ON' }
    QV_WITH_HEIF = if ('heif' -in $disabled) { 'OFF' } else { 'ON' }
}
if ($ProfileViewer) { $settings.QV_PROFILE_VIEWER = 'ON' }
$config = @('-G','Ninja','-S',$root) + @($settings.Keys | ForEach-Object { "-D$_=$($settings[$_])" })
$runDir = (New-Item -ItemType Directory -Path "$buildPath/runs/$([DateTime]::UtcNow.ToString('yyyyMMddTHHmmssfffffffZ'))").FullName
Write-Host "Evidence: $runDir"

function Read-Revision([string[]]$Arguments) {
    $result = & git -C $root @Arguments
    $code = $LASTEXITCODE
    if ($code) { throw "Git failed ($code)" }
    $result
}

if (Test-Path -LiteralPath "$root/.git") {
    $revision = Read-Revision @('rev-parse', 'HEAD')
    $changes = @(Read-Revision @('status', '--short'))
    $submodules = @(Read-Revision @('submodule', 'status'))
} else {
    . "$PSScriptRoot/source-state.ps1"
    $state = Read-SourceState $root
    $revision = $state.revision
    $changes = $state.changes
    $submodules = $state.submodules
}

$run = [ordered]@{
    schema = 1
    startedUtc = [DateTime]::UtcNow.ToString('o')
    revision = $revision
    changes = $changes
    submodules = $submodules
    configuration = $Configuration
    withoutCodecs = $disabled.Count -eq 2
    disabledCodecs = $disabled
    navigationCycles = $NavigationCycles
    viewerChecks = [bool]$ViewerChecks
    profileViewer = [bool]$ProfileViewer
    largeStartup = [bool]$LargeStartup
    profileFocus = $ProfileFocus
    runtime = $bin
    host = [ordered]@{
        os = [Environment]::OSVersion.VersionString
        cpu = $env:PROCESSOR_IDENTIFIER
        logicalCores = [Environment]::ProcessorCount
        compiler = (Get-Item (Get-Command cl.exe).Source).VersionInfo.FileVersion
        sdk = $env:WindowsSDKVersion
        qtBin = $qtBin
        cmake = (Get-Item $cmake).VersionInfo.FileVersion
        ninja = (Get-Command ninja.exe).Source
        qt = (Get-Item "$qtBin\Qt6Core.dll").VersionInfo.FileVersion
    }
    inputs = [ordered]@{}
    commands = @()
    suites = [ordered]@{}
    result = 'incomplete'
}
try {
    $run.host.processor = (Get-CimInstance Win32_Processor | Select-Object -First 1).Name.Trim()
    $run.host.memoryKiB = (Get-CimInstance Win32_OperatingSystem).TotalVisibleMemorySize
    $run.host.displays = @(Get-CimInstance Win32_VideoController |
        Select-Object Name, DriverVersion, CurrentHorizontalResolution, CurrentVerticalResolution)
    $run.host.profileDpi = (Get-ItemProperty 'HKCU:/Control Panel/Desktop/WindowMetrics' -Name AppliedDPI).AppliedDPI
} catch {
    $run.host.inventoryError = $_.Exception.Message
}

function Save-Run {
    $run | ConvertTo-Json -Depth 9 | Set-Content -LiteralPath "$runDir/run.json" -Encoding utf8
}

function Invoke-VerifiedProcess {
    param([string]$Name, [string]$Exe, [string[]]$Arguments, [string]$Directory,
          [int]$TimeoutSeconds, [hashtable]$Environment = @{}, [string]$ExpectedError)

    $info = [Diagnostics.ProcessStartInfo]::new($Exe)
    $info.WorkingDirectory = $Directory
    $info.CreateNoWindow = $true
    $info.UseShellExecute = $false
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    foreach ($arg in $Arguments) { $info.ArgumentList.Add($arg) }
    foreach ($key in $Environment.Keys) { $info.Environment[$key] = $Environment[$key] }
    $entry = [ordered]@{ exe = $Exe; args = $Arguments; cwd = $Directory; log = "$Name.log"; timeoutSeconds = $TimeoutSeconds }
    $run.commands += $entry
    Save-Run
    $p = [Diagnostics.Process]::Start($info)
    try {
        $stdout = $p.StandardOutput.ReadToEndAsync()
        $stderr = $p.StandardError.ReadToEndAsync()
        if ($Name -like 'viewer-*') {
            $timer = [Diagnostics.Stopwatch]::StartNew()
            $entry.peakThreads = 0
            while (!$p.WaitForExit(100) -and $timer.Elapsed.TotalSeconds -lt $TimeoutSeconds) {
                $p.Refresh()
                if (!$p.HasExited) { $entry.peakThreads = [Math]::Max($entry.peakThreads, $p.Threads.Count) }
            }
            $entry.timeout = !$p.HasExited
        } else {
            $entry.timeout = !$p.WaitForExit($TimeoutSeconds * 1000)
        }
        if ($entry.timeout) { $p.Kill($true); $p.WaitForExit() }
        $entry.exitCode = $p.ExitCode
        $entry.elapsedMs = [math]::Round(($p.ExitTime - $p.StartTime).TotalMilliseconds)
        $log = Join-Path $runDir $entry.log
        @($stdout.GetAwaiter().GetResult(), $stderr.GetAwaiter().GetResult()) | Set-Content -LiteralPath $log -Encoding utf8
        Write-Host "$Name exit $($entry.exitCode) in $($entry.elapsedMs) ms"
        if ($entry.timeout) { throw "Timed out: $log" }
        if ($ExpectedError) {
            $entry.expectedError = $ExpectedError
            if (!$entry.exitCode -or !(Select-String -LiteralPath $log -SimpleMatch $ExpectedError -Quiet -Encoding utf8)) {
                throw "Expected '$ExpectedError' in $log"
            }
        } elseif ($entry.exitCode) {
            throw "Exit $($entry.exitCode): $log"
        }
    } finally {
        $p.Dispose()
        Save-Run
    }
}

function Add-RunInput([string]$Key, [string]$File) {
    if (!(Test-Path -LiteralPath $File -PathType Leaf)) { throw "Missing $File" }
    $run.inputs[$Key] = (Get-FileHash -LiteralPath $File -Algorithm SHA256).Hash
}

function Get-ReferenceViewer([string]$Path, [hashtable]$Environment) {
    $dir = (Resolve-Path -LiteralPath $Path).Path
    $record = "$dir/run.json"
    $old = Get-Content -LiteralPath $record -Raw -Encoding utf8 | ConvertFrom-Json -AsHashtable
    $previous = if ($old.withoutCodecs) { 'jxl,heif' } else { $old.disabledCodecs -join ',' }
    if ($old.viewerChecks -or $old.schema -ne 1 -or $old.result -ne 'passed' -or !$old.suites['viewer-1'].pass -or
        $old.configuration -ne $Configuration -or $old.navigationCycles -ne $NavigationCycles -or
        [string]$old.profileFocus -ne $ProfileFocus -or
        [bool]$old.largeStartup -ne [bool]$LargeStartup -or
        [bool]$old.profileViewer -ne [bool]$ProfileViewer -or $previous -ne ($disabled -join ',')) {
        throw 'Reference must be a successful viewer run with matching configuration, profiling mode, codecs and cycles.'
    }
    $driver = "$dir/viewer-1/tst_viewer.exe"
    if ((Get-FileHash -LiteralPath $driver).Hash -ne $old.inputs['tst_viewer.exe']) {
        throw 'The reference test driver changed.'
    }
    foreach ($key in $old.inputs.Keys | Where-Object { $_ -match '\.dll$|^QuickViewer\.exe$' }) {
        if ((Get-FileHash -LiteralPath "$($old.runtime)/$key").Hash -ne $old.inputs[$key]) {
            throw "Reference runtime changed: $key"
        }
    }
    foreach ($key in (@($run.inputs.Keys) + @($old.inputs.Keys) | Sort-Object -Unique)) {
        # Reader checks run separately from the timed viewer workloads.
        # Old reference builds used a different private loader corpus.
        if ($key -match '^(fixtures/|reference/|loader/)|\.(exe|dll)$') { continue }
        if ($run.inputs[$key] -ne $old.inputs[$key]) { throw "Workload differs: $key" }
    }
    $oldQt = $old.host.qtBin
    if (!$oldQt) {
        # Phase 0–2 receipts recorded the kit in the viewer configuration command.
        $oldQt = Split-Path -Parent ($old.commands | Where-Object log -eq 'configure-viewer.log').exe
    }
    if ((Get-Item "$oldQt/Qt6Core.dll").VersionInfo.FileVersion -ne $old.host.qt) {
        throw 'Reference Qt kit changed.'
    }
    $run.reference = [ordered]@{
        record = $record
        sha256 = (Get-FileHash -LiteralPath $record).Hash
        revision = $old.revision
        runtime = $old.runtime
    }
    $envOld = $Environment.Clone()
    $envOld.PATH = "$($old.runtime);$oldQt;$env:SystemRoot\System32;$env:SystemRoot"
    $envOld.QT_PLUGIN_PATH = "$($old.runtime);$oldQt/../plugins"
    $envOld.QV_TEST_BIN = $old.runtime
    @{ driver = $driver; environment = $envOld }
}

function Invoke-ViewerGroup([string]$Name, [string]$Driver, [hashtable]$Environment, [string]$Index) {
    Invoke-ViewerTrial $Name $Driver $Environment $Index 'Bilinear'
    if ($ProfileFocus -eq 'Display') {
        foreach ($mode in 'NearestNeighbor','CpuBicubic','CpuSpline16','CpuSpline36','CpuLanczos3',
                          'CpuMks2021','CpuEwaLanczosSharp','CpuEwaRobidouxSharp','CpuArea') {
            Invoke-ViewerTrial "$Name-$mode" $Driver $Environment "$Index-$mode" $mode
        }
    }
}

function Invoke-ViewerTrial([string]$Name, [string]$Driver, [hashtable]$Environment, [string]$Index, [string]$Effect) {
    $profile = (New-Item -ItemType Directory "$runDir/$Name").FullName
    Copy-Item -LiteralPath $Driver -Destination $profile
    Copy-Item "$root/QuickViewer/database", "$root/QuickViewer/shaders" $profile -Recurse
    # Reproduce the app-local translation layout, using the deployed
    # catalogs when testing a stage and the repo catalogs for a developer build.
    $catalogs = if (Test-Path "$($Environment.QV_TEST_BIN)/Qt6Core.dll") {
        "$($Environment.QV_TEST_BIN)/translations"
    } else {
        "$root/QuickViewer/translations"
    }
    $translations = (New-Item -ItemType Directory "$profile/translations").FullName
    foreach ($file in 'languages.ini','quickviewer_es.qm','quickviewer_en.qm','quickviewer_zh.qm','qt_es.qm') {
        # windeployqt merges the Qt translations into qt_es.qm. The SDK's
        # tiny qt_es.qm references separate modules. Use its widget catalog here.
        $source = if ($file -eq 'qt_es.qm' -and $catalogs -eq "$root/QuickViewer/translations") {
            "$qtBin/../translations/qtbase_es.qm"
        } else {
            "$catalogs/$file"
        }
        Copy-Item -LiteralPath $source -Destination "$translations/$file"
        if ($Name -in 'viewer-1', 'viewer-reference-1') {
            Add-RunInput "fixtures/$Name/translations/$file" "$translations/$file"
        }
    }
    # The Windows transport uses USERNAME to build its pipe name.
    $Environment = $Environment.Clone()
    $Environment.QV_TEST_HANDOFF = '0'
    $Environment.QV_PROFILE_FOCUS = $ProfileFocus
    if ($ProfileFocus -eq 'Scale') {
        $Environment.QV_SCALE_TRIAL = $Index -replace '^reference-',''
    }
    if ($ProfileFocus -eq 'Display' -and $Effect) {
        $ini = "[Shader]`nEffect=$Effect`n[View]`nMaxImagesCache=6`nDontShrinkForLargeImage=true"
        Set-Content -LiteralPath "$profile/quickviewer.ini" -Encoding utf8 -Value $ini
    }
    if ($Name -like 'viewer-routing*') {
        $Environment.USERNAME = "QV-verify-$([guid]::NewGuid())"
        $Environment.QV_TEST_HANDOFF = '1'
        $Environment.QV_PROFILE_FOCUS = ''
        Copy-Item -LiteralPath "$($Environment.QV_TEST_BIN)/QuickViewer.exe" -Destination $profile
        Set-Content -LiteralPath "$profile/quickviewer.ini" -Encoding utf8 -Value "[File]`nProhibitMultipleRunning=true`n[View]`nTopWindowWhenRunWithAssoc=false"
    }
    $Environment.QV_TEST_VIEWER = $profile.Replace('\', '/')
    $launch = (New-Item -ItemType Directory "$profile/launch").FullName
    Copy-Item "$runDir/start.png" $launch
    if ($Name -match '^viewer-(reference-)?[0-9]+$') {
        # Each candidate and reference trial needs its own linked-folder fixture.
        $source = (New-Item -ItemType Directory -Path "$profile/links/source-pages").FullName
        try {
            New-Item -ItemType SymbolicLink -Path "$profile/links/linked-pages" -Target $source -ErrorAction Stop | Out-Null
        } catch {
            # Creating symbolic links requires Developer Mode on some Windows hosts.
            New-Item -ItemType Junction -Path "$profile/links/linked-pages" -Target $source | Out-Null
        }
    }
    try {
        $run.host["cpuBefore$Index"] = (Get-CimInstance Win32_PerfFormattedData_PerfOS_Processor -Filter "Name='_Total'").PercentProcessorTime
    } catch {
        $run.host["cpuBefore$Index"] = $null
    }
    Invoke-QtTest $Name "$profile/tst_viewer.exe" $profile "$profile/viewer.xml" @("$launch/start.png") $Environment
    if (!$ProfileFocus -and $Name -in 'viewer-1', 'viewer-reference-1') {
        $prefix = if ($Name -eq 'viewer-1') { '' } else { 'reference/' }
        foreach ($fixture in Get-ChildItem "$profile/fixtures" -Recurse -File) {
            $relative = [IO.Path]::GetRelativePath($profile, $fixture.FullName).Replace('\', '/')
            Add-RunInput "$prefix$relative" $fixture.FullName
        }
    }
}

function Invoke-QtTest([string]$Name, [string]$Exe, [string]$Directory, [string]$Report,
                       [string[]]$Arguments, [hashtable]$Environment) {
    # Windows searches System32 before PATH. Give each disposable test
    # executable the exact CRT from the runtime under test.
    foreach ($dll in Get-ChildItem -LiteralPath $Environment.QV_TEST_BIN -File -Filter '*.dll') {
        if ($dll.Name -match '^(msvcp|vcruntime|vccorlib|concrt)140') {
            Copy-Item -LiteralPath $dll.FullName -Destination $Directory
        }
    }
    try {
        $limit = if ($Name -like 'viewer-*') { 120 + 10 * $NavigationCycles } else { 120 }
        Invoke-VerifiedProcess $Name $Exe $Arguments $Directory $limit $Environment
    } finally {
        if (Test-Path -LiteralPath $Report) {
            $xml = [xml]::new()
            try { $xml.Load($Report) } catch {
                # Preserve the process error when a crash truncates the XML.
                if (!$run.commands[-1].exitCode) { throw }
                Write-Warning "Incomplete report: $Report"
            }
            $counts = [ordered]@{}
            foreach ($outcome in 'pass', 'fail', 'skip', 'xfail', 'xpass') {
                $counts[$outcome] = $xml.SelectNodes("//Incident[@type='$outcome']").Count
            }
            $run.suites[$Name] = $counts
            Write-Host "$Name passed $($counts.pass), failed $($counts.fail), skipped $($counts.skip)"
        }
    }
    if (!$run.suites[$Name].pass -or $counts.fail -or $counts.xpass) { throw "Check $Report" }
}

try {
    if ($Build) {
        foreach ($codec in 'jxl','heif') {
            if ($codec -in $disabled) { continue }
            $probe = (New-Item -ItemType Directory "$runDir/missing-$codec").FullName
            $flags = $config + @('-B', $probe, "-D$($codec.ToUpperInvariant())_ROOT=$probe/absent")
            Invoke-VerifiedProcess "missing-$codec" $cmake $flags $probe 120 -ExpectedError "Incomplete lib$codec SDK"
        }
        Invoke-VerifiedProcess configure $cmake ($config + @('-B',$buildPath)) $buildPath 180
    }
    $cache = Get-Content -LiteralPath "$buildPath/CMakeCache.txt" -Encoding utf8
    if (!$ProfileViewer -and ($cache -match '^QV_PROFILE_VIEWER:BOOL=ON$')) {
        throw 'Use -ProfileViewer with a profiling build or select a normal build directory.'
    }
    foreach ($key in $settings.Keys) {
        if (!($cache -match "^${key}:[A-Z_]+=$([regex]::Escape($settings[$key]))$")) {
            throw "Build setting $key differs from $($settings[$key]). Use a fresh build directory."
        }
    }
    if ($Build -or $Rebuild) {
        Invoke-VerifiedProcess build $cmake @('--build',$buildPath,'--parallel',"$Jobs") $buildPath 1500
    }
    . "$PSScriptRoot/archive-checks.ps1"
    Assert-ArchiveBuild $buildPath
    Assert-ArchivePayload $bin
    Add-RunInput 'QuickViewer.exe' "$bin/QuickViewer.exe"
    foreach ($inputFile in Get-ChildItem -LiteralPath $bin -File -Recurse -Filter '*.dll') {
        $relative = [IO.Path]::GetRelativePath($bin, $inputFile.FullName).Replace('\', '/')
        Add-RunInput $relative $inputFile.FullName
    }
    if (!$run.inputs['QSVGNative0.dll']) { throw "Missing $bin/QSVGNative0.dll" }
    foreach ($zip in Get-ChildItem "$root/qvtest/data" -Filter '*.zip') {
        Add-RunInput $zip.Name $zip.FullName
    }
    foreach ($book in 'pages.7z', 'pages.cbz') {
        Add-RunInput "loader/$book" "$root/qvtest/data/$book"
    }
    $archiveTests = "$runDir/archive-tests"
    & "$PSScriptRoot/prepare-archive-fixtures.ps1" -Destination $archiveTests
    foreach ($file in Get-ChildItem -LiteralPath $archiveTests -File) {
        Add-RunInput "loader/$($file.Name)" $file.FullName
    }
    $suites = @('fileloadertest')
    $optional = [ordered]@{ jpegxl = 'jxl'; heif = 'heif' }
    foreach ($suite in $optional.Keys) {
        $codec = $optional[$suite]
        $plugin = "imageformats/q$codec.dll"
        if ($codec -in $disabled) {
            if (Test-Path -LiteralPath "$bin/$plugin") { throw "Unexpected plugin $plugin" }
            $run.suites[$suite] = @{ skipped = 'disabled at configure time' }
            Write-Host "$suite skipped (disabled at configure time)"
        } else {
            foreach ($name in $plugin, "$codec.dll") {
                if (!$run.inputs[$name]) { throw "Missing $bin/$name" }
            }
            $suites += $suite
        }
    }
    if ('heif' -notin $disabled) {
        foreach ($sample in Get-ChildItem "$root/build/heif-samples" -File) {
            Add-RunInput $sample.Name $sample.FullName
        }
    }
    $environment = @{
        PATH = "$bin;$qtBin;$env:SystemRoot\System32;$env:SystemRoot"
        QT_PLUGIN_PATH = $bin
        QV_TEST_BIN = $bin
        QV_TEST_ARCHIVES = $archiveTests
        QV_TEST_JXL_ENABLED = [int]('jxl' -notin $disabled)
        QV_TEST_HEIF_ENABLED = [int]('heif' -notin $disabled)
    }
    foreach ($suite in $suites) {
        $report = "$runDir/$suite.xml"
        $test = (New-Item -ItemType Directory "$runDir/$suite").FullName
        Copy-Item "$buildPath/bin/tst_$suite.exe" $test
        Invoke-QtTest $suite "$test/tst_$suite.exe" $test $report @('-o', "$report,xml", '-o', '-,txt') $environment
    }
    if ($ViewerRuns) {
        $environment.QV_FUNCTIONAL_ONLY = [int]$ViewerChecks.IsPresent
        Add-RunInput 'tst_viewer.exe' "$buildPath/bin/tst_viewer.exe"
        $environment.QT_QPA_PLATFORM = 'offscreen'
        $environment.QT_QPA_FONTDIR = "$env:WINDIR\Fonts"
        $environment.QT_PLUGIN_PATH = "$bin;$qtBin/../plugins"
        $environment.QV_NAVIGATION_CYCLES = "$NavigationCycles"
        $environment.QV_TEST_ZIP = "$root/qvtest/data/deflate-utf8.zip"
        $environment.QV_TEST_HEIF = if ('heif' -in $disabled) { '' } else { "$root/build/heif-samples" }
        if ($WorkloadDir) {
            $environment.QV_WORKLOAD = (Resolve-Path -LiteralPath $WorkloadDir).Path
            foreach ($file in Get-ChildItem -LiteralPath $environment.QV_WORKLOAD -File) {
                Add-RunInput "extra/$($file.Name)" $file.FullName
            }
        } else {
            $environment.QV_WORKLOAD = ''
        }
        $startImage = if ($LargeStartup) { [Drawing.Bitmap]::new(2980, 4160) }
                      else { [Drawing.Bitmap]::new(600, 900) }
        $graphics = [Drawing.Graphics]::FromImage($startImage)
        try {
            $graphics.Clear([Drawing.Color]::Magenta)
            if ($ProfileFocus -eq 'Display') {
                $graphics.FillRectangle([Drawing.Brushes]::Blue, 0, 0, 310, 245)
            }
            $startImage.Save("$runDir/start.png", [Drawing.Imaging.ImageFormat]::Png)
        } finally {
            $graphics.Dispose()
            $startImage.Dispose()
        }
        Add-RunInput 'start.png' "$runDir/start.png"
        if ($ProfileFocus -eq 'Display') {
            # One immutable folder for both sides. The requested page is in
            # the middle. Jump beyond the cache to a large JPEG.
            $folder = (New-Item -ItemType Directory "$runDir/display").FullName
            $environment.QV_DISPLAY_DIR = $folder
            Copy-Item "$runDir/start.png" "$folder/0512.png"
            $next = [Drawing.Bitmap]::new(3600,2400)
            $graphics = [Drawing.Graphics]::FromImage($next)
            try {
                $graphics.Clear([Drawing.Color]::FromArgb(50,166,98))
                $graphics.FillRectangle([Drawing.Brushes]::Orange, 0, 0, 810, 475)
                $next.Save("$folder/0700.jpg", [Drawing.Imaging.ImageFormat]::Jpeg)
            } finally {
                $graphics.Dispose()
                $next.Dispose()
            }
            Add-RunInput 'display/0700.jpg' "$folder/0700.jpg"
            $tiny = [Drawing.Bitmap]::new(16,16)
            try { $tiny.Save("$folder/0000.png", [Drawing.Imaging.ImageFormat]::Png) }
            finally { $tiny.Dispose() }
            Add-RunInput 'display/0000.png' "$folder/0000.png"
            foreach ($i in 1..1023) {
                if ($i -notin 512,700) { [IO.File]::Copy("$folder/0000.png", ("$folder/{0:D4}.png" -f $i)) }
            }
        }
        if ($ReferenceRun) { $reference = Get-ReferenceViewer $ReferenceRun $environment }
        for ($i = 1; $i -le $ViewerRuns; $i++) {
            # Warm both once, then alternate which build goes first in each pair.
            if ($ReferenceRun -and $i % 2 -eq 1) {
                Invoke-ViewerGroup "viewer-reference-$i" $reference.driver $reference.environment "reference-$i"
            }
            Invoke-ViewerGroup "viewer-$i" "$buildPath/bin/tst_viewer.exe" $environment $i
            if ($ReferenceRun -and $i % 2 -eq 0) {
                Invoke-ViewerGroup "viewer-reference-$i" $reference.driver $reference.environment "reference-$i"
            }
        }
        # Additional client processes have their own trial and profile.
        # Keep their startup cost outside the navigation measurements.
        for ($i = 1; $i -le $RoutingRuns; $i++) {
            Invoke-ViewerTrial "viewer-routing-$i" "$buildPath/bin/tst_viewer.exe" $environment "routing-$i"
        }
    }
    $run.result = 'passed'
} catch {
    $run.result = 'failed'
    $run.error = $_.Exception.Message
    throw
} finally {
    $run.finishedUtc = [DateTime]::UtcNow.ToString('o')
    Save-Run
}
