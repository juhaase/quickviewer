#Requires -Version 7.4
# Generate the two CPU filters with the pinned Halide C++ SDK.
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/dependency-sdk.ps1"
$root = (Resolve-Path "$PSScriptRoot/..").Path
$tools = Get-Content "$PSScriptRoot/windows-tools.json" -Raw -Encoding utf8 | ConvertFrom-Json
$halide = (Resolve-Path "$root/build/tools/halide-$($tools.halide.version)").Path
$source = (Resolve-Path "$root/luminor/luminor/luminor_gen.cpp").Path
$cl = (Get-Command cl.exe).Source
$work = (New-Item -ItemType Directory "$root/build/luminor-$([guid]::NewGuid())").FullName
$stage = (New-Item -ItemType Directory "$root/build/deps/luminor-stage-$([guid]::NewGuid())").FullName
$oldPath = $env:PATH
Push-Location $work
try {
    # The /MD generators run from this directory. Windows searches it
    # before the system-wide CRT or the compiler's directory on PATH.
    if ($env:VCToolsRedistDir) {
        Copy-Item "$env:VCToolsRedistDir/x64/Microsoft.VC*.CRT/*.dll" $work
    }
    $env:PATH = "$halide/bin;$oldPath"
    foreach ($filter in 'luminor','luminor_rgba') {
        $defines = if ($filter -eq 'luminor_rgba') { '/DBUILD_RGBA' }
        & $cl /nologo /EHsc /std:c++17 /MD "/I$halide/include" "/Fe:make-$filter.exe" `
            $defines $source "$halide/lib/Halide_GenGen.lib" "$halide/lib/Halide.lib" `
            /link /SUBSYSTEM:CONSOLE /INCLUDE:main
        $rc = $LASTEXITCODE
        if ($rc) { throw "Cannot compile $filter generator ($rc)" }
        # A host target could require instructions unavailable on another PC.
        & "$work/make-$filter.exe" -g $filter -e 'static_library,c_header' -o . target=x86-64-windows-no_runtime
        $rc = $LASTEXITCODE
        if ($rc) { throw "Cannot generate $filter ($rc)" }
    }
    & "$work/make-luminor.exe" -r halide_runtime -e static_library -o . target=x86-64-windows
    $rc = $LASTEXITCODE
    if ($rc) { throw "Cannot generate Halide runtime ($rc)" }
} finally {
    $env:PATH = $oldPath
    Pop-Location
}

foreach ($file in 'luminor.lib','luminor.h','luminor_rgba.lib','luminor_rgba.h','halide_runtime.lib') {
    Copy-Item -LiteralPath "$work/$file" -Destination $stage
}
Copy-Item "$halide/include/HalideBuffer.h", "$halide/include/HalideRuntime.h" $stage
Copy-Item "$halide/share/doc/Halide/LICENSE.txt" "$stage/Halide.txt"
Publish-DependencySdk 'luminor' $stage
