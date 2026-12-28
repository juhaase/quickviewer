Unicode true
RequestExecutionLevel user
SetCompressor /SOLID lzma
!include "x64.nsh"
!include "LogicLib.nsh"
!define AppKey "Software\Microsoft\Windows\CurrentVersion\Uninstall\QuickViewer"

Name "QuickViewer ${APPVERSION}"
OutFile "${Output}"
InstallDir "$LOCALAPPDATA\Programs\QuickViewer"
InstallDirRegKey HKCU "${AppKey}" "InstallLocation"
Icon "icons\appicon.ico"
VIProductVersion "${APPVERSION}.0"
VIAddVersionKey "ProductName" "QuickViewer"
VIAddVersionKey "FileDescription" "QuickViewer Windows x64 Installer"
VIAddVersionKey "FileVersion" "${APPVERSION}"
VIAddVersionKey "ProductVersion" "${APPVERSION}"
VIAddVersionKey "LegalCopyright" "QuickViewer contributors"

Page license
Page directory
Page instfiles
UninstPage uninstConfirm
UninstPage instfiles
LicenseData "${SrcDir}\LICENSE"

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "QuickViewer requires 64-bit Windows." /SD IDOK
    Abort
  ${EndIf}
  SetRegView 64
FunctionEnd

Section
  SetOutPath "$INSTDIR"
  File /r /x thumbnail.sqlite3.db "${SrcDir}\*"
  SetOutPath "$INSTDIR\database"
  SetOverwrite off
  File "${SrcDir}\database\thumbnail.sqlite3.db"
  SetOverwrite on
  SetOutPath "$INSTDIR"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortcut "$SMPROGRAMS\QuickViewer.lnk" "$INSTDIR\QuickViewer.exe"
  WriteRegStr HKCU "${AppKey}" "DisplayName" "QuickViewer"
  WriteRegStr HKCU "${AppKey}" "DisplayIcon" "$INSTDIR\QuickViewer.exe"
  WriteRegStr HKCU "${AppKey}" "DisplayVersion" "${APPVERSION}"
  WriteRegStr HKCU "${AppKey}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${AppKey}" "Publisher" "QuickViewer contributors"
  WriteRegStr HKCU "${AppKey}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD HKCU "${AppKey}" "NoModify" 1
  WriteRegDWORD HKCU "${AppKey}" "NoRepair" 1
SectionEnd

Section "Uninstall"
  SetRegView 64
  !include "${UninstallFiles}"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\QuickViewer.lnk"
  DeleteRegKey HKCU "${AppKey}"
SectionEnd
