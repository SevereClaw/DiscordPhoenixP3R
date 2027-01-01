Unicode true
SetCompressor /SOLID lzma
RequestExecutionLevel user
Icon "icons/p3r.ico"
!include "LogicLib.nsh"
!include "WinMessages.nsh"
!define LAUNCH '"$INSTDIR\runtime\node.exe" "$INSTDIR\mod\scripts\launch.ts" --directory "$INSTDIR"'
!define PBS_MARQUEE 0x08

; Ends the animation player, which keeps its file in use for as long as Discord runs.
!macro ClosePlayer
    ${For} $0 1 20
        FindWindow $1 "DiscordP3RSplash"
        ${If} $1 = 0
            FindWindow $1 "DiscordP3ROffer"
        ${EndIf}
        ${If} $1 = 0
            FindWindow $1 "DiscordP3RMenu"
        ${EndIf}
        ${If} $1 = 0
            ${Break}
        ${EndIf}
        SendMessage $1 ${WM_CLOSE} 0 0 /TIMEOUT=500
        Sleep 100
    ${Next}
!macroend

; Ends an update that runs in the background, which would keep files in use.
!macro StopUpdate
    ${If} ${FileExists} "$INSTDIR\update.lock"
        FileOpen $1 "$INSTDIR\update.lock" r
        FileRead $1 $0
        FileClose $1
        nsExec::Exec 'taskkill /F /T /FI "PID eq $0" /FI "IMAGENAME eq node.exe"'
        Pop $0
        Delete "$INSTDIR\update.lock"
    ${EndIf}
!macroend

; Runs the launcher with its output in the details list and leaves the exit code in $0.
!macro RunLauncher options
    StrCpy $1 0
    ${IfNot} ${Silent}
        FindWindow $1 "#32770" "" $HWNDPARENT
        GetDlgItem $1 $1 1004
    ${EndIf}
    System::Call "user32::GetWindowLong(p r1, i -16) i .r2"
    IntOp $3 $2 | ${PBS_MARQUEE}
    System::Call "user32::SetWindowLong(p r1, i -16, i r3)"
    SendMessage $1 ${PBM_SETMARQUEE} 1 40
    nsExec::ExecToLog /OEM '${LAUNCH} ${options}'
    Pop $0
    SendMessage $1 ${PBM_SETMARQUEE} 0 0
    System::Call "user32::SetWindowLong(p r1, i -16, i r2)"
!macroend
