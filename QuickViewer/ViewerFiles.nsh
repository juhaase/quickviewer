; Shared by setup and the disposable installation test.
!macro InstallViewerFiles
  ClearErrors
  SetOutPath "$INSTDIR"
  File /r /x thumbnail.sqlite3.db "${SrcDir}\*"
  IfErrors installFailed

  ; Only previous QuickViewer archive installs supplied this pair of notices.
  ; Leave unrelated files and the user's catalog and settings alone.
  ${If} ${FileExists} "$INSTDIR\licenses\7-Zip.txt"
  ${AndIf} ${FileExists} "$INSTDIR\licenses\unrar.txt"
    ClearErrors
    Delete "$INSTDIR\7z.dll"
    IfErrors installFailed
    Delete "$INSTDIR\licenses\7-Zip-LGPL.txt"
    Delete "$INSTDIR\licenses\7-Zip.txt"
    Delete "$INSTDIR\licenses\lib7zip.txt"
    Delete "$INSTDIR\licenses\unrar.txt"
    IfErrors installFailed
  ${EndIf}
!macroend

!macro SeedViewerDatabase
  ClearErrors
  SetOutPath "$INSTDIR\database"
  SetOverwrite off
  File "${SrcDir}\database\thumbnail.sqlite3.db"
  SetOverwrite on
  SetOutPath "$INSTDIR"
  IfErrors installFailed
!macroend
