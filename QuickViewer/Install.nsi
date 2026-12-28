Unicode true
RequestExecutionLevel user
SetCompressor /SOLID lzma
!include "x64.nsh"
!include "LogicLib.nsh"
!include "FileFunc.nsh"
!include "nsDialogs.nsh"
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

Var MachineInstall
Var AllUsersRadio
Var MachineVersion
Var UserVersion
Var SkipScope
Var SettingsCheckbox
Var ImportDir
Var ProfileDir
Var CatalogDir
Var BackupDir
Var FreshProfile

Page custom ScopePage ScopeLeave
Page license
PageEx directory
  PageCallbacks DirectoryPage
PageExEnd
Page custom SettingsPage SettingsLeave
Page instfiles
UninstPage uninstConfirm
UninstPage instfiles
LicenseData "${SrcDir}\LICENSE"

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "QuickViewer requires 64-bit Windows." /SD IDOK
    Abort
  ${EndIf}
  ; Both the original 1.2.x installer and our all-users installs use the
  ; 32-bit uninstall key. Per-user setup records its path in the 64-bit view.
  SetRegView 32
  ReadRegStr $MachineVersion HKLM "${AppKey}" "DisplayVersion"
  SetRegView 64
  ReadRegStr $UserVersion HKCU "${AppKey}" "DisplayVersion"
  SetShellVarContext current

  ${GetParameters} $0
  ClearErrors
  ${GetOptions} $0 "/CurrentUser" $1
  ${If} ${Errors}
  ${AndIf} $MachineVersion != ""
  ${AndIf} $UserVersion == ""
    StrCpy $MachineInstall 1
  ${EndIf}

  ClearErrors
  ${GetOptions} $0 "/AllUsers" $1
  ${If} ${Errors}
    ; Interactive setup asks for elevation only after the user confirms.
    ${IfNot} ${Silent}
    ${OrIf} $MachineInstall != 1
      Return
    ${EndIf}
  ${EndIf}
  UserInfo::GetAccountType
  Pop $0
  ${If} $0 != "Admin"
    MessageBox MB_OK|MB_ICONSTOP "Run setup as administrator to install for all users." /SD IDOK
    SetErrorLevel 1
    Abort
  ${EndIf}
  StrCpy $MachineInstall 1
  StrCpy $SkipScope 1
FunctionEnd

Function ScopePage
  ${If} $SkipScope == 1
    Abort
  ${EndIf}
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}
  ${NSD_CreateLabel} 0 0 100% 14u "Who should be able to use QuickViewer?"
  Pop $0
  ${NSD_CreateRadioButton} 0 20u 100% 14u "Just for &me"
  Pop $1
  ${NSD_CreateRadioButton} 0 42u 100% 14u "&All users of this computer (requires administrator access)"
  Pop $AllUsersRadio
  ${If} $MachineInstall == 1
    ${NSD_Check} $AllUsersRadio
  ${Else}
    ${NSD_Check} $1
  ${EndIf}

  ${If} $MachineVersion != ""
  ${AndIf} $UserVersion != ""
    ${NSD_CreateLabel} 0 70u 100% 42u "QuickViewer is installed for your account ($UserVersion) and for all users ($MachineVersion). Choose which copy to update."
    Pop $0
  ${ElseIf} $MachineVersion != ""
    ${NSD_CreateLabel} 0 70u 100% 42u "QuickViewer $MachineVersion is installed for all users. Choose All users to update it in Program Files. Just for me installs a separate copy."
    Pop $0
  ${ElseIf} $UserVersion != ""
    ${NSD_CreateLabel} 0 70u 100% 42u "QuickViewer $UserVersion is installed for your account. Choose Just for me to update it. All users installs a separate copy."
    Pop $0
  ${EndIf}
  nsDialogs::Show
FunctionEnd

Function ScopeLeave
  ${NSD_GetState} $AllUsersRadio $MachineInstall
FunctionEnd

Function DirectoryPage
  ; The viewer recognizes Program Files and stores data in each user's profile.
  ${If} $MachineInstall == 1
    Abort
  ${EndIf}
FunctionEnd

Function FindProfile
  ; Use the same paths as QVApplication. Never mix two existing profiles.
  StrCpy $ImportDir ""
  ${If} $MachineInstall == 1
    StrCpy $ProfileDir "$APPDATA\QuickViewer"
    StrCpy $CatalogDir "$ProfileDir"
    ReadRegStr $0 HKCU64 "${AppKey}" "InstallLocation"
  ${Else}
    StrCpy $ProfileDir "$INSTDIR"
    StrCpy $CatalogDir "$INSTDIR\database"
    StrCpy $0 "$APPDATA\QuickViewer"
  ${EndIf}

  ${If} ${FileExists} "$ProfileDir\quickviewer.ini"
  ${OrIf} ${FileExists} "$ProfileDir\progress.ini"
  ${OrIf} ${FileExists} "$CatalogDir\thumbnail.sqlite3.db"
    Return
  ${EndIf}
  ${If} $0 != ""
    ${If} ${FileExists} "$0\quickviewer.ini"
    ${OrIf} ${FileExists} "$0\progress.ini"
      StrCpy $ImportDir "$0"
      Return
    ${EndIf}
  ${EndIf}
  StrCpy $ProfileDir ""
