# Download the official MSVC x64 shared build. The static release uses /MT,
# whereas Qt and its plugins use the shared C++ runtime (/MD).
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$version = '0.13.0'
$sha256 = '61f382a964f4669095cd460f0b588ed8fb55500b33f7a16bc03c6ef7dce689d9'
$url = "https://github.com/libjxl/libjxl/releases/download/v$version/jxl-x64-windows.zip"
$destination = Join-Path $PSScriptRoot '../build/deps/libjxl'
New-Item -ItemType Directory -Force $destination | Out-Null
$archive = Join-Path $destination "jxl-$version-x64-windows.zip"
if (!(Test-Path -LiteralPath $archive)) {
    Invoke-WebRequest -Uri $url -OutFile $archive -TimeoutSec 180
}
if ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash -ne $sha256) {
    throw "libjxl checksum mismatch. Remove $archive and retry."
}
Expand-Archive -LiteralPath $archive -DestinationPath $destination -Force
Write-Output "Installed libjxl $version in $destination"
