# Discord Phoenix P3R

[Русская версия](README.ru.md)

A mod for the desktop version of Discord Phoenix with color themes in the style of Persona and automatic updates. It is a fork of [Discord Phoenix Patcher](https://github.com/Vendicated/DiscordPhoenixPatcher) by Vendicated, which does the hard part of getting Phoenix to run.

![The opening animation: a slash opens into a blue panel where a moon clock strikes midnight](docs/splash.gif)

![The transition between pages: a star, glass shards, the hand of a clock and other shapes open the new page](docs/transition.gif)

- **Persona 3 Reload theme.** Deep Dark Hour navy, menu blue and cyan accents. It replaces the Onyx theme. Light, Ash and Dark stay as they are.
- **Three palettes.** Blue P3R, golden P4G and red P5R. They color Discord, the animations, the cards and the menu. Choose one in the menu or with `--palette`, then press **Restart** on the card that appears. Closing the window of Discord is not enough, because it keeps running in the tray. Nothing is downloaded again.
- **Opening animation (Windows).** It plays while Discord loads and closes when the Discord window appears. Click it to skip it.
- **Transitions between pages (Windows).** Another channel, server or tab opens in a new way each time: a slanted band, a moon, the hand of a clock, a star, strips, a slash, glass shards or comic dots. All eight play in random order before one comes again.
- **Updates in the background.** Discord starts at once. Meanwhile the mod looks for new versions of Discord and of itself, downloads them and gets them ready for the next start. From one version of Discord to the next it downloads only the changes, about 30–55 MB instead of 250–370 MB. An update of the mod alone does not download Discord again.
- **Builds do not expire.** Discord stops its test builds after 14 days and shows a warning a week before. The mod turns this off.
- **Notifications in the style of the game (Windows).** Messages and calls appear as slanted cards. A click opens the chat, as usual. They replace the pop-ups of Windows and stay in its notification center.
- **A menu for the mod (Windows).** Switch the animations, cards, theme, palette and language, download Discord again, go back to its previous build, or write a bug report. Open it with the icon in the tray or with Ctrl+Alt+P in Discord.
- **Bright buttons.** The main buttons of the theme look like the menus of the games.
- **Offers a restart (Windows).** When an update is ready, a card appears. **Restart** opens the new version. **Later** leaves it for the next start.
- **Redrawn icons in Discord.** The buttons of a call, the channels, the menus and about 700 other icons get sharp edges and the lean of the cards.
- **Its own icon (Windows).** A moon clock in the color of the palette stands for Discord in the Start menu, the taskbar and the tray. The icon with three lines next to it opens the menu of the mod.
- **Falls back when an update breaks.** If a new version cannot be patched or crashes at once, the last working one starts instead. An update of the mod is installed only if it runs.

## Install on Windows

Download `DiscordPhoenixP3R-Setup.exe` from the [latest release](https://github.com/SevereClaw/DiscordPhoenixP3R/releases/latest) and run it. It needs no administrator rights and no other programs.

The installer is not signed, so Windows may show "Windows protected your PC". Choose **More info → Run anyway**.

Start Discord with the **Discord P3R** shortcut. It opens at once, and updates are installed in the background. Remove the mod in Windows Settings, under installed apps.

## Install on Linux and macOS

1. Install [Node.js](https://nodejs.org/en/download) 24 or newer.
2. Clone the repository:

    ```sh
    git clone https://github.com/SevereClaw/DiscordPhoenixP3R.git
    ```

3. Start Discord with `./discord-p3r.sh`. This also works on Windows with `discord-p3r.cmd`.

The first start downloads about 250–370 MB. Always start Discord with this file, because the app does not update on its own. Updates are installed in the background and start the next time. The script also runs `git pull` to receive fixes for the mod itself.

## Options

| Option                     | Effect                                                                  |
| -------------------------- | ----------------------------------------------------------------------- |
| `--no-theme-pin`           | Use the theme from Discord's settings. P3R is named Onyx there.         |
| `--palette p4g`            | Use the palette `p3r`, `p4g` or `p5r` instead of the one from the menu. |
| `--no-mod-update`          | Do not update the mod itself.                                           |
| `--no-splash`              | Skip the opening animation.                                             |
| `--no-transitions`         | Skip the animation between pages.                                       |
| `--no-update-notice`       | Do not offer a restart when an update is ready.                         |
| `--windows-notifications`  | Keep the notification pop-ups of Windows.                               |
| `--update-only --download` | Download all of Discord again, without starting it.                     |
| `--update-only`            | Update now, without starting Discord.                                   |
| `--switch-build`           | Go back to the other installed build of Discord.                        |
| `--report`                 | Write a report for a bug report to `report.txt`.                        |
| `--directory PATH`         | Keep the app somewhere else.                                            |

On Windows, the menu has most of these settings. You can also add options to the target in the properties of the **Discord P3R** shortcut, for example `"…\Discord P3R.exe" --no-splash`. This needs an installation with the installer of version 1.1.0 or newer. Both animations are also off when "Animation effects" are off in Windows settings.

The login screen always uses Discord's own dark theme. The theme of the mod appears after you log in.

To change the colors, edit [`src/desktop/theme/palettes.ts`](src/desktop/theme/palettes.ts). The next start rebuilds the app with them.

## Other tools

The original commands still work: `node scripts/patchDesktop.ts` builds the app once (`--no-theme` skips the theme), and `node scripts/patchAndroid.ts` builds for Android, without the theme. See the [original README](https://github.com/Vendicated/DiscordPhoenixPatcher#readme) for details.

## Releasing

Raise `version` in `package.json`, then open **Actions → Release** on GitHub and choose **Run workflow**. This builds the installer and publishes the release, and installed copies update on their next start. To build the installer yourself, run `installer/build.sh` on Linux with `nsis`, `g++-mingw-w64-x86-64-win32`, `curl` and `unzip`.

## Disclaimer

This is an unofficial fan project, not affiliated with Discord, ATLUS or SEGA. It contains no files from Discord or the game: the app is downloaded from Discord's server to your computer and patched there. Modified clients are against Discord's Terms of Service, so use it at your own risk. Please do not report bugs of the modified app to Discord.
