#Requires -Version 7.4
# Build the pinned shared library for both Release and Debug Qt plugins.
param([ValidateRange(1,64)][int]$Jobs = [Math]::Min(12, [Environment]::ProcessorCount))

$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/dependency-sdk.ps1"
$root = (Resolve-Path "$PSScriptRoot/..").Path
if ($env:VSCMD_ARG_TGT_ARCH -ne 'x64') { throw 'Enter the MSVC x64 environment first.' }
$src = "$root/qjxl/libjxl"
foreach ($path in 'CMakeLists.txt','third_party/brotli/CMakeLists.txt',
                    'third_party/highway/CMakeLists.txt','third_party/skcms/skcms.h') {
    if (!(Test-Path -LiteralPath "$src/$path")) {
        throw "Missing $path in qjxl/libjxl. Initialize the libjxl submodules as shown in HowToBuild.md."
    }
}

$id = [guid]::NewGuid()
$work = "$root/build/jxl-$id"
$stage = (New-Item -ItemType Directory "$root/build/deps/libjxl-stage-$id").FullName
$sdk = "$stage/x64-windows"
& cmake -S $src -B $work -G Ninja -C "$root/qjxl/libjxl.cmake" -DCMAKE_BUILD_TYPE=Release `
    -DCMAKE_SHARED_LINKER_FLAGS=/Brepro "-DCMAKE_INSTALL_PREFIX=$sdk"
if ($LASTEXITCODE) { throw 'libjxl configuration failed. Check the x64 compiler environment.' }
& cmake --build $work --parallel $Jobs --target install
if ($LASTEXITCODE) { throw 'libjxl build failed' }

$licenses = New-Item -ItemType Directory "$sdk/licenses"
foreach ($component in 'jpeg-xl','brotli','highway','skcms') {
    Copy-Item -LiteralPath "$work/LICENSE.$component" -Destination $licenses
}
foreach ($dll in Get-Content "$root/qjxl/runtime.txt" -Encoding utf8) {
    if (!(Test-Path -LiteralPath "$sdk/bin/$dll")) { throw "Missing libjxl runtime $dll" }
}
foreach ($file in 'include/jxl/decode.h','lib/jxl.lib','lib/jxl_cms.lib') {
    if (!(Test-Path -LiteralPath "$sdk/$file")) { throw "Missing $file" }
}
Publish-DependencySdk libjxl $stage
