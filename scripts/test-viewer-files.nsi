Unicode true
RequestExecutionLevel user
SilentInstall silent
Name "QuickViewer file installation test"
SetCompress off
OutFile "${Output}"

!include "LogicLib.nsh"
!include "..\QuickViewer\ViewerFiles.nsh"

; The test script makes a separate, disposable directory for each case.
; Never read installation locations or change registration and shortcuts.
Section
  IfFileExists "$EXEDIR\.quickviewer-file-test" +3 0
  SetErrorLevel 1
  Abort
  StrCpy $INSTDIR "$EXEDIR\QuickViewer"
  !ifdef UninstallFiles
    !include "${UninstallFiles}"
  !else
    !insertmacro InstallViewerFiles
    !insertmacro SeedViewerDatabase
    Goto done
    installFailed:
      SetErrorLevel 1
      Abort
    done:
  !endif
SectionEnd
