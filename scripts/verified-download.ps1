# Callers supply a pinned digest from the distribution source. Only publish
# complete downloads to the cache, even when a connection is interrupted.
function Get-VerifiedFile([string]$Url, [string]$Path, [string]$Sha256) {
    if ($Url -notlike 'https://*' -or $Sha256 -notmatch '^[0-9a-f]{64}$') {
        throw "Expected an HTTPS URL and a SHA-256 digest for $Path"
    }
    $cached = Test-Path -LiteralPath $Path -PathType Leaf
    $file = if ($cached) { $Path } else { "$Path.$([guid]::NewGuid()).part" }
    if (!$cached) {
        if ($Url.StartsWith('https://sourceforge.net/projects/nsis/files/')) {
            # SourceForge sometimes serves an HTML mirror selector even for a
            # direct archive request. Follow its short-lived HTTPS link only.
            $page = "$Url/download"
            $html = (Invoke-WebRequest $page -SessionVariable sf -TimeoutSec 45).Content
            if ($html -notmatch 'data-release-url="([^"]+)"') { throw 'No NSIS download link' }
            $link = [Net.WebUtility]::HtmlDecode($Matches[1])
            if (!$link.StartsWith('https://downloads.sourceforge.net/project/nsis/')) {
                throw 'Unexpected NSIS download link'
            }
            Invoke-WebRequest $link -WebSession $sf -Headers @{ Referer = $page } -OutFile $file -TimeoutSec 120
        } else {
            Invoke-WebRequest -Uri $Url -OutFile $file -TimeoutSec 450 -MaximumRetryCount 1
        }
    }
    if ((Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash -ne $Sha256) {
        throw "Checksum mismatch for $file. Check the source before retrying."
    }
    if (!$cached) { Move-Item -LiteralPath $file -Destination $Path }
}
