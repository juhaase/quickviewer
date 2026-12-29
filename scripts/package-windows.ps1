# Package a release shadow build from a Qt/MSVC developer shell.
param(
    [Parameter(Mandatory)][string]$BuildDir,
    [string]$RuntimeDir,
    [string]$MakeNSIS = 'makensis.exe'
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot/..").Path
$build = (Resolve-Path -LiteralPath $BuildDir).Path
$bin = "$build/bin"
. "$PSScriptRoot/archive-checks.ps1"
Assert-ArchiveBuild $build
Assert-ArchivePayload $bin
$archiveSdk = "$root/build/deps/libarchive/x64-windows"
foreach ($reader in $archiveReaders) {
    if ((Get-FileHash "$bin/$reader").Hash -ne (Get-FileHash "$archiveSdk/bin/$reader").Hash) {
        throw "Rebuild with the current $reader before packaging"
    }
}
if (!$RuntimeDir) {
    $runtime = @(Get-ChildItem "$env:VCToolsRedistDir/x64/Microsoft.VC*.CRT" -Directory -ErrorAction SilentlyContinue)
    if ($runtime.Count -ne 1) { throw 'Set VCToolsRedistDir or specify the matching x64 CRT with -RuntimeDir.' }
    $RuntimeDir = $runtime[0].FullName
}
$version = (Get-Item "$bin/QuickViewer.exe").VersionInfo.FileVersion -replace '\.0$', ''
if ($version -notmatch '^\d+\.\d+\.\d+$' -or
    !(Select-String -Quiet -Path "$root/QuickViewer/QuickViewer.pro" -Pattern "^VERSION = $([regex]::Escape($version))$")) {
    throw 'Build QuickViewer with the current project version before packaging.'
}

# Stage only distributable files. A viewer run from bin can leave private
# settings, catalog data and recent file paths there.
$dist = (New-Item -ItemType Directory -Force "$build/dist").FullName
$work = (New-Item -ItemType Directory "$build/package-$([guid]::NewGuid())").FullName
$stage = (New-Item -ItemType Directory "$work/QuickViewer").FullName
foreach ($dir in 'database','shaders','translations','iconengines','imageformats','licenses') {
    New-Item -ItemType Directory "$stage/$dir" | Out-Null
}
Copy-Item "$bin/QuickViewer.exe", "$bin/AssociateFilesWithQuickViewer.exe", "$build/lib/QSVGNative0.dll" $stage
Copy-Item "$root/LICENSE", "$root/README.md" $stage
foreach ($reader in $archiveReaders) { Copy-Item -LiteralPath "$bin/$reader" -Destination $stage }
Copy-Item -LiteralPath "$archiveSdk/licenses" -Destination "$stage/licenses/archive" -Recurse
Copy-Item "$RuntimeDir/*.dll" $stage
Copy-Item "$root/QuickViewer/database/schema.sql", "$root/QuickViewer/database/thumbnail.sqlite3.db" "$stage/database"
Copy-Item "$root/QuickViewer/shaders/*.frag" "$stage/shaders"
Copy-Item "$root/AssociateFilesWithQuickViewer/icons/*.ico" "$stage/iconengines"
$translations = "$root/QuickViewer/translations"
# Qt doesn't ship a Greek catalog in the Windows kit. Keep the project's
# fallback and build the application translations with this kit's lrelease.
Copy-Item "$translations/qt_el.qm", "$translations/languages.ini" "$stage/translations"
$qt = Split-Path -Parent (Split-Path -Parent (Get-Command windeployqt.exe).Source)
foreach ($ts in Get-ChildItem "$translations/quickviewer_*.ts") {
    & "$qt/bin/lrelease.exe" $ts.FullName -qm "$stage/translations/$($ts.BaseName).qm"
    $rc = $LASTEXITCODE
    if ($rc) { throw "Translation failed ($rc): $($ts.Name)" }
}

& windeployqt.exe --release --no-compiler-runtime --no-opengl-sw --include-plugins qdirect2d `
    --exclude-plugins qsqlibase,qsqlmimer,qsqloci,qsqlodbc,qsqlpsql --translations ar,es,fr,ja,ru,zh_CN "$stage/QuickViewer.exe"
$rc = $LASTEXITCODE
if ($rc) { throw "windeployqt failed ($rc)" }

# The Qt binary kit includes SPDX notices and versions for its bundled
# libraries (SQLite, compression, font and image codecs).
foreach ($module in 'qtbase','qtsvg','qtimageformats','qttranslations') {
    $notices = @(Get-ChildItem "$qt/sbom/$module-*.spdx" -Exclude '*.source.spdx' -ErrorAction SilentlyContinue)
    if ($notices.Count -ne 1) { throw "Expected one binary SPDX document for $module in $qt/sbom" }
    Copy-Item -LiteralPath $notices[0].FullName -Destination "$stage/licenses"
}

foreach ($handler in 'qjxl','qheif','qheic','qavif','qavif6') {
    if (Test-Path "$stage/imageformats/$handler.dll") {
        throw "Unexpected Qt handler $handler. Check for duplicate codec plugins."
    }
}
foreach ($plugin in 'jxl','heif') {
    Copy-Item "$bin/imageformats/q$plugin.dll" "$stage/imageformats"
    Copy-Item "$bin/licenses/lib$plugin" "$stage/licenses" -Recurse
    foreach ($dll in Get-Content "$root/q$plugin/runtime.txt" -Encoding utf8) {
        Copy-Item -LiteralPath "$bin/$dll" -Destination $stage
    }
}
if (Test-Path -LiteralPath "$build/lib/Halide.txt") {
    Copy-Item "$build/lib/Halide.txt" "$stage/licenses"
}
# The two Qt FlowLayout files share a three-clause BSD example notice.
$flowLayout = Get-Content "$root/QuickViewer/src/widgets/flowlayout.cpp" -Raw -Encoding utf8
$notice = [regex]::Match($flowLayout, '(?s)\A/\*.*?\$QT_END_LICENSE\$.*?\*/')
if (!$notice.Success) { throw 'Missing Qt FlowLayout example notice' }
$notice.Value | Set-Content "$stage/licenses/Qt-FlowLayout.txt" -Encoding utf8
foreach ($notice in 'easyexif/easyexif/LICENSE',
        'ResizeHalf/ResizeHalf/COPYING','zimg/zimg/COPYING','luminor/luminor/LICENSE','qsvgrenderer/svg-native-viewer/LICENSE',
        'QuickViewer/src/qactionmanager/LICENSE','QuickViewer/src/qfullscreenframe/LICENSE',
        'QuickViewer/src/qlanguageselector/LICENSE','QuickViewer/src/qnamedpipe/LICENSE') {
    $component = Split-Path (Split-Path $notice) -Leaf
    Copy-Item "$root/$notice" "$stage/licenses/$component.txt"
}
foreach ($file in 'vcruntime140_1.dll','msvcp140.dll','platforms/qwindows.dll','sqldrivers/qsqlite.dll') {
    if (!(Test-Path -LiteralPath "$stage/$file")) { throw "Missing runtime file $file" }
}

Assert-ArchivePayload $stage -WithNotices

# Compile the exact file list into the uninstaller. Never recursively remove
# an installation directory, which may contain a user's settings and catalog.
$manifest = Join-Path $work 'uninstall.nsh'
$commands = foreach ($file in Get-ChildItem -LiteralPath $stage -Recurse -File) {
    $path = $file.FullName.Substring($stage.Length + 1)
    if ($path -ne 'database\thumbnail.sqlite3.db') { 'Delete "$INSTDIR\' + $path + '"' }
}
$commands += foreach ($dir in Get-ChildItem -LiteralPath $stage -Recurse -Directory | Sort-Object FullName -Descending) {
    'RMDir "$INSTDIR\' + $dir.FullName.Substring($stage.Length + 1) + '"'
}
[IO.File]::WriteAllLines($manifest, [string[]]$commands, [Text.UTF8Encoding]::new($true))
$installer = Join-Path $dist "QuickViewer-$version-windows-x64-setup.exe"
& $MakeNSIS /V3 "/DAPPVERSION=$version" "/DSrcDir=$stage" "/DUninstallFiles=$manifest" "/DOutput=$installer" "$root/QuickViewer/Install.nsi"
$rc = $LASTEXITCODE
if ($rc) { throw "NSIS failed ($rc)" }
Get-FileHash -LiteralPath $installer -Algorithm SHA256
