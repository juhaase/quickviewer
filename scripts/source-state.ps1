# A source ZIP has no .git directory. Check all delivered files and detect
# extra source files, ignoring local build outputs and other download caches.
function Get-SourceHashes([string]$Root, [string[]]$Inputs) {
    $files = foreach ($item in Get-ChildItem -LiteralPath $Root -Force) {
        if ($item.Name -in 'build','source.json','.git') { continue }
        if ($item.PSIsContainer) { Get-ChildItem -LiteralPath $item.FullName -Recurse -File -Force }
        else { $item }
    }
    $hashes = [ordered]@{}
    foreach ($file in $files) {
        $path = [IO.Path]::GetRelativePath($Root, $file.FullName).Replace('\','/')
        $hashes[$path] = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash
    }
    foreach ($path in $Inputs) {
        if (Test-Path -LiteralPath "$Root/$path" -PathType Leaf) {
            $hashes[$path] = (Get-FileHash -LiteralPath "$Root/$path" -Algorithm SHA256).Hash
        }
    }
    return $hashes
}

function Read-SourceState([string]$Root) {
    $manifest = Get-Content -LiteralPath "$Root/source.json" -Raw -Encoding utf8 | ConvertFrom-Json -AsHashtable
    if ($manifest.schema -ne 1 -or $manifest.revision -notmatch '^[0-9a-f]{40}$' -or
        !$manifest.sha256.Count -or !$manifest.submodules.Count) { throw 'Invalid source manifest' }
    $inputs = @($manifest.sha256.Keys -like 'build/downloads/*')
    $actual = Get-SourceHashes $Root $inputs
    $changes = @(
        foreach ($file in $manifest.sha256.Keys) {
            if (!$actual.Contains($file)) { " D $file" }
            elseif ($actual[$file] -ne $manifest.sha256[$file]) { " M $file" }
        }
        foreach ($file in $actual.Keys) {
            if (!$manifest.sha256.Contains($file)) { "?? $file" }
        }
    )
    [pscustomobject]@{
        revision = $manifest.revision
        changes = $changes
        submodules = @($manifest.submodules.GetEnumerator().ForEach({ " $($_.Value) $($_.Key)" }))
    }
}
