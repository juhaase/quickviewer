#Requires -Version 7.4
param(
    [switch]$WithTestImages,
    [ValidateRange(1,64)][int]$Jobs = [Math]::Min(12, [Environment]::ProcessorCount)
)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
. "$PSScriptRoot/dependency-sdk.ps1"
$root = (Resolve-Path "$PSScriptRoot/..").Path
if ($env:VSCMD_ARG_TGT_ARCH -ne 'x64') { throw 'Enter the MSVC x64 environment first.' }
$src = "$root/qheif/libheif"
if (!(Test-Path "$src/CMakeLists.txt")) { throw 'Run git submodule update --init -- qheif/libheif' }
$meson = (Get-Command meson.exe).Source
$build = "$root/build"
$id = [guid]::NewGuid()
$work = (New-Item -ItemType Directory "$build/heif-$id").FullName
$prefix = "$work/sdk"
$sources = Expand-DecoderSources heif $work
$de265 = $sources.libde265
$dav1d = $sources.dav1d

# ENABLE_DECODER controls the dec265 command-line program.
Install-CodecLibrary $de265 "$work/de265" $prefix $Jobs @('-DENABLE_SDL=OFF','-DENABLE_DECODER=OFF')
uv run --no-project --no-python-downloads --offline $meson setup "$work/av1" $dav1d `
    --buildtype=release --default-library=shared "--prefix=$prefix" --libdir=lib --wrap-mode=nodownload `
    -Db_vscrt=md -Dc_link_args=/Brepro -Denable_asm=true -Denable_tests=false -Denable_tools=false -Denable_docs=false
if ($LASTEXITCODE) { throw 'dav1d configuration failed. Check Meson and NASM.' }
& ninja -C "$work/av1" -j $Jobs install
if ($LASTEXITCODE) { throw 'dav1d build failed' }

# Bind libheif to the two decoders from this build even if other SDKs are installed.
Install-CodecLibrary $src "$work/heif" $prefix $Jobs @(
    '-C', "$root/qheif/libheif.cmake", '-DCMAKE_DISABLE_FIND_PACKAGE_PkgConfig=ON',
    "-DLIBDE265_INCLUDE_DIR=$prefix/include", "-DLIBDE265_LIBRARY=$prefix/lib/de265.lib",
    "-DDAV1D_INCLUDE_DIR=$prefix/include", "-DDAV1D_LIBRARY=$prefix/lib/dav1d.lib",
    '-DPLUGIN_DIRECTORY=libheif'
)
$sdk = (New-Item -ItemType Directory "$build/deps/libheif-stage-$id").FullName
Copy-CodecSdk heif $prefix $sdk libheif @('heif')
Copy-Item -LiteralPath "$src/COPYING" -Destination "$sdk/licenses/heif-COPYING"
Copy-Item -LiteralPath "$de265/COPYING" -Destination "$sdk/licenses/libde265-COPYING"
Copy-Item -LiteralPath "$dav1d/COPYING" -Destination "$sdk/licenses/dav1d-COPYING"
Publish-DependencySdk libheif $sdk

if ($WithTestImages) {
    $samples = New-Item -ItemType Directory -Force "$build/heif-samples"
    $raw = 'https://raw.githubusercontent.com'
    $avif = "$raw/AOMediaCodec/libavif/v1.4.2"
    $pillow = "$raw/bigcat88/pillow_heif/40f34d4f14516c958334044321c1472c33b4e817/tests/images/heif"
    function Get-HeifSample($source, $name, $sha256) {
        Get-VerifiedFile "$source/$name" "$samples/$name" $sha256
    }
    Copy-Item -LiteralPath "$src/examples/example.heic","$src/examples/example.avif",
                           "$src/tests/data/clap_cropped.heic" -Destination $samples
    Get-HeifSample $pillow RGBA_12__128x128.heif 7baf5a4e786fa381ac3e7675fd8245c886dadd4ef5c006bccfc6ac7f901a39f5
    Get-HeifSample "$avif/tests/data" abc_color_irot_alpha_irot.avif b371cc88244a873131e4d10ff9363d71ce4f41cf333bd4a491b38d970d9abd3b
    Get-HeifSample "$avif/tests/data" colors-animated-8bpc-alpha-exif-xmp.avif c2e38681057c15009c4b76ea08cea68cdde80806abd41d42a646f697bf5aabb2
    Get-HeifSample "$avif/android_jni/avifandroidjni/src/androidTest/assets/animated_avif" Chimera-AV1-10bit-480x270.avif 871eb363161af2f00f59b745f8ca88661508982b2190e27ab4c6b46390a7125f
}
