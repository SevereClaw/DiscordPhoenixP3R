!include "common.nsh"
!include "MUI2.nsh"
!include "FileFunc.nsh"
!define FOLDER "DiscordPhoenixP3R"
!define NOTIFICATIONS_KEY "Software\Microsoft\Windows\CurrentVersion\Notifications\Settings\com.discord.libdiscord"
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\${FOLDER}"

Name "Discord P3R"
OutFile "${OUTPUT}\DiscordPhoenixP3R-Setup.exe"
InstallDir "$LOCALAPPDATA\${FOLDER}"
InstallDirRegKey HKCU "${UNINSTALL_KEY}" "InstallLocation"
BrandingText "Discord Phoenix P3R ${VERSION}"
ShowInstDetails show
VIProductVersion "${VERSION}.0"
VIAddVersionKey /LANG=0 "ProductName" "Discord Phoenix P3R"
VIAddVersionKey /LANG=0 "FileDescription" "Discord Phoenix P3R Setup (unofficial)"
VIAddVersionKey /LANG=0 "FileVersion" "${VERSION}"
VIAddVersionKey /LANG=0 "LegalCopyright" "ISC"

!define MUI_ICON "icons/p3r.ico"
!define MUI_UNICON "icons/p3r.ico"
!define MUI_WELCOMEFINISHPAGE_BITMAP "sidebar.bmp"
!define MUI_WELCOMEPAGE_TEXT "$(Welcome)"
!define MUI_FINISHPAGE_NOAUTOCLOSE
!define MUI_FINISHPAGE_RUN "$INSTDIR\Discord P3R.exe"
!insertmacro MUI_PAGE_WELCOME
!define MUI_PAGE_CUSTOMFUNCTION_LEAVE UseOwnFolder
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Russian"

LangString Welcome ${LANG_ENGLISH} "This installs Discord Phoenix with themes in the style of Persona. Discord itself (about 250 MB) is downloaded from Discord's server during setup.$\r$\n$\r$\nThis is an unofficial fan project, not affiliated with Discord, ATLUS or SEGA. Modified clients are against Discord's Terms of Service, so use it at your own risk."
LangString Welcome ${LANG_RUSSIAN} "Программа установит Discord Phoenix с темами в стиле Persona. Сам Discord (около 250 МБ) скачается с сервера Discord во время установки.$\r$\n$\r$\nЭто неофициальный фанатский проект, не связанный с Discord, ATLUS и SEGA. Изменённые клиенты нарушают условия использования Discord, поэтому вы используете мод на свой риск."
LangString Downloading ${LANG_ENGLISH} "Downloading and patching Discord. This can take a few minutes."
LangString Downloading ${LANG_RUSSIAN} "Скачиваю и настраиваю Discord. Это может занять несколько минут."
LangString DownloadFailed ${LANG_ENGLISH} "The mod is installed, but Discord could not be downloaded yet. The reason is in the list. Setup will try again when you start Discord P3R."
LangString DownloadFailed ${LANG_RUSSIAN} "Мод установлен, но скачать Discord пока не удалось. Причина указана в списке. Загрузка повторится при запуске Discord P3R."
LangString Running ${LANG_ENGLISH} "Discord P3R is still running. Quit it (also from the tray) and try again."
LangString Running ${LANG_RUSSIAN} "Discord P3R ещё работает. Закройте его (в том числе в трее) и попробуйте снова."

; The uninstaller removes folders, so the mod never shares a folder with other files.
Function UseOwnFolder
    ${GetFileName} "$INSTDIR" $0
    ${If} $0 != "${FOLDER}"
        StrCpy $INSTDIR "$INSTDIR\${FOLDER}"
    ${EndIf}
FunctionEnd

Section
    Call UseOwnFolder
    ; Unpacked Discord plus the downloaded archive.
    AddSize 900000
    SetOutPath "$INSTDIR"
    !insertmacro StopUpdate
    !insertmacro ClosePlayer
    RMDir /r "$INSTDIR\mod"
    RMDir /r "$INSTDIR\mod.old"
    RMDir /r "$INSTDIR\runtime"
    File /r "${OUTPUT}\mod"
    File /r "${OUTPUT}\runtime"
    File "${OUTPUT}\Discord P3R.exe"
    WriteUninstaller "$INSTDIR\Uninstall.exe"

    CreateShortcut "$SMPROGRAMS\Discord P3R.lnk" "$INSTDIR\Discord P3R.exe"
    CreateShortcut "$DESKTOP\Discord P3R.lnk" "$INSTDIR\Discord P3R.exe"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "Discord Phoenix P3R"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\Discord P3R.exe"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "Publisher" "SevereClaw"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
    WriteRegStr HKCU "${UNINSTALL_KEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoModify" 1
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoRepair" 1

    DetailPrint "$(Downloading)"
    !insertmacro RunLauncher "--update-only"
    ${If} $0 != 0
        DetailPrint "$(DownloadFailed)"
        MessageBox MB_ICONEXCLAMATION "$(DownloadFailed)" /SD IDOK
    ${EndIf}
SectionEnd

Section "Uninstall"
    !insertmacro StopUpdate
    ; Windows refuses to rename a folder with a running program.
    ${If} ${FileExists} "$INSTDIR\builds\*.*"
        ClearErrors
        RMDir /r "$INSTDIR\builds.old"
        Rename "$INSTDIR\builds" "$INSTDIR\builds.old"
        ${If} ${Errors}
            MessageBox MB_ICONEXCLAMATION "$(Running)" /SD IDOK
            Abort
        ${EndIf}
    ${EndIf}
    !insertmacro ClosePlayer
    RMDir /r "$INSTDIR\builds.old"
    RMDir /r "$INSTDIR\mod"
    RMDir /r "$INSTDIR\mod.new"
    RMDir /r "$INSTDIR\mod.old"
    RMDir /r "$INSTDIR\runtime"
    Delete "$INSTDIR\state.json"
    Delete "$INSTDIR\settings.ini"
    Delete "$INSTDIR\launcher.log"
    Delete "$INSTDIR\update.lock"
    Delete "$INSTDIR\report.txt"
    Delete "$INSTDIR\Discord P3R.exe"
    Delete "$INSTDIR\Discord P3R.ico"
    Delete "$INSTDIR\Uninstall.exe"
    RMDir "$INSTDIR"
    Delete "$SMPROGRAMS\Discord P3R.lnk"
    Delete "$DESKTOP\Discord P3R.lnk"
    DeleteRegKey HKCU "${UNINSTALL_KEY}"
    ; The player gives Windows its pop-ups back when it ends. This is for one that was killed.
    ClearErrors
    ReadRegDWORD $0 HKCU "Software\${FOLDER}" "ShowBanner"
    ${IfNot} ${Errors}
        ${If} $0 = 2
            DeleteRegValue HKCU "${NOTIFICATIONS_KEY}" "ShowBanner"
        ${Else}
            WriteRegDWORD HKCU "${NOTIFICATIONS_KEY}" "ShowBanner" $0
        ${EndIf}
    ${EndIf}
    DeleteRegKey HKCU "Software\${FOLDER}"
SectionEnd
