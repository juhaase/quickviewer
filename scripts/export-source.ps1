#Requires -Version 7.4
# Export the committed tree and the source inputs of the full x64 release.
[CmdletBinding()]
param([string]$Destination)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$root = (Resolve-Path "$PSScriptRoot/..").Path
if (!(Test-Path -LiteralPath "$root/.git")) { throw 'Export from the Git checkout.' }
. "$PSScriptRoot/dependency-sdk.ps1"
. "$PSScriptRoot/distribution.ps1"
. "$PSScriptRoot/source-state.ps1"

function Read-GitTree([string]$Directory, [string[]]$Arguments) {
    $result = & git -C $Directory @Arguments
    $rc = $LASTEXITCODE
    if ($rc) { throw "Git failed in $Directory ($rc). Check the pinned submodules." }
    $result
}

$head = Read-GitTree $root @('rev-parse','HEAD')
if (Read-GitTree $root @('status','--porcelain','--','scripts')) {
    throw 'Commit the export scripts and source pins before exporting.'
}
if (!$Destination) {
    $Destination = "$root/build/source-$([DateTime]::UtcNow.ToString('yyyyMMddTHHmmssfffffffZ'))"
}
$work = (New-Item -ItemType Directory -Path $Destination).FullName
$name = "QuickViewer-$($head.Substring(0,12))-source"
$tree = (New-Item -ItemType Directory -Path "$work/$name").FullName
Write-Host "Source revision $head"
Write-Host "Source staging $tree"

function Export-GitTree([string]$Directory, [string]$Commit, [string]$Target, [string[]]$Paths) {
    # Git for Windows typically checks out links as text. Use ZIP semantics
    # here too, so no developer-mode symlink permission is required.
    $part = "$work/part.zip"
    Read-GitTree $Directory (@('archive','--format=zip','-0',"--output=$part",$Commit,'--') + $Paths)
    [IO.Compression.ZipFile]::ExtractToDirectory($part, $Target)
    Remove-Item -LiteralPath $part
}

# The current Windows build generates both filters and the runtime.
# Exclude the tracked, prebuilt fallbacks for older SDKs and other systems.
$exclude = 'luminor/luminor-msvc2015-x64','luminor/luminor-msvc2015-x86',
           'luminor/luminor-linux-x64','luminor/luminor-macos-x64'
Export-GitTree $root $head $tree (@('.') + $exclude.ForEach({ ":(exclude)$_" }))

$pins = [ordered]@{}
foreach ($line in Read-GitTree $root @('ls-tree','-r',$head)) {
    if ($line -match '^160000 commit (\w+)\t(.+)$') { $pins[$Matches[2]] = $Matches[1] }
}
# libjxl's tests, optional color engine and command line tools are disabled.
$jxl = 'qjxl/libjxl'
foreach ($path in 'third_party/brotli','third_party/highway','third_party/skcms') {
    $pin = Read-GitTree "$root/$jxl" @('rev-parse',"$($pins[$jxl]):$path")
    $pins["$jxl/$path"] = $pin
}
foreach ($pin in $pins.GetEnumerator()) {
    $path = $pin.Key
    Export-GitTree "$root/$path" $pin.Value "$tree/$path" @('.')
}

$downloads = @(
    foreach ($group in 'archive','heif') {
        foreach ($source in Get-DecoderSources $group) {
            $folder = "build/downloads/$($source.folder)"
            New-Item -ItemType Directory -Force "$tree/$folder" | Out-Null
            Copy-Item -LiteralPath $source.path -Destination "$tree/$folder"
            "$folder/$([IO.Path]::GetFileName($source.path))"
        }
    }
    $folder = 'build/downloads/distribution'
    New-Item -ItemType Directory -Force "$tree/$folder" | Out-Null
    foreach ($file in $distributionSources.Keys) {
        Copy-Item -LiteralPath (Get-DistributionInput $file) -Destination "$tree/$folder"
        "$folder/$file"
    }
)
$hashes = Get-SourceHashes $tree $downloads
$manifest = [ordered]@{
    schema = 1
    revision = $head
    submodules = $pins
    omittedPrebuiltFilters = $exclude
    sha256 = $hashes
}
$manifest | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath "$tree/source.json" -Encoding utf8
$state = Read-SourceState $tree
if ($state.changes.Count -or $state.revision -ne $head -or $state.submodules.Count -ne $pins.Count) {
    throw 'Source inventory mismatch'
}
$zip = "$work/$name.zip"
[IO.Compression.ZipFile]::CreateFromDirectory($tree, $zip, [IO.Compression.CompressionLevel]::Fastest, $true)
$digest = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant()
"$digest  $name.zip" | Set-Content -LiteralPath "$zip.sha256" -Encoding utf8
Write-Host "Source ZIP $zip ($($hashes.Count) files plus manifest, $($pins.Count) submodules)"
Write-Host "Source SHA-256 $digest"
