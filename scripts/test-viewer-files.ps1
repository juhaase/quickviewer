#Requires -Version 7.4
# Exercise the production file macros in a fresh directory, without changing
# installed copies, shortcuts, registry keys, or the user's own settings.
param(
    [Parameter(Mandatory)][string]$Stage,
    [string[]]$PreviousInstaller = @(),
    [string]$SevenZip = "$env:ProgramFiles\7-Zip\7z.exe"
)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/archive-checks.ps1"
$root = (Resolve-Path "$PSScriptRoot/..").Path
$stage = (Resolve-Path -LiteralPath $Stage).Path
Assert-ArchivePayload $stage -WithNotices
$work = (New-Item -ItemType Directory "$root/build/file-checks/$([datetime]::UtcNow.ToString('yyyyMMddTHHmmssfffffffZ'))").FullName
Write-Host "Evidence: $work"
$manifest = (Resolve-Path "$stage/../uninstall.nsh").Path
$record = [ordered]@{ stage = $stage; cases = @(); result = 'incomplete' }

function Invoke-TestSection([string]$Name, [string]$Directory) {
    $file = "$Directory/$Name.exe"
    Copy-Item -LiteralPath "$work/$Name.exe" -Destination $file
    $p = Start-Process -FilePath $file -WorkingDirectory $Directory -WindowStyle Hidden -PassThru
    try {
        if (!$p.WaitForExit(60000)) {
            $p.Kill($true)
            $p.WaitForExit()
            throw "Timed out running $Name"
        }
        if ($p.ExitCode) { throw "$Name failed with exit $($p.ExitCode)" }
    } finally { $p.Dispose() }
}

function Test-InstallFiles([string]$Case, [string]$Old) {
    $dir = (New-Item -ItemType Directory "$work/$Case").FullName
    $target = "$dir/QuickViewer"
    New-Item -ItemType File -Path "$dir/.quickviewer-file-test" | Out-Null
    $database = 'database\thumbnail.sqlite3.db'
    $preserve = @('quickviewer.ini','progress.ini','personal.txt','database\notes.txt')
    if ($Old) {
        & $SevenZip x $Old "-o$target" -y *> "$dir/extract.log"
        $rc = $LASTEXITCODE
        if ($rc -or !(Test-Path "$target/7z.dll")) { throw "Cannot prepare $Case" }
        $preserve += $database
        foreach ($name in $preserve) { Set-Content -LiteralPath "$target/$name" -Value $Case -Encoding utf8 }
    }
    Invoke-TestSection install $dir
    Assert-ArchivePayload $target -WithNotices
    foreach ($file in Get-ChildItem -LiteralPath $stage -Recurse -File) {
        $relative = [IO.Path]::GetRelativePath($stage, $file.FullName)
        if ($Old -and $relative -eq $database) { continue }
        if ((Get-FileHash -LiteralPath "$target/$relative").Hash -ne (Get-FileHash -LiteralPath $file.FullName).Hash) {
            throw "Different file installed in $Case for $relative"
        }
    }
    if (!$Old) {
        foreach ($name in $preserve) { Set-Content -LiteralPath "$target/$name" -Value $Case -Encoding utf8 }
    }
    $dbHash = (Get-FileHash -LiteralPath "$target/$database").Hash
    Invoke-TestSection uninstall $dir
    if ((Get-FileHash -LiteralPath "$target/$database").Hash -ne $dbHash) { throw 'Catalog removed' }
    foreach ($name in $preserve) {
        if ((Get-Content -LiteralPath "$target/$name" -Raw -Encoding utf8).TrimEnd() -ne $Case) {
            throw "Lost $name in $Case"
        }
    }
    foreach ($file in Get-ChildItem -LiteralPath $stage -Recurse -File) {
        $relative = [IO.Path]::GetRelativePath($stage, $file.FullName)
        if ($relative -ne $database -and (Test-Path -LiteralPath "$target/$relative")) {
            throw "Uninstall left $relative in $Case"
        }
    }
    $record.cases += $Case
    Write-Host "Passed $Case"
}

try {
    foreach ($name in 'install','uninstall') {
        $define = if ($name -eq 'install') { "/DSrcDir=$stage" } else { "/DUninstallFiles=$manifest" }
        & makensis.exe /V2 "/DOutput=$work/$name.exe" $define "$PSScriptRoot/test-viewer-files.nsi"
        $rc = $LASTEXITCODE
        if ($rc) { throw "Could not compile $name section" }
    }
    Test-InstallFiles clean
    $inventory = Get-Content "$root/docs/phase2-releases.json" -Raw -Encoding utf8 | ConvertFrom-Json
    foreach ($old in $PreviousInstaller) {
        $hash = (Get-FileHash -LiteralPath $old).Hash
        $release = @($inventory.releases | Where-Object installerSha256 -eq $hash)
        if ($release.Count -ne 1 -or $release[0].tag -notmatch '^v\d+\.\d+\.\d+$') {
            throw "Unknown previous installer $old"
        }
        Test-InstallFiles $release[0].tag $old
    }
    $record.result = 'passed'
} catch {
    $record.result = 'failed'
    $record.error = $_.Exception.Message
    throw
} finally {
    $record | ConvertTo-Json -Depth 4 | Set-Content "$work/files.json" -Encoding utf8
}
