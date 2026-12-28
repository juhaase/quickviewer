# Extract the 7-Zip SDK used by the MSVC lib7zip adapter.
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
. "$PSScriptRoot/dependency-sdk.ps1"
$root = (Resolve-Path "$PSScriptRoot/..").Path
$cache = (New-Item -ItemType Directory -Force "$root/build/downloads/7zip").FullName
$archive = "$cache/7z2606-src.7z"
Get-VerifiedFile 'https://github.com/ip7z/7zip/releases/download/26.06/7z2606-src.7z' $archive `
    'e0364d39e8208557d939472c9a12d02ed1c12f45ca402e3b408bcaa63b36dd93'

$stage = (New-Item -ItemType Directory "$root/build/deps/7zip-stage-$([guid]::NewGuid())").FullName
tar.exe -xf $archive -C $stage C CPP DOC
$rc = $LASTEXITCODE
if ($rc) { throw "Cannot unpack $archive with Windows tar." }
foreach ($file in 'C/7zVersion.h','CPP/Common/MyWindows.cpp','CPP/Windows/PropVariant.cpp','DOC/copying.txt') {
    if (!(Test-Path -LiteralPath "$stage/$file" -PathType Leaf)) { throw "Missing $file" }
}

# The current SDK rejects ambiguous assignment of integer zero to CPropVariant.
# Generate just this translation unit. Keep the lib7zip checkout unchanged.
$source = "$root/Qt7z/Qt7z/lib7zip/src/7ZipArchiveOpenCallback.cpp"
$callback = Get-Content -LiteralPath $source -Raw -Encoding utf8
$times = '(case kpid[CAM]Time: prop = )0;'
if ([regex]::Matches($callback, $times).Count -ne 3) {
    throw 'The lib7zip time properties changed. Review the adapter before updating.'
}
$callback = $callback -creplace $times, '${1}FILETIME{};'
Set-Content -LiteralPath "$stage/7ZipArchiveOpenCallback.cpp" -Value $callback -Encoding utf8 -NoNewline
Publish-DependencySdk '7zip' $stage
