Unicode true
SetCompressor /SOLID lzma
RequestExecutionLevel user
Icon "icon.ico"
!include "LogicLib.nsh"
!include "WinMessages.nsh"
!define LAUNCH '"$INSTDIR\runtime\node.exe" "$INSTDIR\mod\scripts\launch.ts" --directory "$INSTDIR"'
!define PBS_MARQUEE 0x08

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
