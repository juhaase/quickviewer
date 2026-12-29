#Requires -Version 7.4
# Set up only this PowerShell process. Prefer the selected kit to any
# pre-existing developer prompt, with no machine or user PATH changes.
$ErrorActionPreference = 'Stop'
$tools = Get-Content "$PSScriptRoot/windows-tools.json" -Raw -Encoding utf8 | ConvertFrom-Json -AsHashtable
$base = (Resolve-Path "$PSScriptRoot/../build/tools").Path
$vcRoot = "$base\msvc-$($tools.msvc.version)\Contents\VC"
$vcVersion = ([version]$tools.msvc.version).ToString(2)
$vc = "$vcRoot\Tools\MSVC\$vcVersion"
$redist = "$vcRoot\Redist\MSVC\$vcVersion"
$sdk = "$base\winsdk-$($tools.winsdk.version)\c"
$ver = ([version]$tools.winsdk.version).ToString(3) + '.0'
$qt = "$base\qt-$($tools.qt.version)"
$nsis = "$base\nsis-$($tools.nsis.version)"
$paths = @("$vc\bin\Hostx64\x64", "$sdk\bin\$ver\x64", "$qt\bin", $nsis)
foreach ($file in "$($paths[0])\cl.exe", "$($paths[1])\rc.exe",
                  "$qt\bin\qtpaths.exe", "$nsis\makensis.exe", "$redist\x64\Microsoft.VC145.CRT\msvcp140.dll") {
    if (!(Test-Path -LiteralPath $file)) { throw "Missing $file. Run install-windows-tools.ps1 first." }
}
$paths += "$base\cmake-$($tools.cmake.version)\bin", "$base\ninja-$($tools.ninja.version)"
foreach ($tool in "$($paths[4])\cmake.exe", "$($paths[5])\ninja.exe") {
    if (!(Test-Path -LiteralPath $tool)) { throw "Missing $tool. Run install-windows-tools.ps1 first." }
}
$paths += "$base\nasm-$($tools.nasm.version)", "$base\meson-$($tools.meson.version)\Scripts"
$env:PATH = (($paths + ($env:PATH -split ';') | Select-Object -Unique) -join ';')
$env:INCLUDE = "$vc\include;$sdk\Include\$ver\ucrt;$sdk\Include\$ver\shared;$sdk\Include\$ver\um;$sdk\Include\$ver\winrt"
$env:LIB = "$vc\lib\x64;$sdk\Lib\$ver\ucrt\x64;$sdk\Lib\$ver\um\x64"
$env:VCToolsInstallDir = "$vc\"
$env:VCToolsRedistDir = "$redist\"
$env:WindowsSdkDir = "$sdk\"
$env:WindowsSDKVersion = "$ver\"
$env:VSCMD_ARG_TGT_ARCH = 'x64'
$env:VisualStudioVersion = '18.0'
