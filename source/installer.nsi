Unicode true
!include "MUI2.nsh"

!define PRODUCT_NAME "GIF-Overlay"
!define PRODUCT_VERSION "1.1.3"
!define PRODUCT_PUBLISHER "B1T-soft"
; Keep the legacy registry/install location to upgrade existing 1.1.x installations in place.
!define PRODUCT_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\NeonchikiGifOverlay"

Name "${PRODUCT_NAME} ${PRODUCT_VERSION}"
OutFile "dist/GIF-Overlay-Setup-${PRODUCT_VERSION}.exe"
InstallDir "$LOCALAPPDATA\Programs\GIF-Overlay"
InstallDirRegKey HKCU "Software\B1T-soft\Neonchiki GIF Overlay" "InstallDir"
RequestExecutionLevel user
SetCompressor /SOLID lzma
ShowInstDetails show
ShowUninstDetails show
WindowIcon off

; A transparent resource prevents Windows from substituting a branded/default app icon.
!define MUI_ICON "dist/no-icon.ico"
!define MUI_UNICON "dist/no-icon.ico"
!define MUI_WELCOMEFINISHPAGE_BITMAP "dist/blank-wizard.bmp"
!define MUI_UNWELCOMEFINISHPAGE_BITMAP "dist/blank-wizard.bmp"
!define MUI_WELCOMEPAGE_TITLE "Установка GIF-Overlay"
!define MUI_WELCOMEPAGE_TEXT "Зацикленные GIF поверх окон, счётчик кликов и библиотека пресетов.$\r$\n$\r$\nУправление доступно через значок GIF-Overlay в системном трее."
!define MUI_FINISHPAGE_RUN "$INSTDIR\GIF-Overlay.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Запустить GIF-Overlay"
!define MUI_UNFINISH_PAGE_NOAUTOCLOSE

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "LICENSE.txt"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "Russian"

Section "Приложение" SEC_MAIN
  SectionIn RO
  SetOutPath "$INSTDIR"
  File "dist/GIF-Overlay.exe"
  Delete "$INSTDIR\NeonchikiGifOverlay.exe"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  Delete "$SMPROGRAMS\Neonchiki GIF Overlay\Neonchiki GIF Overlay.lnk"
  Delete "$SMPROGRAMS\Neonchiki GIF Overlay\Удалить приложение.lnk"
  RMDir "$SMPROGRAMS\Neonchiki GIF Overlay"
  CreateDirectory "$SMPROGRAMS\GIF-Overlay"
  CreateShortcut "$SMPROGRAMS\GIF-Overlay\GIF-Overlay.lnk" "$INSTDIR\GIF-Overlay.exe"
  CreateShortcut "$SMPROGRAMS\GIF-Overlay\Удалить приложение.lnk" "$INSTDIR\Uninstall.exe"
  WriteRegStr HKCU "Software\B1T-soft\Neonchiki GIF Overlay" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "${PRODUCT_KEY}" "DisplayName" "${PRODUCT_NAME}"
  WriteRegStr HKCU "${PRODUCT_KEY}" "DisplayVersion" "${PRODUCT_VERSION}"
  WriteRegStr HKCU "${PRODUCT_KEY}" "Publisher" "${PRODUCT_PUBLISHER}"
  WriteRegStr HKCU "${PRODUCT_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${PRODUCT_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKCU "${PRODUCT_KEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
  WriteRegDWORD HKCU "${PRODUCT_KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${PRODUCT_KEY}" "NoRepair" 1
SectionEnd

Section "Uninstall"
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "NeonchikiGifOverlay"
  Delete "$SMPROGRAMS\GIF-Overlay\GIF-Overlay.lnk"
  Delete "$SMPROGRAMS\GIF-Overlay\Удалить приложение.lnk"
  RMDir "$SMPROGRAMS\GIF-Overlay"
  Delete "$SMPROGRAMS\Neonchiki GIF Overlay\Neonchiki GIF Overlay.lnk"
  Delete "$SMPROGRAMS\Neonchiki GIF Overlay\Удалить приложение.lnk"
  RMDir "$SMPROGRAMS\Neonchiki GIF Overlay"
  Delete "$INSTDIR\GIF-Overlay.exe"
  Delete "$INSTDIR\NeonchikiGifOverlay.exe"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKCU "${PRODUCT_KEY}"
  DeleteRegKey HKCU "Software\B1T-soft\Neonchiki GIF Overlay"
  ; Preserve user GIFs, preferences, library token and click counts under %APPDATA%.
SectionEnd
