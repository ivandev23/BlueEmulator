!include "MUI2.nsh"

Unicode true
SetCompressor /SOLID lzma

Name "BlueEmulator 1.0.0"
OutFile "${OUT_EXE}"
InstallDir "$LOCALAPPDATA\BlueEmulator"
InstallDirRegKey HKCU "Software\BlueEmulator" "InstallDir"
RequestExecutionLevel user

!define MUI_ABORTWARNING
!define MUI_ICON "${ICON_FILE}"
!define MUI_UNICON "${ICON_FILE}"
!define MUI_FINISHPAGE_RUN "$INSTDIR\BlueEmulator.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Abrir BlueEmulator ahora"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "Spanish"
!insertmacro MUI_LANGUAGE "English"

Section "BlueEmulator" SecMain
    SetOutPath "$INSTDIR"
    File /r "${STAGE_DIR}\*.*"

    WriteUninstaller "$INSTDIR\Uninstall.exe"
    WriteRegStr HKCU "Software\BlueEmulator" "InstallDir" "$INSTDIR"

    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\BlueEmulator" \
        "DisplayName" "BlueEmulator"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\BlueEmulator" \
        "DisplayVersion" "1.0.0"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\BlueEmulator" \
        "Publisher" "BlueEmulator"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\BlueEmulator" \
        "DisplayIcon" "$INSTDIR\BlueEmulator.exe,0"
    WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\BlueEmulator" \
        "UninstallString" '"$INSTDIR\Uninstall.exe"'
    WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\BlueEmulator" \
        "NoModify" 1
    WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\BlueEmulator" \
        "NoRepair" 1

    CreateDirectory "$SMPROGRAMS\BlueEmulator"
    CreateShortCut "$SMPROGRAMS\BlueEmulator\BlueEmulator.lnk" "$INSTDIR\BlueEmulator.exe" "" "$INSTDIR\assets\icon.ico" 0
    CreateShortCut "$SMPROGRAMS\BlueEmulator\Desinstalar BlueEmulator.lnk" "$INSTDIR\Uninstall.exe"
    CreateShortCut "$DESKTOP\BlueEmulator.lnk" "$INSTDIR\BlueEmulator.exe" "" "$INSTDIR\assets\icon.ico" 0
SectionEnd

Section "Uninstall"
    Delete "$DESKTOP\BlueEmulator.lnk"
    Delete "$SMPROGRAMS\BlueEmulator\BlueEmulator.lnk"
    Delete "$SMPROGRAMS\BlueEmulator\Desinstalar BlueEmulator.lnk"
    RMDir "$SMPROGRAMS\BlueEmulator"

    Delete "$INSTDIR\Uninstall.exe"
    RMDir /r "$INSTDIR"

    DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\BlueEmulator"
    DeleteRegKey HKCU "Software\BlueEmulator"
SectionEnd
