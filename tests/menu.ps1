# Opens the menu like a click in the tray, presses keys in it, and checks what they did. Runs in an installed copy.
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class Window {
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindowW(string type, IntPtr title);
    [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr window, uint message, IntPtr wide, IntPtr low);
}
"@

function Wait-Until($what, $condition) {
    for ($try = 0; $try -lt 100; $try++) {
        if (& $condition) { "OK: $what"; return }
        Start-Sleep -Milliseconds 100
    }
    throw "Failed: $what"
}
function Find($type) { [Window]::FindWindowW($type, [IntPtr]::Zero) }
function Press($key) {
    [Window]::PostMessageW((Find "DiscordP3RMenu"), 0x100, $key, 0) | Out-Null
    Start-Sleep -Milliseconds 200
}
function Close-Window($type) { [Window]::PostMessageW((Find $type), 0x10, 0, 0) | Out-Null }
$enter = 0x0d; $down = 0x28; $left = 0x25; $escape = 0x1b; $click = 0x202; $tray = 0x8001

New-Item builds\1.0-a, builds\2.0-b -ItemType Directory -Force | Out-Null
'{ "current": { "version": "2.0", "mod": "b", "directory": "2.0-b" }, "previous": { "version": "1.0", "mod": "a", "directory": "1.0-a" } }' |
    Set-Content state.json
# Windows chooses the name when the user pins the window of Discord.
$pinned = "$env:APPDATA\Microsoft\Internet Explorer\Quick Launch\User Pinned\TaskBar"
New-Item $pinned -ItemType Directory -Force | Out-Null
$shell = New-Object -ComObject WScript.Shell
$link = $shell.CreateShortcut("$pinned\Discord Development.lnk")
$link.TargetPath = "$pwd\builds\2.0-b\DiscordDevelopment.exe"
$link.Save()
$other = $shell.CreateShortcut("$pinned\Other.lnk")
$other.TargetPath = "$env:WINDIR\notepad.exe"
$other.Save()
$player = Start-Process (Get-Item runtime\splash-*.exe) "`"$pwd\builds`" --no-splash" -PassThru
Wait-Until "the player runs" { (Find "DiscordP3RSplash") -ne 0 }
Wait-Until "a pinned Discord gets the icon of the palette" { $shell.CreateShortcut("$pinned\Discord Development.lnk").IconLocation -match "icon-p3r\.ico" }
if ($shell.CreateShortcut("$pinned\Other.lnk").IconLocation -match "icon-p3r") { throw "Failed: other shortcuts keep their icon" }
[Window]::PostMessageW((Find "DiscordP3RSplash"), $tray, 0, $click) | Out-Null
Wait-Until "a click in the tray opens the menu" { (Find "DiscordP3RMenu") -ne 0 }
Start-Sleep 1

$screen = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
$picture = New-Object System.Drawing.Bitmap $screen.Width, $screen.Height
[System.Drawing.Graphics]::FromImage($picture).CopyFromScreen(0, 0, 0, 0, $picture.Size)
$picture.Save("$pwd\screen.png")

Press $down
Press $enter
Wait-Until "Enter turns the transitions off" { (Test-Path settings.ini) -and (Get-Content settings.ini -Raw) -match "transitions=0" }
Press $enter
Wait-Until "Enter turns them on again" { (Get-Content settings.ini -Raw) -match "transitions=1" }
1..4 | ForEach-Object { Press $down }
Press $enter
Wait-Until "Enter chooses the next palette" { (Get-Content settings.ini -Raw) -match "palette=p4g" }
Press $left
Press $left
Wait-Until "Left goes back around" { (Get-Content settings.ini -Raw) -match "palette=p5r" }
Press $down
Press $enter
Wait-Until "Enter changes the language" { (Get-Content settings.ini -Raw) -match "language=ru" }
Press $left
Wait-Until "Left changes it back" { (Get-Content settings.ini -Raw) -match "language=en" }
1..4 | ForEach-Object { Press $down }
Press $enter
Wait-Until "the menu writes a report" { (Test-Path report.txt) -and (Get-Content report.txt -Raw) -match '"2.0-b"' }
Press $down
Press $enter
Start-Sleep 1
if ((Find "DiscordP3RMenu") -eq 0) { throw "Failed: a restart needs a second press" }
Press $escape
Wait-Until "Escape closes the menu" { (Find "DiscordP3RMenu") -eq 0 }

# Any program in the directory of a build counts as Discord.
Copy-Item runtime\node.exe builds\2.0-b\DiscordDevelopment.exe
$discord = Start-Process builds\2.0-b\DiscordDevelopment.exe '-e "setTimeout(() => {}, 60000)"' -PassThru -WindowStyle Hidden
[Window]::PostMessageW((Find "DiscordP3RSplash"), $tray, 0, $click) | Out-Null
Wait-Until "the menu opens again" { (Find "DiscordP3RMenu") -ne 0 }
Start-Sleep 1
1..5 | ForEach-Object { Press $down }
Press $enter
Press $escape
Wait-Until "a new palette offers a restart" { (Find "DiscordP3ROffer") -ne 0 }
Start-Sleep 1
if ($discord.HasExited) { throw "Failed: Discord runs until the answer" }
Stop-Process $discord
Wait-Until "the offer ends with Discord" { (Find "DiscordP3ROffer") -eq 0 }
if ($player.HasExited) { throw "Failed: the player still runs" }

runtime\node.exe mod\scripts\launch.ts --directory $pwd --switch-build
if ((Get-Content state.json -Raw | ConvertFrom-Json).current.version -ne "1.0") { throw "Failed: the build was not switched" }
Close-Window "DiscordP3RSplash"
Wait-Until "the player ends" { $player.HasExited }
