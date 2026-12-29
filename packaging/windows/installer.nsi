; Putty_Network NSIS Modern UI 2 installer script.
; Build with:
;   makensis /DVERSION=0.85.0 /DSTAGE_DIR=build\stage\Putty_Network-0.85.0-win64 ^
;            /DICON_FILE=windows\puttyins.ico /DLICENCE_FILE=LICENCE ^
;            /DOUTFILE=build\pkg\Putty_Network-0.85.0-win64-setup.exe ^
;            packaging\windows\installer.nsi

!include "MUI2.nsh"

!ifndef VERSION
  !define VERSION "0.85.0"
!endif
!ifndef STAGE_DIR
  !define STAGE_DIR "build\stage\Putty_Network-${VERSION}-win64"
!endif
!ifndef ICON_FILE
  !define ICON_FILE "windows\puttyins.ico"
!endif
!ifndef LICENCE_FILE
  !define LICENCE_FILE "LICENCE"
!endif
!ifndef OUTFILE
  !define OUTFILE "build\pkg\Putty_Network-${VERSION}-win64-setup.exe"
!endif

Unicode True
RequestExecutionLevel admin
SetCompressor /SOLID lzma

Name "Putty_Network ${VERSION}"
OutFile "${OUTFILE}"
InstallDir "$PROGRAMFILES64\Putty_Network"
InstallDirRegKey HKLM "Software\Putty_Network" "InstallDir"
BrandingText "Putty_Network - Istomin Cyril"

!define MUI_ABORTWARNING
!define MUI_ICON "${ICON_FILE}"
!define MUI_UNICON "${ICON_FILE}"
!define MUI_FINISHPAGE_RUN "$INSTDIR\putty.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Launch Putty_Network"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${LICENCE_FILE}"
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"

Section "Putty_Network Core" SecCore
  SectionIn RO

  SetOutPath "$INSTDIR"
  File /r "${STAGE_DIR}\*.*"

  WriteRegStr HKLM "Software\Putty_Network" "InstallDir" "$INSTDIR"
  WriteUninstaller "$INSTDIR\Uninstall.exe"

  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Putty_Network" "DisplayName" "Putty_Network"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Putty_Network" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Putty_Network" "Publisher" "Istomin Cyril"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Putty_Network" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Putty_Network" "DisplayIcon" "$INSTDIR\putty.exe"
  WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Putty_Network" "NoModify" 1
  WriteRegDWORD HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Putty_Network" "NoRepair" 1

  CreateDirectory "$SMPROGRAMS\Putty_Network"
  CreateShortcut "$SMPROGRAMS\Putty_Network\Putty_Network.lnk" "$INSTDIR\putty.exe"
  IfFileExists "$INSTDIR\puttygen.exe" 0 +2
    CreateShortcut "$SMPROGRAMS\Putty_Network\PuTTYgen.lnk" "$INSTDIR\puttygen.exe"
  IfFileExists "$INSTDIR\pageant.exe" 0 +2
    CreateShortcut "$SMPROGRAMS\Putty_Network\Pageant.lnk" "$INSTDIR\pageant.exe"
  CreateShortcut "$SMPROGRAMS\Putty_Network\Uninstall.lnk" "$INSTDIR\Uninstall.exe"
SectionEnd

Section "Desktop Shortcut" SecDesktop
  CreateShortcut "$DESKTOP\Putty_Network.lnk" "$INSTDIR\putty.exe"
SectionEnd

Section /o "Register ssh:// and telnet:// URL handlers" SecUrlHandlers
  WriteRegStr HKCR "ssh" "" "URL:SSH Protocol"
  WriteRegStr HKCR "ssh" "URL Protocol" ""
  WriteRegStr HKCR "ssh\DefaultIcon" "" "$INSTDIR\putty.exe,0"
  WriteRegStr HKCR "ssh\shell\open\command" "" '"$INSTDIR\putty.exe" "%1"'

  WriteRegStr HKCR "telnet" "" "URL:Telnet Protocol"
  WriteRegStr HKCR "telnet" "URL Protocol" ""
  WriteRegStr HKCR "telnet\DefaultIcon" "" "$INSTDIR\putty.exe,0"
  WriteRegStr HKCR "telnet\shell\open\command" "" '"$INSTDIR\putty.exe" "%1"'
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecCore} "Putty_Network binaries, syntax highlight profiles, and licence."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecDesktop} "Create a shortcut on the Desktop."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecUrlHandlers} "Open ssh:// and telnet:// links directly with Putty_Network."
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Section "Uninstall"
  RMDir /r "$INSTDIR\profiles"
  Delete "$INSTDIR\putty.exe"
  Delete "$INSTDIR\puttytel.exe"
  Delete "$INSTDIR\plink.exe"
  Delete "$INSTDIR\pscp.exe"
  Delete "$INSTDIR\psftp.exe"
  Delete "$INSTDIR\pageant.exe"
  Delete "$INSTDIR\puttygen.exe"
  Delete "$INSTDIR\pterm.exe"
  Delete "$INSTDIR\README.md"
  Delete "$INSTDIR\LICENCE"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"

  Delete "$DESKTOP\Putty_Network.lnk"
  RMDir /r "$SMPROGRAMS\Putty_Network"

  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Putty_Network"
  DeleteRegKey HKLM "Software\Putty_Network"
  DeleteRegKey HKCR "ssh"
  DeleteRegKey HKCR "telnet"
SectionEnd