FunctionEnd

Function SettingsPage
  ; Going Back and choosing another folder must never carry a reset across.
  StrCpy $FreshProfile 0
  Call FindProfile
  ${If} $ProfileDir == ""
    Abort
  ${EndIf}

  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}
  ${NSD_CreateCheckbox} 0 0 100% 14u "&Keep existing settings"
  Pop $SettingsCheckbox
  ${NSD_Check} $SettingsCheckbox
  ${If} $ImportDir != ""
    StrCpy $1 "Setup can copy your settings and reading history from the following folder. Clear this box to start fresh. The original profile will stay in place.$\r$\n$\r$\n$ImportDir"
  ${Else}
    StrCpy $1 "Clear this box for a fresh start. Setup will move your settings, reading history and default catalog to a dated backup folder inside:$\r$\n$\r$\n$ProfileDir"
  ${EndIf}
  ${NSD_CreateLabel} 0 22u 100% 80u "$1"
  Pop $0
  ${NSD_CreateLabel} 0 108u 100% 22u "This choice affects only your Windows account."
  Pop $0
  nsDialogs::Show
FunctionEnd

Function SettingsLeave
  ${NSD_GetState} $SettingsCheckbox $0
  ${If} $0 == ${BST_UNCHECKED}
    StrCpy $FreshProfile 1
  ${EndIf}
FunctionEnd

!macro ProfileFiles Action
  !insertmacro ${Action} "$ProfileDir" "quickviewer.ini"
  !insertmacro ${Action} "$ProfileDir" "progress.ini"
  !insertmacro ${Action} "$CatalogDir" "thumbnail.sqlite3.db"
  !insertmacro ${Action} "$CatalogDir" "thumbnail.sqlite3.db-wal"
  !insertmacro ${Action} "$CatalogDir" "thumbnail.sqlite3.db-shm"
  !insertmacro ${Action} "$CatalogDir" "thumbnail.sqlite3.db-journal"
!macroend

!macro BackupFile Dir Name
  ${If} ${FileExists} "${Dir}\${Name}"
    ClearErrors
    Rename "${Dir}\${Name}" "$BackupDir\${Name}"
    IfErrors backupFailed
  ${EndIf}
!macroend

!macro RestoreFile Dir Name
  Rename "$BackupDir\${Name}" "${Dir}\${Name}"
!macroend

Function BackupProfile
  ${GetTime} "" "L" $0 $1 $2 $3 $4 $5 $6
  StrCpy $BackupDir "$ProfileDir\QuickViewer-backup-$2$1$0-$4$5$6"
  ; Create a new folder exclusively. Never reuse an earlier backup.
  System::Call 'kernel32::CreateDirectoryW(w "$BackupDir", p 0) i.r0'
  StrCmp $0 0 backupError
  DetailPrint "Backing up QuickViewer data to $BackupDir"
  !insertmacro ProfileFiles BackupFile
  Return

  backupFailed:
    !insertmacro ProfileFiles RestoreFile
    RMDir "$BackupDir"
  backupError:
    MessageBox MB_ICONSTOP "Could not back up your profile. Close QuickViewer and retry. Check for any files left in $BackupDir." /SD IDOK
    Abort
FunctionEnd

Function ApplyProfile
  ${If} $ProfileDir == ""
    Return
  ${EndIf}
  ClearErrors
  ${If} $FreshProfile == 1
    ${If} $ImportDir == ""
      Call BackupProfile
    ${EndIf}
    ; Per-user installs get a stock catalog below. For Program Files create
    ; an empty INI so a later upgrade cannot import the profile we declined.
    ${If} $MachineInstall == 1
      CreateDirectory "$ProfileDir"
      FileOpen $0 "$ProfileDir\quickviewer.ini" a
      IfErrors profileError
      FileClose $0
    ${EndIf}
  ${ElseIf} $ImportDir != ""
    CreateDirectory "$ProfileDir"
    ${If} ${FileExists} "$ImportDir\quickviewer.ini"
    ${AndIfNot} ${FileExists} "$ProfileDir\quickviewer.ini"
      CopyFiles /SILENT "$ImportDir\quickviewer.ini" "$ProfileDir"
    ${EndIf}
    ${If} ${FileExists} "$ImportDir\progress.ini"
    ${AndIfNot} ${FileExists} "$ProfileDir\progress.ini"
      CopyFiles /SILENT "$ImportDir\progress.ini" "$ProfileDir"
    ${EndIf}
    IfErrors profileError
  ${EndIf}
  Return

  profileError:
    MessageBox MB_ICONSTOP "Could not set up your QuickViewer profile in $ProfileDir." /SD IDOK
    Abort
