#Requires -Version 7.4
# Check the actual NSIS payload without installing over a user's QuickViewer.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Stage,
    [Parameter(Mandatory)][string]$Installer,
    [string]$SevenZip = "$env:ProgramFiles\7-Zip\7z.exe"
)

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/archive-checks.ps1"
. "$PSScriptRoot/distribution.ps1"
$root = (Resolve-Path "$PSScriptRoot/..").Path
$stage = (Resolve-Path -LiteralPath $Stage).Path
$installer = (Resolve-Path -LiteralPath $Installer).Path
$work = (New-Item -ItemType Directory "$root/build/package-checks/$([datetime]::UtcNow.ToString('yyyyMMddTHHmmssfffffffZ'))").FullName
Write-Host "Evidence: $work"
$runtime = "$work/payload"
$record = [ordered]@{
    installer = $installer
    sha256 = (Get-FileHash -LiteralPath $installer).Hash
    stage = $stage
    files = [ordered]@{}
    launches = @()
    result = 'incomplete'
}

# Process.MainWindowTitle excludes hidden windows. Inspect only the child we
# launched and send WM_CLOSE to the window with the expected viewer caption.
if (!('ViewerWindow' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public class ViewerWindow {
    delegate bool Callback(IntPtr window, IntPtr data);
    [DllImport("user32.dll")] static extern bool EnumThreadWindows(uint id, Callback cb, IntPtr data);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetWindowText(IntPtr hwnd, StringBuilder s, int n);
    [DllImport("user32.dll")] static extern bool PostMessage(IntPtr hwnd, uint msg, IntPtr w, IntPtr l);
    IntPtr handle;
    public string Title = "";
    public bool Close() => PostMessage(handle, 0x10, IntPtr.Zero, IntPtr.Zero);
    public void Scan(uint tid) {
        EnumThreadWindows(tid, (h, unused) => {
            var title = new StringBuilder(512);
            GetWindowText(h, title, title.Capacity);
            if (title.ToString().EndsWith(" - QuickViewer")) {
                handle = h;
                Title = title.ToString();
            }
            return true;
        }, IntPtr.Zero);
    }
}
'@
}

function Test-ViewerFile([string]$Image, [string]$Expected, [string[]]$Modules) {
    $psi = [Diagnostics.ProcessStartInfo]::new("$runtime/QuickViewer.exe")
    $psi.WorkingDirectory = $runtime
    $psi.UseShellExecute = $false
    $psi.WindowStyle = 'Hidden'
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.ArgumentList.Add($Image)
    foreach ($key in @($psi.Environment.Keys)) {
        if ($key -match '^(QT|QML|QTDIR|QV_)') { [void]$psi.Environment.Remove($key) }
    }
    $psi.Environment['PATH'] = "$env:WINDIR\System32;$env:WINDIR"
    $psi.Environment['QT_QPA_PLATFORM'] = 'windows'
    $p = [Diagnostics.Process]::Start($psi)
    $stdout = $p.StandardOutput.ReadToEndAsync()
    $stderr = $p.StandardError.ReadToEndAsync()
    $launch = [ordered]@{ image = Split-Path -Leaf $Image; required = $Modules; loaded = @{} }
    $record.launches += $launch
    try {
        $clock = [Diagnostics.Stopwatch]::StartNew()
        do {
            Start-Sleep -Milliseconds 100
            $p.Refresh()
            if ($p.HasExited) { throw "Early exit ($($p.ExitCode)): $Image" }
            $window = [ViewerWindow]::new()
            foreach ($thread in $p.Threads) { $window.Scan($thread.Id) }
            $launch.title = $window.Title
            if ($launch.title.Contains($Expected)) { break }
        } while ($clock.Elapsed.TotalSeconds -lt 20)
        if (!$launch.title.Contains($Expected)) { throw "Expected $Expected in title '$($launch.title)'" }
        foreach ($module in $p.Modules) {
            if ($module.ModuleName -match $obsoleteArchiveName) { throw "Obsolete archive module $($module.ModuleName)" }
            if ($module.ModuleName -match '^(Qt6|qwindows|qsvg|qjxl|qheif|qsqlite|archive\.|unarr\.|jxl|heif\.|dav1d|libde265|aom\.|brotli|libsharpyuv|msvcp140|vcruntime140)') {
                $path = [IO.Path]::GetRelativePath($runtime, $module.FileName)
                if ($path.StartsWith('..') -or [IO.Path]::IsPathRooted($path)) { throw "External module: $path" }
                $launch.loaded[$module.ModuleName] = $path
            }
        }
        foreach ($name in $Modules) {
            if (!$launch.loaded[$name]) { throw "Did not load $name for $Image" }
        }
        if (!$window.Close() -or !$p.WaitForExit(15000)) { throw 'Packaged viewer did not close' }
        $launch.exitCode = $p.ExitCode
        if ($p.ExitCode) { throw "Viewer exited with $($p.ExitCode)" }
        Write-Host "Opened and closed $($launch.title)"
    } finally {
        if (!$p.HasExited) { $p.Kill($true); $p.WaitForExit() }
        $p.Dispose()
        $stdout.Result, $stderr.Result | Set-Content "$work/$($launch.image).log" -Encoding utf8
    }
}

try {
    & $SevenZip x $installer "-o$runtime" -y *> "$work/extract.log"
    $rc = $LASTEXITCODE
    if ($rc) { throw "7-Zip extraction failed ($rc)" }
    Assert-ArchivePayload $runtime -WithNotices
    Assert-DistributionNotices $runtime
    foreach ($file in Get-ChildItem -LiteralPath $stage -Recurse -File) {
        $relative = [IO.Path]::GetRelativePath($stage, $file.FullName)
        $copy = Join-Path $runtime $relative
        $digest = (Get-FileHash -LiteralPath $copy).Hash
        if ($digest -ne (Get-FileHash -LiteralPath $file.FullName).Hash) {
            throw "Payload differs from staging: $relative"
        }
        $item = [ordered]@{ sha256 = $digest }
        if ($file.Extension -in '.dll','.exe') {
            $item.version = $file.VersionInfo.FileVersion
            $pe = [IO.BinaryReader]::new([IO.File]::OpenRead($copy))
            try {
                $pe.BaseStream.Position = 0x3c
                $pe.BaseStream.Position = $pe.ReadUInt32()
                if ($pe.ReadUInt32() -ne 0x4550 -or $pe.ReadUInt16() -ne 0x8664) {
                    throw "Expected an x64 executable: $relative"
                }
            } finally { $pe.Dispose() }
        }
        $record.files[$relative] = $item
    }
    foreach ($file in Get-ChildItem -LiteralPath $runtime -Recurse -File) {
        $relative = [IO.Path]::GetRelativePath($runtime, $file.FullName)
        if (!$relative.StartsWith('$PLUGINSDIR\') -and !(Test-Path -LiteralPath (Join-Path $stage $relative))) {
            throw "Unexpected payload file: $relative"
        }
    }
    Write-Host "Verified $($record.files.Count) staged files"
    if (Test-Path "$runtime/quickviewer.ini") { throw 'Unexpected user profile in installer' }
    Set-Content -LiteralPath "$runtime/quickviewer.ini" -Encoding utf8 -Value @'
[View]
TitleTextFormat=%p %s
ShowOptionViewOnStartup=NoViewStartup
[File]
ProhibitMultipleRunning=false
'@
    $images = (New-Item -ItemType Directory "$work/images").FullName
    Copy-Item "$root/build/heif-samples/example.heic", "$root/build/heif-samples/example.avif" $images
    $jxl = [Convert]::FromBase64String('/woAcBBQXAgIAAEAVABLGIsVwglsnILvAiEAKPnNTSX4rAA=')
    [IO.File]::WriteAllBytes("$images/small.jxl", $jxl)
    Copy-Item "$root/qvtest/data/deflate-utf8.zip" $images
    $common = @('Qt6Core.dll', 'Qt6Widgets.dll', 'qwindows.dll', 'qsqlite.dll', 'archive.dll', 'unarr.dll',
                'msvcp140.dll', 'vcruntime140.dll', 'vcruntime140_1.dll')
    Test-ViewerFile "$images/example.heic" 'example.heic 1280x854' ($common + 'qheif.dll','heif.dll','libde265.dll')
    Test-ViewerFile "$images/example.avif" 'example.avif 800x533' ($common + 'qheif.dll','heif.dll','dav1d.dll')
    Test-ViewerFile "$images/small.jxl" 'small.jxl 2x1' ($common + 'qjxl.dll','jxl.dll')
    Test-ViewerFile "$images/deflate-utf8.zip" 'test.bmp 600x600' $common
    $fixtures = "$work/archive-tests"
    & "$PSScriptRoot/prepare-archive-fixtures.ps1" -Destination $fixtures
    Add-Type -AssemblyName System.Drawing
    $sample = [Drawing.Image]::FromFile("$fixtures/test.jpg")
    try { $expected = "test.jpg $($sample.Width)x$($sample.Height)" } finally { $sample.Dispose() }
    foreach ($name in 'Rar.solid.rar','書籍.cbr','image.tar.xz') {
        Test-ViewerFile "$fixtures/$name" $expected $common
    }
    $record.result = 'passed'
} catch {
    $record.result = 'failed'
    $record.error = $_.Exception.Message
    throw
} finally {
    $record | ConvertTo-Json -Depth 7 | Set-Content "$work/package.json" -Encoding utf8
}
