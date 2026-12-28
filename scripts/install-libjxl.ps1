# Download the official MSVC x64 shared build. The static release uses /MT,
# whereas Qt and its plugins use the shared C++ runtime (/MD).
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$version = '0.13.0'
$sha256 = '61f382a964f4669095cd460f0b588ed8fb55500b33f7a16bc03c6ef7dce689d9'
$url = "https://github.com/libjxl/libjxl/releases/download/v$version/jxl-x64-windows.zip"
. "$PSScriptRoot/dependency-sdk.ps1"
$build = Join-Path $PSScriptRoot '../build'
$cache = (New-Item -ItemType Directory -Force "$build/downloads/jxl").FullName
$archive = "$cache/jxl-$version-x64-windows.zip"
Get-VerifiedFile $url $archive $sha256
$stage = (New-Item -ItemType Directory "$build/deps/libjxl-stage-$([guid]::NewGuid())").FullName
Expand-Archive -LiteralPath $archive -DestinationPath $stage
if (!(Test-Path "$stage/x64-windows/lib/jxl.lib")) { throw 'Missing x64 libjxl import library' }
Publish-DependencySdk libjxl $stage
