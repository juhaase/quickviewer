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
    foreach ($pair in @{ tar = '-cf'; 'tar.gz' = '-czf'; 'tar.bz2' = '-cjf'; 'tar.xz' = '-cJf' }.GetEnumerator()) {
        tar.exe $pair.Value "image.$($pair.Key)" test.jpg
        $code = $LASTEXITCODE
        if ($code) { throw "Cannot create $($pair.Key) fixture" }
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
    $bytes = [IO.File]::ReadAllBytes("$dir/pages.cb7")
    $half = $bytes.Length -shr 1
    [IO.File]::WriteAllBytes("$dir/pages.7z.001", $bytes[0..($half-1)])
    [IO.File]::WriteAllBytes("$dir/pages.7z.002", $bytes[$half..($bytes.Length-1)])
} finally {
    Pop-Location
}
