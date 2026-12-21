; =============================================================================
; PintaCast — instalador para Windows (NSIS 3, licencia zlib)
;
; Lo ejecuta empaquetar_windows.sh --instalador:
;   makensis -DVERSION=1.0.0 -DDIST=<carpeta dist> -DOUTFILE=<salida.exe> -DROOT=<repo> pintacast.nsi
;
; - Instala en "Archivos de programa\DonatellaTech\PintaCast" (todos los usuarios).
; - Accesos en el menú Inicio y, opcional, en el escritorio.
; - Regla del Firewall de Windows solo para redes privadas (opcional, marcada).
; - Modo silencioso: PintaCast-X.Y.Z-win64.exe /S   (lo usa winget).
; - El desinstalador no borra los ajustes del usuario (%APPDATA%\DonatellaTech\PintaCast).
; =============================================================================
Unicode true
SetCompressor /SOLID lzma
ManifestDPIAware true

!ifndef VERSION
  !error "Falta -DVERSION=x.y.z"
!endif
!ifndef DIST
  !error "Falta -DDIST=<carpeta dist>"
!endif
!ifndef ROOT
  !define ROOT ".."
!endif
!ifndef OUTFILE
  !define OUTFILE "PintaCast-${VERSION}-win64.exe"
!endif

!define APP        "PintaCast"
!define EXE        "pintacast.exe"
!define PUBLISHER  "DonatellaTech"
!define WEBSITE    "https://donatellatech.com/Pinta/"
!define UNINSTKEY  "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP}"
!define FWRULE     "PintaCast (DonatellaTech)"

!include "MUI2.nsh"
!include "x64.nsh"
!include "FileFunc.nsh"

Name "${APP} ${VERSION}"
OutFile "${OUTFILE}"
InstallDir "$PROGRAMFILES64\${PUBLISHER}\${APP}"
RequestExecutionLevel admin
BrandingText "${PUBLISHER} · ${APP} ${VERSION}"

VIProductVersion "${VERSION}.0"
VIAddVersionKey /LANG=1033 "ProductName" "${APP}"
VIAddVersionKey /LANG=1033 "ProductVersion" "${VERSION}"
VIAddVersionKey /LANG=1033 "FileVersion" "${VERSION}"
VIAddVersionKey /LANG=1033 "CompanyName" "${PUBLISHER}"
VIAddVersionKey /LANG=1033 "FileDescription" "${APP} installer"
VIAddVersionKey /LANG=1033 "LegalCopyright" "Copyright (c) 2026 Carlos N. Perez-Montenegro (DonatellaTech). MIT License."

!define MUI_ICON   "${ROOT}\assets\icon.ico"
!define MUI_UNICON "${ROOT}\assets\icon.ico"
!define MUI_ABORTWARNING
!define MUI_COMPONENTSPAGE_NODESC
!define MUI_FINISHPAGE_RUN "$INSTDIR\bin\${EXE}"
!define MUI_FINISHPAGE_LINK "donatellatech.com/Pinta"
!define MUI_FINISHPAGE_LINK_LOCATION "${WEBSITE}"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${ROOT}\LICENSE"
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Spanish"
!insertmacro MUI_LANGUAGE "Italian"

LangString SecMain    ${LANG_ENGLISH} "PintaCast (required)"
LangString SecMain    ${LANG_SPANISH} "PintaCast (obligatorio)"
LangString SecMain    ${LANG_ITALIAN} "PintaCast (obbligatorio)"
LangString SecDesktop ${LANG_ENGLISH} "Desktop shortcut"
LangString SecDesktop ${LANG_SPANISH} "Acceso directo en el escritorio"
LangString SecDesktop ${LANG_ITALIAN} "Collegamento sul desktop"
LangString SecFw      ${LANG_ENGLISH} "Allow in Windows Firewall (private networks only)"
LangString SecFw      ${LANG_SPANISH} "Permitir en el Firewall de Windows (solo redes privadas)"
LangString SecFw      ${LANG_ITALIAN} "Consenti in Windows Firewall (solo reti private)"
LangString Need64     ${LANG_ENGLISH} "PintaCast requires 64-bit Windows."
LangString Need64     ${LANG_SPANISH} "PintaCast necesita Windows de 64 bits."
LangString Need64     ${LANG_ITALIAN} "PintaCast richiede Windows a 64 bit."
LangString Licenses   ${LANG_ENGLISH} "Third-party licenses"
LangString Licenses   ${LANG_SPANISH} "Licencias de terceros"
LangString Licenses   ${LANG_ITALIAN} "Licenze di terze parti"

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "$(Need64)" /SD IDOK
    Abort
  ${EndIf}
  SetRegView 64
  ; Actualización: reutilizar la carpeta de la instalación anterior
  ReadRegStr $0 HKLM "${UNINSTKEY}" "InstallLocation"
  StrCmp $0 "" +2
    StrCpy $INSTDIR $0
  !insertmacro MUI_LANGDLL_DISPLAY
