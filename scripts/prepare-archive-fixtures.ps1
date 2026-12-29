#Requires -Version 7.4
param([Parameter(Mandatory)][string]$Destination)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
. "$PSScriptRoot/verified-download.ps1"
$root = (Resolve-Path "$PSScriptRoot/..").Path
$cache = (New-Item -ItemType Directory -Force "$root/build/downloads/archive-tests").FullName
$dir = (New-Item -ItemType Directory -Path $Destination).FullName
$index = Get-Content "$PSScriptRoot/archive-test-sources.json" -Raw -Encoding utf8 | ConvertFrom-Json -AsHashtable
$base = "https://raw.githubusercontent.com/adamhathcock/sharpcompress/$($index.revision)"
foreach ($entry in $index.files.GetEnumerator()) {
    $file = "$cache/$([IO.Path]::GetFileName($entry.Key))"
    Get-VerifiedFile "$base/$($entry.Key)" $file $entry.Value
    Copy-Item -LiteralPath $file -Destination $dir
}

# Use only the original JPEG. Never unpack the other members of the test books.
Push-Location $dir
try {
    (Get-Item test.jpg).LastWriteTimeUtc = [datetime]'2020-06-11T12:00:00Z'
    $formats = @{
        tar = @(); 'tar.gz' = '-z'; 'tar.bz2' = '-j'; 'tar.xz' = '-J'
        'tar.lzma' = '--lzma'; 'tar.Z' = '--compress'
        ar = '--format=ar'; cpio = '--format=cpio'; iso = '--format=iso9660'
    }
    foreach ($pair in $formats.GetEnumerator()) {
        $options = @($pair.Value)
        tar.exe @options -cf "image.$($pair.Key)" test.jpg
        $code = $LASTEXITCODE
        if ($code) { throw "Cannot create $($pair.Key) fixture" }
    }
    # Stored level-0 LHA header for the pinned test.jpg (40,372 bytes,
    # DOS date 2020-06-11 12:00, CRC-16 0x990A). A zero ends the archive.
    $header = [Convert]::FromHexString('1E752D6C68302DB49D0000B49D00000060CB50200008746573742E6A70670A99')
    [IO.File]::WriteAllBytes("$dir/image.lha", $header + [IO.File]::ReadAllBytes("$dir/test.jpg") + 0)
    foreach ($alias in @{ lzh='lha'; tgz='tar.gz'; tbz='tar.bz2'; tbz2='tar.bz2'; txz='tar.xz' }.GetEnumerator()) {
        Copy-Item "image.$($alias.Value)" "image.$($alias.Key)"
    }
    makecab.exe /D CompressionType=MSZIP test.jpg image.cab | Out-Null
    $code = $LASTEXITCODE
    if ($code) { throw 'Cannot create CAB fixture' }
    Copy-Item "$root/qvtest/data/pages.cbz" .
    Copy-Item "$root/qvtest/data/pages.7z" pages.cb7
    Copy-Item Rar5.rar '書籍.cbr'
    tar.exe -cf nested.tar pages.cbz
    $code = $LASTEXITCODE
    if ($code) { throw 'Cannot create nested book' }
    foreach ($book in @{ '7z'='cb7'; zip='cbz' }.GetEnumerator()) {
        $bytes = [IO.File]::ReadAllBytes("$dir/pages.$($book.Value)")
        $half = $bytes.Length -shr 1
        [IO.File]::WriteAllBytes("$dir/pages.$($book.Key).001", $bytes[0..($half-1)])
        [IO.File]::WriteAllBytes("$dir/pages.$($book.Key).002", $bytes[$half..($bytes.Length-1)])
    }
} finally {
    Pop-Location
}
