#Requires -Version 7.2
# QuickViewer source counter v1. Read committed blobs, independent of the working tree.
[CmdletBinding()]
param([string]$Revision = 'HEAD', [switch]$ByFile)

$ErrorActionPreference = 'Stop'
$commit = git rev-parse --verify --end-of-options "$Revision^{commit}"
if ($LASTEXITCODE) { throw "Unknown revision $Revision" }
$paths = @('*.cpp','*.cc','*.c','*.h','*.hpp','*.mm','*.ui','*.frag','*.vert','*.glsl','*.sql',
           'qjxl/*.json','qheif/*.json','scripts/measure-viewer.ps1',
           ':!docs/**',':!luminor/luminor-*/**',':!QuickViewer/src/widgets/flowlayout.*')
$files = [ordered]@{}
git grep --no-color --no-line-number --full-name -I -e '^' $commit -- @paths | ForEach-Object {
    $id, $path, $line = $_ -split ':', 3
    if ($id -ne $commit) { throw "Unexpected git grep output: $_" }
    if (!$files.Contains($path)) { $files[$path] = [Text.StringBuilder]::new() }
    [void]$files[$path].AppendLine($line)
}
$code = $LASTEXITCODE
if ($code) { throw "git grep failed ($code)" }

$counts = foreach ($path in $files.Keys) {
    $pattern = switch ([IO.Path]::GetExtension($path)) {
        '.ui' { '(?<comment>(?s:<!--.*?-->))' }
        '.sql' { "'(?:''|[^'])*'|(?<comment>--[^\n]*|(?s:/\*.*?\*/))" }
        '.ps1' { '(?<comment>^[ \t]*#.*)' }
        default { 'R"(?<d>\w*)\((?s:.*?)\)\k<d>"|"(?:\\.|[^"\\\n])*"|''(?:\\.|[^''\\\n])*''|(?<comment>//[^\n]*|(?s:/\*.*?\*/))' }
    }
    $source = [regex]::Replace($files[$path].ToString(), $pattern, {
        param($m)
        if ($m.Groups['comment'].Success) {
            return $m.Value -replace '[^\n]', ''
        }
        $m.Value
    }, 'Multiline')
    [pscustomobject]@{ Path = $path; Lines = [regex]::Matches($source, '(?m)^[^\n]*\S[^\n]*$').Count }
}
if ($ByFile) { $counts } else {
    [pscustomobject]@{ Counter = 1; Revision = $commit; Files = $counts.Count; Lines = ($counts.Lines | Measure-Object -Sum).Sum }
}
