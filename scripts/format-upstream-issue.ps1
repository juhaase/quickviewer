#Requires -Version 7.2
# To refresh the pinned issue, run ./scripts/format-upstream-issue.ps1 | Set-Clipboard
# and paste into the existing issue body. This script never posts to GitHub.
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot/..").Path
$repo = 'https://github.com/juhaase/quickviewer'
$source = Get-Item -LiteralPath "$root/docs/fixed-upstream-issues.md"
$text = Get-Content -LiteralPath $source.FullName -Raw -Encoding utf8

# The first heading is the issue title. Keep upstream links clickable without
# creating a backlink on each of the original reports.
$body = ($text -replace '\A# [^\r\n]+\r?\n', '').Trim()
$body = $body.Replace('https://github.com/kanryu/quickviewer/issues/',
                      'https://redirect.github.com/kanryu/quickviewer/issues/')

# Relative Markdown links in a file resolve differently on an issue page.
$body = [regex]::Replace($body, '\]\((?!https?://|#)([^)#]+)(#[^)]*)?\)', {
    param($link)
    $item = Get-Item -LiteralPath (Join-Path $source.DirectoryName $link.Groups[1].Value)
    $path = [IO.Path]::GetRelativePath($root, $item.FullName).Replace('\', '/')
    $kind = if ($item.PSIsContainer) { 'tree' } else { 'blob' }
    "]($repo/$kind/master/$path$($link.Groups[2].Value))"
})

"$body`n`n[Source table]($repo/blob/master/docs/fixed-upstream-issues.md)"
