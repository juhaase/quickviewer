# A failed update must leave the existing SDK usable. Stage next to it so
# the final rename stays on the same volume. Keep the prior tree for rollback.
. "$PSScriptRoot/verified-download.ps1"

function Install-CodecLibrary {
    param([string]$Source, [string]$Build, [string]$Prefix, [int]$Jobs, [string[]]$Options)
    & cmake -S $Source -B $Build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=ON `
        -DCMAKE_SHARED_LINKER_FLAGS=/Brepro "-DCMAKE_INSTALL_PREFIX=$Prefix" @Options
    if ($LASTEXITCODE) { throw "CMake configuration failed for $Source" }
    & cmake --build $Build --parallel $Jobs --target install
    if ($LASTEXITCODE) { throw "Build failed for $Source" }
}

# Publish only the headers, import libraries and runtime used by the Qt plugin.
# Upstream pkg-config and CMake files point at the temporary install prefix.
function Copy-CodecSdk {
    param([string]$Codec, [string]$Prefix, [string]$Destination,
          [string]$Headers, [string[]]$Libraries)
    $dirs = 'include','lib','bin','licenses'
    foreach ($dir in $dirs) {
        New-Item -ItemType Directory "$Destination/$dir" | Out-Null
    }
    Copy-Item -LiteralPath "$Prefix/include/$Headers" -Destination "$Destination/include" -Recurse
    foreach ($library in $Libraries) {
        Copy-Item -LiteralPath "$Prefix/lib/$library.lib" -Destination "$Destination/lib"
    }
    foreach ($dll in Get-Content "$PSScriptRoot/../q$Codec/runtime.txt" -Encoding utf8) {
        Copy-Item -LiteralPath "$Prefix/bin/$dll" -Destination "$Destination/bin"
    }
}

function Publish-DependencySdk([ValidateSet('libjxl','libheif','7zip','luminor','libarchive')]$Name, [string]$Stage) {
    $base = (Resolve-Path "$PSScriptRoot/../build/deps").Path
    $source = Get-Item -LiteralPath $Stage
    if ($source.Parent.FullName -ne $base -or $source.Name -notlike "$Name-stage-*") {
        throw "Unexpected staging directory: $Stage"
    }
    $target = Join-Path $base $Name
    if (Test-Path -LiteralPath $target) {
        $old = Get-Item -LiteralPath $target
        if (!$old.PSIsContainer -or $old.LinkType) { throw "Cannot replace $target" }
        $backup = "$Name-previous-$([guid]::NewGuid())"
        Rename-Item -LiteralPath $target -NewName $backup
        Write-Host "Previous SDK retained in $base/$backup"
    }
    try {
        Rename-Item -LiteralPath $source.FullName -NewName $Name
    } catch {
        if ($backup -and !(Test-Path -LiteralPath $target)) {
            Rename-Item -LiteralPath "$base/$backup" -NewName $Name
        }
        throw
    }
    Write-Host "Installed $target"
}
