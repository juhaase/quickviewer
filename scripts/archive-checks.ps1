# Checks shared by the Windows build, staging and extracted-installer tests.
$archiveReaders = 'archive.dll', 'unarr.dll'
$obsoleteArchiveName = '^(?:lib)?(?:qt7z|7z(?:a|g|ip|xa)?|unrar(?:64)?)(?:\.|$)|^7-zip(?:-lgpl)?\.txt$'

function Assert-ArchiveBuild([string]$Build) {
    $makefile = Get-Content -LiteralPath "$Build/QuickViewer/Makefile" -Encoding utf8
    $libs = $makefile -match '^LIBS\s*='
    if (!$libs -or !($libs -match '\barchive\.lib\b') -or !($libs -match '\bunarr\.lib\b')) {
        throw 'Missing libarchive or unarr link inputs. Use a fresh shadow build.'
    }
    foreach ($project in 'QuickViewer','fileloader') {
        $inputs = Get-Content -LiteralPath "$Build/$project/Makefile" -Encoding utf8
        if ($inputs -match '(?i)\b(?:unrar|qt7z|lib7zip|7z)\.(?:lib|dll)\b|\bfileloader(?:7z|rar)archive\.(?:cpp|obj)\b') {
            throw "Obsolete archive input in $project. Use a fresh shadow build."
        }
    }
    # Reconfiguring an existing shadow directory can leave old library members.
    $members = & lib.exe /nologo /list "$Build/lib/fileloader.lib"
    $rc = $LASTEXITCODE
    if ($rc -or !($members -match '\bfileloaderarchive\.obj$') -or
        $members -match '(?:rarextractor|fileloader(?:rar|7z)archive|qt7z|unrar)\.obj$') {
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
