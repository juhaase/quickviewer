#Requires -Version 7.4
# Recheck the preserved installers offline, without installing or publishing.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][hashtable]$Builds,
    [string]$SevenZip = "$env:ProgramFiles\7-Zip\7z.exe"
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot/..").Path
$inventory = Get-Content "$root/docs/phase2-releases.json" -Raw -Encoding utf8 | ConvertFrom-Json -AsHashtable
$work = (New-Item -ItemType Directory "$root/build/phase2/releases-$([datetime]::UtcNow.ToString('yyyyMMddTHHmmssfffffffZ'))").FullName
Write-Host "Evidence: $work"

foreach ($release in $inventory.releases) {
    $tag = $release.tag
    if (!$Builds.ContainsKey($tag) -or $tag -notmatch '^v\d+\.\d+\.\d+$') { throw "Missing or unexpected release $tag" }
    $dir = (Resolve-Path -LiteralPath $Builds[$tag]).Path
    $commit = git -C $root rev-parse --verify "refs/tags/$tag^{commit}"
    if ($LASTEXITCODE -or $commit -ne $release.commit) { throw "Tag changed for $tag" }
    $qmake = git -C $root show "${tag}:unrar/unrar.pro"
    if ($LASTEXITCODE -or !($qmake -match '^CONFIG.*staticlib')) { throw "Check the UnRAR project for $tag" }
    $link = Get-Content "$dir/QuickViewer/Makefile" -Encoding utf8 | Where-Object { $_ -match '^LIBS\s*=.*\bunrar\.lib\b' }
    if (!$link) { throw "Missing UnRAR link input for $tag" }
    $installer = Join-Path "$dir/dist" $release.installer
    if ((Get-FileHash -LiteralPath $installer).Hash -ne $release.installerSha256) { throw "Wrong installer for $tag" }
    # Use the independent CLI as an inspection tool. Never launch the installer.
    & $SevenZip x $installer "-o$work/$tag" -y QuickViewer.exe 7z.dll licenses/unrar.txt licenses/7-Zip.txt *> "$work/$tag.log"
    $rc = $LASTEXITCODE
    if ($rc) { throw "Extraction failed for $tag with exit code $rc" }
    $viewer = (Get-FileHash "$work/$tag/QuickViewer.exe").Hash
    if ($viewer -ne $release.viewerSha256 -or $viewer -ne (Get-FileHash "$dir/bin/QuickViewer.exe").Hash) {
        throw "Viewer mismatch for $tag"
    }
    $blob = git -C $root rev-parse "${tag}:Qt7z/Qt7z/windll/x64/7z.dll"
    if ($LASTEXITCODE) { throw "Missing 7z.dll in $tag" }
    $built = git -C $root hash-object --no-filters "$dir/bin/7z.dll"
    if ($LASTEXITCODE -or $built -ne $blob) { throw "Tagged runtime mismatch for $tag" }
    # The 1.3.0 packager used a separate -SevenZipDir. Verify the actual payload.
    $dll = Get-Item "$work/$tag/7z.dll"
    if ($dll.VersionInfo.FileVersion -ne $inventory.packagedRuntime.version -or
        (Get-FileHash $dll.FullName).Hash -ne $inventory.packagedRuntime.sha256) {
        throw "Packaged runtime mismatch for $tag"
    }
    foreach ($notice in 'unrar.txt', '7-Zip.txt') {
        if (!(Test-Path -LiteralPath "$work/$tag/licenses/$notice" -PathType Leaf)) { throw "Missing $notice in $tag" }
    }
    Write-Host "$tag verified against the archived build and source tag"
}
