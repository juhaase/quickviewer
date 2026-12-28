# Package a release shadow build from a Qt/MSVC developer shell.
param(
    [Parameter(Mandatory)][string]$BuildDir,
    [string]$RuntimeDir = "$env:VCToolsRedistDir/x64/Microsoft.VC143.CRT",
    [string]$SevenZipDir = "$env:ProgramFiles/7-Zip",
    [string]$MakeNSIS = 'makensis.exe'
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot/..").Path
$build = (Resolve-Path -LiteralPath $BuildDir).Path
$bin = "$build/bin"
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
Copy-Item "$root/LICENSE", "$root/README.md", "$SevenZipDir/7z.dll" $stage
Copy-Item "$RuntimeDir/*.dll" $stage
Copy-Item "$root/QuickViewer/database/schema.sql", "$root/QuickViewer/database/thumbnail.sqlite3.db" "$stage/database"
Copy-Item "$root/QuickViewer/shaders/*.frag" "$stage/shaders"
Copy-Item "$root/AssociateFilesWithQuickViewer/icons/*.ico" "$stage/iconengines"
Copy-Item "$root/QuickViewer/translations/*.qm", "$root/QuickViewer/translations/languages.ini" "$stage/translations"

& windeployqt.exe --release --no-compiler-runtime --no-opengl-sw --include-plugins qdirect2d `
    --exclude-plugins qsqlibase,qsqlmimer,qsqloci,qsqlodbc,qsqlpsql --translations ar,es,fr,ja,ru,zh_CN "$stage/QuickViewer.exe"
$rc = $LASTEXITCODE
if ($rc) { throw "windeployqt failed ($rc)" }

foreach ($plugin in 'jxl','heif') {
    Copy-Item "$bin/imageformats/q$plugin.dll" "$stage/imageformats"
    Copy-Item "$bin/licenses/lib$plugin" "$stage/licenses" -Recurse
}
foreach ($dll in 'jxl','jxl_cms','brotlicommon','brotlidec','brotlienc','heif','libde265','dav1d','aom','libsharpyuv') {
    Copy-Item "$bin/$dll.dll" $stage
}
Copy-Item "$SevenZipDir/License.txt" "$stage/licenses/7-Zip.txt"
Copy-Item "$root/Qt7z/Qt7z/7zip/DOC/copying.txt" "$stage/licenses/7-Zip-LGPL.txt"
foreach ($notice in 'Qt7z/Qt7z/lib7zip/COPYING','unrar/unrar/license.txt','easyexif/easyexif/LICENSE',
        'ResizeHalf/ResizeHalf/COPYING','zimg/zimg/COPYING','luminor/luminor/LICENSE','qsvgrenderer/svg-native-viewer/LICENSE') {
    $component = Split-Path (Split-Path $notice) -Leaf
    Copy-Item "$root/$notice" "$stage/licenses/$component.txt"
}
foreach ($file in 'vcruntime140_1.dll','msvcp140.dll','platforms/qwindows.dll','sqldrivers/qsqlite.dll') {
    if (!(Test-Path -LiteralPath "$stage/$file")) { throw "Missing runtime file $file" }
}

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