FunctionEnd

Function un.onInit
  SetRegView 64
  SetShellVarContext current
  ${If} $INSTDIR == "$PROGRAMFILES64\QuickViewer"
    SetShellVarContext all
    SetRegView 32
    UserInfo::GetAccountType
    Pop $0
    ${If} $0 != "Admin"
      IfSilent denied
      ClearErrors
      ExecShell "runas" "$PROGRAMFILES64\QuickViewer\Uninstall.exe"
      IfErrors denied
      Quit
      denied:
      SetErrorLevel 1
      Abort
    ${EndIf}
  ${EndIf}
  ReadRegStr $0 SHCTX "${AppKey}" "InstallLocation"
  ${If} $0 != $INSTDIR
    MessageBox MB_OK|MB_ICONSTOP "This uninstaller does not match the registered installation." /SD IDOK
    Abort
  ${EndIf}
FunctionEnd

Section
  ${If} $MachineInstall == 1
    StrCpy $INSTDIR "$PROGRAMFILES64\QuickViewer"
    UserInfo::GetAccountType
    Pop $0
    ${If} $0 != "Admin"
      ; Elevate only the program install, never the caller's profile. An
      ; alternate administrator account may have a completely different profile.
      GetFileTime "$INSTDIR\Uninstall.exe" $0 $1
      ClearErrors
      ExecShellWait "runas" "$EXEPATH" "/S /AllUsers"
      IfErrors installFailed
      ; ExecShellWait cannot return the child's exit code. Check for a newly
      ; written uninstaller and the completed registration before resetting.
      GetFileTime "$INSTDIR\Uninstall.exe" $2 $3
      IfErrors installFailed
      ${If} $0 == $2
      ${AndIf} $1 == $3
        Goto installFailed
      ${EndIf}
      ReadRegStr $0 HKLM32 "${AppKey}" "DisplayVersion"
      StrCmp $0 "${APPVERSION}" installed installFailed
    ${EndIf}
    SetShellVarContext all
    SetRegView 32
  ${ElseIf} $INSTDIR == "$PROGRAMFILES64\QuickViewer"
    MessageBox MB_OK|MB_ICONSTOP "Choose All users to install in Program Files." /SD IDOK
    Abort
  ${EndIf}
  SetOutPath "$INSTDIR"
  File /r /x thumbnail.sqlite3.db "${SrcDir}\*"
  ${If} $MachineInstall != 1
    ${If} ${Silent}
      Call FindProfile
    ${EndIf}
    Call ApplyProfile
  ${EndIf}
  SetOutPath "$INSTDIR\database"
  SetOverwrite off
  File "${SrcDir}\database\thumbnail.sqlite3.db"
  SetOverwrite on
  SetOutPath "$INSTDIR"
  ClearErrors
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortcut "$SMPROGRAMS\QuickViewer.lnk" "$INSTDIR\QuickViewer.exe"
  WriteRegStr SHCTX "${AppKey}" "DisplayName" "QuickViewer"
  WriteRegStr SHCTX "${AppKey}" "DisplayIcon" "$INSTDIR\QuickViewer.exe"
  WriteRegStr SHCTX "${AppKey}" "DisplayVersion" "${APPVERSION}"
  WriteRegStr SHCTX "${AppKey}" "InstallLocation" "$INSTDIR"
  WriteRegStr SHCTX "${AppKey}" "Publisher" "QuickViewer contributors"
  WriteRegStr SHCTX "${AppKey}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD SHCTX "${AppKey}" "NoModify" 1
  WriteRegDWORD SHCTX "${AppKey}" "NoRepair" 1
  IfErrors installFailed
  installed:
    ${If} $MachineInstall == 1
    ${AndIfNot} ${Silent}
      Call ApplyProfile
    ${EndIf}
    Goto done
  installFailed:
    MessageBox MB_ICONSTOP "QuickViewer setup could not finish. Close QuickViewer and check your installation permissions." /SD IDOK
    SetErrorLevel 1
    Abort
  done:
SectionEnd

Section "Uninstall"
  !include "${UninstallFiles}"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\QuickViewer.lnk"
  DeleteRegKey SHCTX "${AppKey}"
SectionEnd
