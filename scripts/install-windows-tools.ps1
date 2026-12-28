#Requires -Version 7.4
# Install an isolated Windows x64 kit. Existing versions stay available.
[CmdletBinding()]
param(
    [ValidateSet('qt','msvc','winsdk','nsis','halide','cmake','ninja','nasm','meson')]
    [string[]]$Component = @('qt','msvc','winsdk','nsis','halide','cmake','ninja','nasm','meson'),
    [string]$SevenZip = "$env:ProgramFiles\7-Zip\7z.exe",
    [string]$Cache = "$PSScriptRoot/../build/downloads"
)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
. "$PSScriptRoot/verified-download.ps1"
$tools = Get-Content "$PSScriptRoot/windows-tools.json" -Raw -Encoding utf8 | ConvertFrom-Json -AsHashtable
$base = (New-Item -ItemType Directory -Force "$PSScriptRoot/../build/tools").FullName
$Cache = (New-Item -ItemType Directory -Force $Cache).FullName
function Get-ToolArchive($Archive) {
    $file = Join-Path $Cache ([IO.Path]::GetFileName(([uri]$Archive.url).AbsolutePath))
    Get-VerifiedFile $Archive.url $file $Archive.sha256
    return $file
}

foreach ($name in $Component) {
    $spec = $tools[$name]
    $target = "$base/$name-$($spec.version)"
    if (Test-Path -LiteralPath $target) {
        Write-Host "Keeping $target. Move it aside for a fresh installation."
        continue
    }
    $stage = (New-Item -ItemType Directory "$base/$name-$([guid]::NewGuid())").FullName
    foreach ($archive in $spec.archives) {
        $file = Get-ToolArchive $archive
        if ($name -eq 'meson') {
            # Ninja retains the path to Meson for resource and version generation.
            # A temporary 'uv run --with' environment disappears after setup.
            uv venv --no-project --no-python-downloads --relocatable $stage
            if ($LASTEXITCODE) { throw 'Meson requires uv and an installed Python 3.' }
            uv pip install --offline --no-deps --python "$stage/Scripts/python.exe" $file
            if ($LASTEXITCODE) { throw 'Could not install the verified Meson wheel' }
            continue
        }
        $options = @()
        if ($name -eq 'msvc') { $options += 'Contents/VC/*' }
        & $SevenZip x -y -bd -bso0 "-o$stage" $file @options
        $rc = $LASTEXITCODE
        if ($rc) { throw "Extraction failed ($rc): $file" }
    }
    switch ($name) {
        'qt' {
            # qmake itself needs the CRT, even for a Qt-only installation.
            # Put it beside the tools before the first version query.
            $runtime = @($tools.msvc.archives | Where-Object url -Like '*.CRT.Redist.X64.base.vsix')
            if ($runtime.Count -ne 1) { throw 'Expected one pinned x64 CRT archive' }
            $file = Get-ToolArchive $runtime[0]
            & $SevenZip e -y -bd -bso0 "-o$stage/bin" $file 'Contents/VC/Redist/MSVC/*/x64/Microsoft.VC*.CRT/*.dll'
            $rc = $LASTEXITCODE
            if ($rc -or !(Test-Path "$stage/bin/msvcp140.dll")) { throw "Cannot deploy the Qt tools' runtime ($rc)" }
            Set-Content -LiteralPath "$stage/bin/qt.conf" -Encoding utf8 -Value '[Paths]', 'Prefix=..'
            $version = & "$stage/bin/qmake.exe" -query QT_VERSION
            $rc = $LASTEXITCODE
            if ($rc -or $version -ne $spec.version) { throw "Unexpected Qt version: $version" }
        }
        'msvc' {
            $version = ([version]$spec.version).ToString(2)
            if (!(Test-Path "$stage/Contents/VC/Tools/MSVC/$version/bin/Hostx64/x64/cl.exe")) {
                throw 'Missing MSVC x64 compiler'
            }
        }
        'winsdk' {
            # The x64 NuGet package lays the import libraries next to Include.
            $version = ([version]$spec.version).ToString(3) + '.0'
            $lib = New-Item -ItemType Directory "$stage/c/Lib/$version"
            foreach ($part in 'um','ucrt') {
                Move-Item -LiteralPath "$stage/c/$part" -Destination $lib.FullName
            }
        }
        'halide' {
            # The wheel also distributes the standalone Windows C++ SDK.
            $stage = "$stage/halide"
            foreach ($path in 'bin/Halide.dll','include/Halide.h','lib/Halide.lib',
                              'lib/Halide_GenGen.lib','share/doc/Halide/LICENSE.txt') {
                if (!(Test-Path -LiteralPath "$stage/$path")) { throw "Missing $path" }
            }
        }
        'cmake' {
            $stage = "$stage/cmake-$($spec.version)-windows-x86_64"
            if (!(Test-Path "$stage/bin/cmake.exe")) { throw 'Missing CMake' }
        }
        'ninja' {
            if (!(Test-Path "$stage/ninja.exe")) { throw 'Missing Ninja' }
        }
        'nasm' {
            $stage = "$stage/nasm-$($spec.version)"
            if (!(Test-Path "$stage/nasm.exe")) { throw 'Missing NASM' }
        }
        'meson' {
            if (!(Test-Path "$stage/Scripts/meson.exe")) { throw 'Missing Meson' }
        }
        'nsis' {
            $stage = "$stage/nsis-$($spec.version)"
            $version = & "$stage/makensis.exe" /VERSION
            $rc = $LASTEXITCODE
            if ($rc -or $version -ne "v$($spec.version)") { throw "Unexpected NSIS version: $version" }
        }
    }
    Move-Item -LiteralPath $stage -Destination $target
    Write-Host "Installed $name $($spec.version) in $target"
}
