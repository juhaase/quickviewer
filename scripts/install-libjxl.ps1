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
# Keep libjxl's __FILE__ diagnostics relative to the upstream source tree.
Install-CodecLibrary $src $work "$work/sdk" $Jobs @(
    '-C', "$root/qjxl/libjxl.cmake", "-DCMAKE_CXX_FLAGS_INIT=/d1trimfile:`"$src`""
)
Copy-CodecSdk jxl "$work/sdk" $sdk jxl @('jxl','jxl_cms')
foreach ($component in 'jpeg-xl','brotli','highway','skcms') {
    Copy-Item -LiteralPath "$work/LICENSE.$component" -Destination "$sdk/licenses"
}
Publish-DependencySdk libjxl $stage
