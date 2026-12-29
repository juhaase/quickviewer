#Requires -Version 7.4
# Build the Windows viewer's archive reader. Only the two shared readers are deployed.
param([ValidateRange(1,64)][int]$Jobs = [Math]::Min(12, [Environment]::ProcessorCount))
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
. "$PSScriptRoot/dependency-sdk.ps1"
$root = (Resolve-Path "$PSScriptRoot/..").Path
if ($env:VSCMD_ARG_TGT_ARCH -ne 'x64') { throw 'Enter the MSVC x64 environment first.' }
$zlib = "$root/zlib/zlib"
if (!(Test-Path "$zlib/CMakeLists.txt")) { throw 'Initialize the zlib/zlib submodule.' }

$id = [guid]::NewGuid()
$cache = (New-Item -ItemType Directory -Force "$root/build/downloads/libarchive").FullName
$work = (New-Item -ItemType Directory "$root/build/archive-$id").FullName
$prefix = "$work/sdk".Replace('\', '/')
Write-Host "Archive build: $work"
$inputs = Get-Content "$PSScriptRoot/archive-sources.json" -Raw -Encoding utf8 | ConvertFrom-Json -AsHashtable
$src = @{}
foreach ($entry in $inputs.GetEnumerator()) {
    $file = Join-Path $cache ([IO.Path]::GetFileName($entry.Value.url))
    Get-VerifiedFile $entry.Value.url $file $entry.Value.sha256
    tar.exe -xf $file -C $work
    $rc = $LASTEXITCODE
    if ($rc) { throw "Cannot unpack $file" }
    $src[$entry.Key.Split('-')[0]] = (Resolve-Path "$work/$($entry.Key)").Path
}

Install-CodecLibrary $zlib "$work/deflate" $prefix $Jobs @(
    '-DZLIB_BUILD_SHARED=OFF', '-DZLIB_BUILD_TESTING=OFF'
)
Install-CodecLibrary $src.xz "$work/lzma" $prefix $Jobs @(
    '-DBUILD_SHARED_LIBS=OFF', '-DBUILD_TESTING=OFF', '-DXZ_DOC=OFF', '-DXZ_NLS=OFF',
    '-DXZ_TOOL_XZ=OFF', '-DXZ_TOOL_XZDEC=OFF', '-DXZ_TOOL_LZMADEC=OFF', '-DXZ_TOOL_LZMAINFO=OFF'
)

# bzip2 ships a makefile but no CMake project. Compile its library sources only.
$objects = (New-Item -ItemType Directory "$work/bz2").FullName
Push-Location $objects
try {
    $units = 'blocksort','huffman','crctable','randtable','compress','decompress','bzlib'
    $files = foreach ($unit in $units) { "$($src.bzip2)/$unit.c" }
    & cl.exe /nologo /c /O2 /MD /D_CRT_SECURE_NO_WARNINGS @files
    $rc = $LASTEXITCODE
    if ($rc) { throw 'bzip2 compilation failed' }
    $compiled = foreach ($unit in $units) { "$unit.obj" }
    & lib.exe /nologo /Brepro "/OUT:$prefix/lib/bz2.lib" @compiled
    $rc = $LASTEXITCODE
    if ($rc) { throw 'bzip2 library creation failed' }
} finally {
    Pop-Location
}
Copy-Item -LiteralPath "$($src.bzip2)/bzlib.h" -Destination "$prefix/include"

# Disable automatic discovery of optional third-party libraries on the host.
$disabled = 'OPENSSL','MBEDTLS','NETTLE','MD','LIBB2','LZ4','LZO','ZSTD','LIBXML2','BSDXML',
            'EXPAT','WIN32_XMLLITE','PCREPOSIX','PCRE2POSIX','LIBGCC','ICONV','TEST','TAR',
            'CPIO','CAT','UNZIP'
$options = foreach ($feature in $disabled) { "-DENABLE_$feature=OFF" }
$options += @(
    '-DPOSIX_REGEX_LIB=LIBC',
    "-DCMAKE_PREFIX_PATH=$prefix", "-DZLIB_LIBRARY=$prefix/lib/libzs.lib",
    "-DBZIP2_LIBRARY_RELEASE=$prefix/lib/bz2.lib", "-DLIBLZMA_LIBRARY_RELEASE=$prefix/lib/lzma.lib"
)
Install-CodecLibrary $src.libarchive "$work/reader" $prefix $Jobs $options
$config = Get-Content "$work/reader/config.h" -Encoding utf8
foreach ($library in 'Z','BZ2','LZMA') {
    if (!($config -match "^#define HAVE_LIB$library 1$")) { throw "libarchive lacks $library" }
}

# libarchive does not support solid RAR4. Use unarr only for that case.
Install-CodecLibrary $src.unarr "$work/unarr-reader" $prefix $Jobs @(
    '-DENABLE_7Z=OFF', '-DUSE_SYSTEM_BZ2=OFF', '-DUSE_SYSTEM_LZMA=OFF', '-DUSE_SYSTEM_ZLIB=OFF'
)

$stage = (New-Item -ItemType Directory "$root/build/deps/libarchive-stage-$id").FullName
$sdk = "$stage/x64-windows"
foreach ($folder in 'include','lib','bin','licenses') { New-Item -ItemType Directory "$sdk/$folder" | Out-Null }
foreach ($path in 'include/archive.h','include/archive_entry.h','lib/archive.lib','bin/archive.dll',
                   'include/unarr.h','lib/unarr.lib','bin/unarr.dll') {
    Copy-Item -LiteralPath "$prefix/$path" -Destination "$sdk/$path"
}
Copy-Item -LiteralPath "$($src.unarr)/AUTHORS" -Destination "$sdk/licenses/unarr-authors.txt"
Copy-Item -LiteralPath "$($src.unarr)/COPYING" -Destination "$sdk/licenses/unarr.txt"
Copy-Item -LiteralPath "$zlib/LICENSE" -Destination "$sdk/licenses/zlib.txt"
Copy-Item -LiteralPath "$($src.xz)/COPYING.0BSD" -Destination "$sdk/licenses/liblzma.txt"
Copy-Item -LiteralPath "$($src.bzip2)/LICENSE" -Destination "$sdk/licenses/bzip2.txt"
Copy-Item -LiteralPath "$($src.libarchive)/COPYING" -Destination "$sdk/licenses/libarchive.txt"
# Preserve the authors' individual notices, including the additional UC terms.
$notices = foreach ($file in Get-ChildItem "$($src.libarchive)/libarchive/*" -Include '*.c','*.h' -File) {
    $text = Get-Content -LiteralPath $file.FullName -Raw -Encoding utf8
    foreach ($match in [regex]::Matches($text, '(?s)/\*.*?\*/')) {
        if ($match.Value -match '(?i)copyright\s+(\(c\)|[0-9])|SPDX-License-Identifier') {
            $match.Value
        }
    }
}
$notices | Sort-Object -Unique -CaseSensitive | Set-Content "$sdk/licenses/libarchive-notices.txt" -Encoding utf8
if (!(Select-String 'Regents of the University of California' "$sdk/licenses/libarchive-notices.txt" -Quiet -Encoding utf8)) {
    throw 'Missing UC notice'
}
Publish-DependencySdk libarchive $stage
