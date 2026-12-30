# windeployqt uses the same Qt widget catalogs as development tests.
# Greek is shipped separately. The SDK has no Qt 6 widget catalog for pt_PT.
param([string]$Catalogs, [string]$Qt)

foreach ($line in Get-Content -LiteralPath "$Catalogs/languages.ini" -Encoding utf8) {
    if ($line -match '^Code=([a-z]{2}(?:_[A-Z]{2})?)$') {
        $code = $Matches[1]
        if (Test-Path -LiteralPath "$Qt/translations/qtbase_$code.qm") { $code }
    }
}
