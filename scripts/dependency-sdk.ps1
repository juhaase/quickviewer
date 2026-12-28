# A failed update must leave the existing SDK usable. Stage next to it so
# the final rename stays on the same volume. Keep the prior tree for rollback.
. "$PSScriptRoot/verified-download.ps1"

function Publish-DependencySdk([ValidateSet('libjxl','libheif','7zip','luminor')]$Name, [string]$Stage) {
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