FunctionEnd

Section "$(SecMain)" SEC_MAIN
  SectionIn RO
  SetShellVarContext all
  ; Quitar archivos de una versión anterior (DLL que ya no se usan)
  RMDir /r "$INSTDIR\bin"
  RMDir /r "$INSTDIR\lib"
  RMDir /r "$INSTDIR\share"
  RMDir /r "$INSTDIR\licenses"

  SetOutPath "$INSTDIR"
  File /r "${DIST}\*.*"
  WriteUninstaller "$INSTDIR\uninstall.exe"

  CreateDirectory "$SMPROGRAMS\${APP}"
  CreateShortcut "$SMPROGRAMS\${APP}\${APP}.lnk" "$INSTDIR\bin\${EXE}" "" "$INSTDIR\bin\${EXE}" 0
  CreateShortcut "$SMPROGRAMS\${APP}\$(Licenses).lnk" "$INSTDIR\licenses"

  WriteRegStr   HKLM "${UNINSTKEY}" "DisplayName"     "${APP}"
  WriteRegStr   HKLM "${UNINSTKEY}" "DisplayVersion"  "${VERSION}"
  WriteRegStr   HKLM "${UNINSTKEY}" "Publisher"       "${PUBLISHER}"
  WriteRegStr   HKLM "${UNINSTKEY}" "DisplayIcon"     "$INSTDIR\bin\${EXE}"
  WriteRegStr   HKLM "${UNINSTKEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr   HKLM "${UNINSTKEY}" "URLInfoAbout"    "${WEBSITE}"
  WriteRegStr   HKLM "${UNINSTKEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegStr   HKLM "${UNINSTKEY}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
  WriteRegDWORD HKLM "${UNINSTKEY}" "NoModify" 1
  WriteRegDWORD HKLM "${UNINSTKEY}" "NoRepair" 1
  ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
  IntFmt $0 "0x%08X" $0
  WriteRegDWORD HKLM "${UNINSTKEY}" "EstimatedSize" "$0"
SectionEnd

Section "$(SecDesktop)" SEC_DESKTOP
  SetShellVarContext all
  CreateShortcut "$DESKTOP\${APP}.lnk" "$INSTDIR\bin\${EXE}" "" "$INSTDIR\bin\${EXE}" 0
SectionEnd

Section "$(SecFw)" SEC_FW
  ; Sin esta regla el TV no puede descargar los archivos que PintaCast sirve en la red local.
  nsExec::ExecToLog 'netsh advfirewall firewall delete rule name="${FWRULE}"'
  Pop $0
  nsExec::ExecToLog 'netsh advfirewall firewall add rule name="${FWRULE}" dir=in action=allow program="$INSTDIR\bin\${EXE}" enable=yes profile=private'
  Pop $0
SectionEnd

Section "Uninstall"
  SetShellVarContext all
  SetRegView 64
  nsExec::ExecToLog 'netsh advfirewall firewall delete rule name="${FWRULE}"'
  Pop $0
  Delete "$DESKTOP\${APP}.lnk"
  RMDir /r "$SMPROGRAMS\${APP}"
  RMDir /r "$INSTDIR\bin"
  RMDir /r "$INSTDIR\lib"
  RMDir /r "$INSTDIR\share"
  RMDir /r "$INSTDIR\licenses"
  Delete "$INSTDIR\LICENSE"
  Delete "$INSTDIR\THIRD_PARTY_NOTICES.md"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"
  RMDir "$INSTDIR\.."
  DeleteRegKey HKLM "${UNINSTKEY}"
SectionEnd

Function un.onInit
  SetRegView 64
  !insertmacro MUI_UNGETLANGUAGE
FunctionEnd
