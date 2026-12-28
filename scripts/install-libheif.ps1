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
$cache = (New-Item -ItemType Directory -Force "$build/downloads/heif").FullName

function Expand-DecoderSource($Url, $Sha256) {
    $file = Join-Path $cache ([IO.Path]::GetFileName($Url))
    Get-VerifiedFile $Url $file $Sha256
    tar.exe -xf $file -C $work
    if ($LASTEXITCODE) { throw "Cannot unpack $file" }
}

$de265 = 'libde265-1.1.3'
$dav1d = 'dav1d-1.5.5'
Expand-DecoderSource "https://github.com/strukturag/libde265/releases/download/v1.1.3/$de265.tar.gz" `
    '554228bd17788c99a7e63b37ab5634722190e6e2bf60c1dcb01cef328e133905'
Expand-DecoderSource "https://download.videolan.org/pub/videolan/dav1d/1.5.5/$dav1d.tar.xz" `
    'ca96b1d0ba3f01f55de7231d775892b64994ba061aaeeaaa4f662a390b3abf9e'

# ENABLE_DECODER controls the dec265 command-line program.
Install-CodecLibrary "$work/$de265" "$work/de265" $prefix $Jobs @('-DENABLE_SDL=OFF','-DENABLE_DECODER=OFF')
uv run --no-project --no-python-downloads --offline $meson setup "$work/av1" "$work/$dav1d" `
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
Copy-Item -LiteralPath "$work/$de265/COPYING" -Destination "$sdk/licenses/libde265-COPYING"
Copy-Item -LiteralPath "$work/$dav1d/COPYING" -Destination "$sdk/licenses/dav1d-COPYING"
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
