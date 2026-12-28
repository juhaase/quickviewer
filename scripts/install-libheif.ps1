# Unpack the Windows x64 libraries directly, without installing Conda.
param([switch]$WithTestImages)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$build = Join-Path $PSScriptRoot '../build'
$sdk = Join-Path $build 'deps/libheif'
$cache = Join-Path $build 'downloads/heif'
New-Item -ItemType Directory -Force $cache, "$sdk/bin", "$sdk/licenses" | Out-Null

function Get-VerifiedFile($url, $path, $sha256) {
    if (!(Test-Path -LiteralPath $path)) {
        Invoke-WebRequest -Uri $url -OutFile $path -TimeoutSec 180
    }
    if ((Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $sha256) {
        throw "Checksum mismatch. Remove $path and retry."
    }
}

# Each .conda file contains two Zstandard-compressed tar archives.
function Install-HeifLibrary($package, $dll, $sha256) {
    $file = "$cache/$package.conda"
    Get-VerifiedFile "https://conda.anaconda.org/conda-forge/win-64/$package.conda" $file $sha256
    $work = New-Item -ItemType Directory -Force "$cache/$package"
    tar.exe -xf $file -C $work
    $rc = $LASTEXITCODE
    if ($rc) { throw "Cannot unpack $file" }
    tar.exe -xf "$work/pkg-$package.tar.zst" -C $work
    $rc = $LASTEXITCODE
    if ($rc) { throw "Cannot unpack $package. Use tar.exe with Zstandard support." }
    tar.exe -xf "$work/info-$package.tar.zst" -C $work info/licenses
    $rc = $LASTEXITCODE
    if ($rc) { throw "Cannot extract licenses for $package" }
    Copy-Item -LiteralPath "$work/Library/bin/$dll.dll" -Destination "$sdk/bin" -Force
    foreach ($notice in Get-ChildItem "$work/info/licenses" -File) {
        Copy-Item -LiteralPath $notice.FullName -Destination "$sdk/licenses/$dll-$($notice.Name)" -Force
    }
    if ($dll -eq 'heif') {
        Copy-Item -LiteralPath "$work/Library/include" -Destination $sdk -Recurse -Force
        Copy-Item -LiteralPath "$work/Library/lib/heif.lib" -Destination $sdk -Force
    }
}

Install-HeifLibrary libheif-1.23.7-lgpl_h10b2816_4 heif ac7e9599038216ffe7faf7a5ab77a83ddcc9cbba11c139565577f6266a0da3e9
Install-HeifLibrary libde265-1.1.3-h18f690b_2 libde265 d6b1d6cfda7f14a3f3a29616a7f72630cd80ec3ebc72d6fd776089a5780d1ceb
Install-HeifLibrary libdav1d7-1.5.5-h7a3f0e1_0 dav1d 51e0bb208b7a2209b74e3169eb28fd3c2ccc7748f9c8e636769f0e509180f23f
Install-HeifLibrary aom-3.15.3-pl5321h06fc181_0 aom 302f726d93ad4c113a8f7b8d72b5d1bcf1ad3ff10950ee6161b99787025458da
Install-HeifLibrary libwebp-base-1.6.0-h4d5522a_1 libsharpyuv 4470d98d3178b0d45492eed4808afe421d2e7808352b8d06c2dc29166b75d94d
Write-Output "Installed libheif in $sdk"

if ($WithTestImages) {
    $samples = New-Item -ItemType Directory -Force "$build/heif-samples"
    $raw = 'https://raw.githubusercontent.com'
    $heif = "$raw/strukturag/libheif/v1.23.7"
    $avif = "$raw/AOMediaCodec/libavif/v1.4.2"
    $pillow = "$raw/bigcat88/pillow_heif/40f34d4f14516c958334044321c1472c33b4e817/tests/images/heif"
    function Get-HeifSample($source, $name, $sha256) {
        Get-VerifiedFile "$source/$name" "$samples/$name" $sha256
    }
    Get-HeifSample "$heif/examples" example.heic 7f8b363e4936c0666a25f64f3a92fda10bd8e5453be4592530b65a55dd98f3f2
    Get-HeifSample "$heif/examples" example.avif 54a0dc31d02b6f5d9d4b66027d4787861b7af15ffd8fab8eab963d10c5411469
    Get-HeifSample "$heif/tests/data" clap_cropped.heic 54c62d0cb9e3ee09537788f9af59fff245791a681a80a16b27da1c23488a8e29
    Get-HeifSample $pillow RGBA_12__128x128.heif 7baf5a4e786fa381ac3e7675fd8245c886dadd4ef5c006bccfc6ac7f901a39f5
    Get-HeifSample "$avif/tests/data" abc_color_irot_alpha_irot.avif b371cc88244a873131e4d10ff9363d71ce4f41cf333bd4a491b38d970d9abd3b
    Get-HeifSample "$avif/tests/data" colors-animated-8bpc-alpha-exif-xmp.avif c2e38681057c15009c4b76ea08cea68cdde80806abd41d42a646f697bf5aabb2
    Get-HeifSample "$avif/android_jni/avifandroidjni/src/androidTest/assets/animated_avif" Chimera-AV1-10bit-480x270.avif 871eb363161af2f00f59b745f8ca88661508982b2190e27ab4c6b46390a7125f
}
