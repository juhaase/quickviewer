# Inputs shared by the Windows installer and the matching source export.
. "$PSScriptRoot/verified-download.ps1"
$distributionSources = Get-Content "$PSScriptRoot/distribution-sources.json" -Raw -Encoding utf8 | ConvertFrom-Json -AsHashtable
$distributionCache = "$PSScriptRoot/../build/downloads/distribution"

function Get-DistributionInput([string]$Name) {
    $source = $distributionSources[$Name]
    if (!$source) { throw "No source pin for $Name. Check the Windows kit version." }
    New-Item -ItemType Directory -Force $distributionCache | Out-Null
    $path = Join-Path $distributionCache $Name
    Get-VerifiedFile $source.url $path $source.sha256
    return $path
}

function Assert-FilterSources([string]$Build) {
    $libs = (Select-String -LiteralPath "$Build/QuickViewer/Makefile" -Encoding utf8 -Pattern '^LIBS\s*=').Line
    if (!$libs) { throw 'Cannot identify viewer link inputs' }
    if ($libs -match 'halide_runtime\.lib' -and
        ($libs -match 'luminor-msvc2015-' -or !(Test-Path -LiteralPath "$Build/lib/Halide.txt" -PathType Leaf))) {
        throw 'Regenerate the image filters with build-luminor.ps1 and use a clean shadow build before packaging.'
    }
}

function Install-DistributionNotices([string]$Stage, [string]$Qt, [string]$NsisVersion) {
    $root = "$PSScriptRoot/.."
    $licenses = "$Stage/licenses"
    $qtNotices = (New-Item -ItemType Directory "$licenses/qt").FullName
    $version = & "$Qt/bin/qmake.exe" -query QT_VERSION
    $rc = $LASTEXITCODE
    if ($rc -or $version -notmatch '^\d+\.\d+\.\d+$') { throw 'Unable to identify Qt version' }
    foreach ($module in 'qtbase','qtsvg','qtimageformats','qttranslations') {
        Copy-Item -LiteralPath "$Qt/sbom/$module-$version.spdx" -Destination $licenses
    }

    # SPDX carries the actual kit's attributions. Supply the accompanying
    # license texts from the same release, including the bundled libraries.
    $entries = @{
        qtbase = @('LICENSES') + @(
            'D3D12MemoryAllocator/LICENSE.txt','VulkanMemoryAllocator/LICENSE.txt',
            'blake2/COPYING','double-conversion/LICENSE','easing/LICENSE',
            'freetype/BDF-LICENSE.txt','freetype/LICENSE.txt','freetype/PCF-LICENSE.txt',
            'freetype/ZLIB-LICENSE.txt','freetype/docs/FTL.TXT','harfbuzz-ng/COPYING',
            'icc/LICENSE.txt','libjpeg/COPYRIGHT.txt','libjpeg/LICENSE','libjpeg/README.ijg',
            'libjpeg/ijg-license.txt','libpng/LICENSE','libpsl/PSL-LICENSE.txt',
            'md4c/LICENSE.md','pcre2/LICENCE.md','pcre2/LICENSE-SLJIT','pixman/LICENSE',
            'rfc6234/LICENSE','sha3/BRG_ENDIAN_LICENSE','sha3/CC0_LICENSE','tinycbor/LICENSE','zlib/LICENSE'
        ).ForEach({ "src/3rdparty/$_" })
        qtimageformats = @('LICENSES/libtiff.txt','src/3rdparty/libtiff/COPYRIGHT',
            'src/3rdparty/libwebp/COPYING','src/3rdparty/libwebp/PATENTS')
        qtsvg = @('LICENSES/HPND-sell-variant.txt')
    }
    foreach ($module in $entries.Keys) {
        $prefix = "$module-everywhere-src-$version"
        $source = Get-DistributionInput "$prefix.tar.xz"
        $paths = $entries[$module].ForEach({ "$prefix/$_" })
        & tar.exe -xf $source -C $qtNotices --strip-components 1 @paths
        $rc = $LASTEXITCODE
        if ($rc) { throw "Cannot extract $module notices ($rc)" }
    }
    $source = Get-DistributionInput "nsis-$NsisVersion-src.tar.bz2"
    $nsis = (New-Item -ItemType Directory "$licenses/nsis").FullName
    & tar.exe -xf $source -C $nsis --strip-components 1 "nsis-$NsisVersion-src/COPYING"
    $rc = $LASTEXITCODE
    if ($rc) { throw "Cannot extract NSIS notices ($rc)" }

    $theme = Get-Content "$root/QuickViewer/themes/Dark.qss" -Raw -Encoding utf8
    $notice = [regex]::Match($theme, '(?s)\A/\*.*?\n/\*{5,}/')
    if ($notice.Value -notmatch 'Philippe Groarke') { throw 'Missing Dark theme notice' }
    $notice.Value.TrimEnd() | Set-Content "$licenses/Dark-theme.txt" -Encoding utf8
    $credits = Get-Content "$root/QuickViewer/translations/Contribution.md" -Raw -Encoding utf8
    ($credits -split '## How to translate')[0].TrimEnd() | Set-Content "$licenses/Translations.txt" -Encoding utf8
}

function Assert-DistributionNotices([string]$Directory) {
    foreach ($relative in 'Qt-FlowLayout.txt','Dark-theme.txt','Translations.txt','nsis/COPYING',
            'qt/LICENSES/LGPL-3.0-only.txt','qt/LICENSES/GPL-3.0-only.txt','qt/LICENSES/HPND-sell-variant.txt',
            'qt/src/3rdparty/libjpeg/README.ijg','qt/src/3rdparty/libpng/LICENSE',
            'qt/src/3rdparty/libtiff/COPYRIGHT','qt/src/3rdparty/libwebp/COPYING',
            'libheif/heif-COPYING','libheif/libde265-COPYING','libheif/dav1d-COPYING',
            'libjxl/AUTHORS','libjxl/PATENTS',
            'libjxl/LICENSE.jpeg-xl','libjxl/LICENSE.skcms','libjxl/LICENSE.brotli','libjxl/LICENSE.highway') {
        if (!(Get-Item -LiteralPath "$Directory/licenses/$relative" -ErrorAction SilentlyContinue).Length) {
            throw "Missing distribution notice for $relative"
        }
    }
}
