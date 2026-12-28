#Requires -Version 7.4
# Install an isolated Windows x64 kit. Existing versions stay available.
[CmdletBinding()]
param(
    [ValidateSet('qt')][string[]]$Component = @('qt'),
    [string]$SevenZip = "$env:ProgramFiles\7-Zip\7z.exe",
    [string]$Cache = "$PSScriptRoot/../build/downloads"
)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
. "$PSScriptRoot/verified-download.ps1"
$tools = Get-Content "$PSScriptRoot/windows-tools.json" -Raw -Encoding utf8 | ConvertFrom-Json -AsHashtable
$base = (New-Item -ItemType Directory -Force "$PSScriptRoot/../build/tools").FullName
$Cache = (New-Item -ItemType Directory -Force $Cache).FullName
foreach ($name in $Component) {
    $spec = $tools[$name]
    $target = "$base/$name-$($spec.version)"
    if (Test-Path -LiteralPath $target) {
        throw "Kit already exists: $target. Use it or move it aside before reinstalling."
    }
    $stage = (New-Item -ItemType Directory "$base/$name-$([guid]::NewGuid())").FullName
    foreach ($archive in $spec.archives) {
        $file = Join-Path $Cache ([IO.Path]::GetFileName(([uri]$archive.url).AbsolutePath))
        Get-VerifiedFile $archive.url $file $archive.sha256
        & $SevenZip x -y -bd -bso0 "-o$stage" $file
        $rc = $LASTEXITCODE
        if ($rc) { throw "Extraction failed ($rc): $file" }
    }
    Set-Content -LiteralPath "$stage/bin/qt.conf" -Encoding utf8 -Value '[Paths]', 'Prefix=..'
    $version = & "$stage/bin/qmake.exe" -query QT_VERSION
    $rc = $LASTEXITCODE
    if ($rc -or $version -ne $spec.version) { throw "Unexpected Qt version: $version" }
    Move-Item -LiteralPath $stage -Destination $target
    Write-Host "Installed $name $($spec.version) in $target"
}
