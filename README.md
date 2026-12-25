# Discord Phoenix P3R

[Русская версия](README.ru.md)

A mod for the desktop version of Discord Phoenix with a Persona 3 Reload color theme and automatic updates. It is a fork of [Discord Phoenix Patcher](https://github.com/Vendicated/DiscordPhoenixPatcher) by Vendicated, which does the hard part of getting Phoenix to run.

- **Persona 3 Reload theme.** Deep Dark Hour navy, menu blue and cyan accents. It replaces the Onyx theme. Light, Ash and Dark stay as they are.
- **Updates together with Discord.** Every start checks Discord's server for a new version, then downloads and patches it.
- **Falls back when an update breaks.** If a new version cannot be patched, the last working one starts instead.

## Install

1. Install [Node.js](https://nodejs.org/en/download) 24 or newer.
2. Clone this repository with Git, or choose **Code → Download ZIP** and extract it.

    ```sh
    git clone https://github.com/SevereClaw/DiscordPhoenixP3R.git
    ```

3. Start Discord with the file for your system:
    - Windows: `discord-p3r.cmd`
    - Linux and macOS: `./discord-p3r.sh`

The first start downloads about 250–370 MB. Always start Discord with this file, because the app does not update on its own.

A cloned copy also runs `git pull` on start to receive fixes for the mod itself. With the ZIP, download a new one when a Discord update stops working.

## Options

| Option             | Effect                                                          |
| ------------------ | --------------------------------------------------------------- |
| `--no-theme-pin`   | Use the theme from Discord's settings. P3R is named Onyx there. |
| `--no-mod-update`  | Do not run `git pull` for the mod.                              |
| `--update-only`    | Update without starting Discord.                                |
| `--directory PATH` | Keep the app somewhere else.                                    |

The login screen always uses Discord's own dark theme. Persona 3 Reload appears after you log in.

To change the colors, edit [`src/desktop/theme/persona3r.ts`](src/desktop/theme/persona3r.ts). The next start rebuilds the app with them.

## Other tools

The original commands still work: `node scripts/patchDesktop.ts` builds the app once (`--no-theme` skips the theme), and `node scripts/patchAndroid.ts` builds for Android, without the theme. See the [original README](https://github.com/Vendicated/DiscordPhoenixPatcher#readme) for details.

## Disclaimer

This is an unofficial fan project, not affiliated with Discord, ATLUS or SEGA. It contains no files from Discord or the game: the app is downloaded from Discord's server to your computer and patched there. Modified clients are against Discord's Terms of Service, so use it at your own risk. Please do not report bugs of the modified app to Discord.
