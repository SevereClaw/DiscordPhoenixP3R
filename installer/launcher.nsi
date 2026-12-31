; "Discord P3R.exe": starts Discord at once, or shows a window while an update is installed.
!include "common.nsh"
!include "FileFunc.nsh"
Name "Discord P3R"
OutFile "${OUTPUT}\Discord P3R.exe"
Caption "Discord P3R"
BrandingText " "
AutoCloseWindow true
ShowInstDetails show
InstallColors /windows
Page instfiles

LoadLanguageFile "${NSISDIR}\Contrib\Language files\English.nlf"
LoadLanguageFile "${NSISDIR}\Contrib\Language files\Russian.nlf"
LangString Updating ${LANG_ENGLISH} "Updating Discord. It starts when this is done."
LangString Updating ${LANG_RUSSIAN} "Обновляю Discord. Потом он запустится сам."
LangString Failed ${LANG_ENGLISH} "Discord could not be started. The reason is in the list. Check your internet connection and try again."
LangString Failed ${LANG_RUSSIAN} "Не удалось запустить Discord. Причина указана в списке. Проверьте интернет и попробуйте ещё раз."

Function .onInit
    StrCpy $INSTDIR $EXEDIR
    SetOutPath $INSTDIR
    ${GetParameters} $9
    nsExec::Exec '${LAUNCH} --quick $9'
    Pop $0
    ${If} $0 == 0
        SetErrorLevel 0
        Quit
    ${EndIf}
    ; 10 means that an update has to be installed.
    ${If} $0 != 10
    ${AndIf} ${FileExists} "$INSTDIR\mod.old\scripts\launch.ts"
        ; Brings back the previous mod if the installed one is damaged.
        nsExec::Exec '${LAUNCH} --help'
        Pop $0
        ${If} $0 != 0
            RMDir /r "$INSTDIR\mod"
            Rename "$INSTDIR\mod.old" "$INSTDIR\mod"
        ${EndIf}
    ${EndIf}
FunctionEnd

Section
    DetailPrint "$(Updating)"
    !insertmacro RunLauncher "--no-mod-update $9"
    ${If} $0 != 0
        SetAutoClose false
        DetailPrint "$(Failed)"
        SetErrorLevel 1
        Abort
    ${EndIf}
SectionEnd
