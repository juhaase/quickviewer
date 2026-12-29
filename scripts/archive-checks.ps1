# Checks shared by the Windows build, staging and extracted-installer tests.
$archiveReaders = 'archive.dll', 'unarr.dll'
$obsoleteArchiveName = '^(?:lib)?(?:qt7z|7z(?:a|g|ip|xa)?|unrar(?:64)?)(?:\.|$)|^7-zip(?:-lgpl)?\.txt$'

function Get-ViewerInputs([string]$Build) {
    # CMake can move a long MSVC link line into a temporary response file.
    # Ask Ninja to expand those inputs from the graph, even after a clean link.
    $raw = & ninja.exe -C $Build -t compdb-targets -x bin/QuickViewer.exe
    $rc = $LASTEXITCODE
    if ($rc -or !$raw) { throw 'Cannot read viewer build commands' }
    $commands = $raw | ConvertFrom-Json
    $link = @($commands | Where-Object output -eq 'bin/QuickViewer.exe')
    if ($link.Count -ne 1 -or !$link[0].command) { throw 'Cannot identify viewer link inputs' }
    [pscustomobject]@{ Link = $link[0].command; Commands = $commands.command }
}

function Assert-ArchiveBuild([string]$Build) {
    $inputs = Get-ViewerInputs $Build
    $libs = $inputs.Link
    if (!$libs -or !($libs -match '\barchive\.lib\b') -or !($libs -match '\bunarr\.lib\b')) {
        throw 'Missing libarchive or unarr link inputs. Use a fresh shadow build.'
    }
    if ($inputs.Commands -match '(?i)\b(?:unrar|qt7z|lib7zip|7z)\.(?:lib|dll)\b|\bfileloader(?:7z|rar)archive\.(?:cpp|obj)\b') {
        throw 'Missing or obsolete archive inputs. Use a fresh build directory.'
    }
    # Reconfiguring an existing shadow directory can leave old library members.
    $members = & lib.exe /nologo /list "$Build/lib/fileloader.lib"
    $rc = $LASTEXITCODE
    if ($rc -or !($members -match '\bfileloaderarchive\.cpp\.obj$') -or
        $members -match '(?:rarextractor|fileloader(?:rar|7z)archive|qt7z|unrar)(?:\.cpp)?\.obj$') {
        throw 'Unexpected archive objects in fileloader.lib'
    }
    $deps = & dumpbin.exe /nologo /dependents "$Build/bin/QuickViewer.exe"
    $rc = $LASTEXITCODE
    if ($rc) { throw 'Unable to inspect viewer imports' }
    foreach ($name in $archiveReaders) {
        if (!($deps.Trim() -contains $name)) { throw "Missing import $name" }
    }
    if ($deps.Trim() -match $obsoleteArchiveName) { throw 'Obsolete archive DLL import' }
}

function Assert-ArchivePayload([string]$Directory, [switch]$WithNotices) {
    $files = Get-ChildItem -LiteralPath $Directory -File -Recurse
    foreach ($file in $files) {
        if ($file.Name -match $obsoleteArchiveName) { throw "Obsolete archive file $($file.FullName)" }
    }
    foreach ($name in $archiveReaders) {
        if (!(Test-Path -LiteralPath "$Directory/$name" -PathType Leaf)) { throw "Missing $name" }
    }
    if ($WithNotices) {
        foreach ($notice in 'libarchive','libarchive-notices','zlib','liblzma','bzip2','unarr','unarr-authors') {
            if (!(Get-Item -LiteralPath "$Directory/licenses/archive/$notice.txt").Length) {
                throw "Missing notice for $notice"
            }
        }
    }
}
