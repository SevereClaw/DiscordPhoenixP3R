import { execFile, spawn } from "node:child_process";
import { once } from "node:events";
import { existsSync } from "node:fs";
import { homedir } from "node:os";
import { join, resolve } from "node:path";
import { parseArgs, promisify } from "node:util";

import { getDesktopPackage, isArchitecture, isPlatform } from "../src/desktop/download.ts";
import { isPalette, palettes, replacedTheme } from "../src/desktop/theme/palettes.ts";
import { writeLog } from "./lib/log.ts";
import { findRelease, isInstalled, updateFromRelease } from "./lib/modUpdate.ts";
import { applyPalette } from "./lib/palette.ts";
import { plainText } from "./lib/progress.ts";
import { writeReport } from "./lib/report.ts";
import { readDisabled, readPalette } from "./lib/settings.ts";
import { downloadSplash, playSplash } from "./lib/splash.ts";
import { startProgram } from "./lib/startProgram.ts";
import { describeError, DownloadError, modRevision, startApp, switchBuild, updateApp } from "./lib/updater.ts";
import type { PatcherMessage } from "./patchDesktop.ts";

const updateRequired = 10;
const crashDelay = 10_000;
let endSplash: (() => void) | undefined;
let logFile: string | undefined;
const repository = resolve(import.meta.dirname, "..");
const executables = {
    linux: ["bin/DiscordDevelopment", "bin/discord-phoenix"],
    osx: ["Discord Development.app/Contents/MacOS/Discord Development", "Discord Phoenix.app/Contents/MacOS/Discord"],
    win: ["DiscordDevelopment.exe", "Discord.exe"]
};

function log(message: string) {
    console.log(plainText(message));
    if (logFile) {
        writeLog(logFile, message);
    }
}

function dataDirectory() {
    if (process.platform === "win32") {
        return process.env.LOCALAPPDATA ?? join(homedir(), "AppData", "Local");
    }
    if (process.platform === "darwin") {
        return join(homedir(), "Library", "Application Support");
    }
    return process.env.XDG_DATA_HOME || join(homedir(), ".local", "share");
}

/** Installed copies follow GitHub releases and git checkouts follow their branch. Returns a newly installed release. */
async function updateMod() {
    try {
        if (isInstalled(repository)) {
            const version = await updateFromRelease(repository);
            if (version) {
                log(`Updated the mod to ${version}.`);
            }
            await downloadSplash(repository);
            return version;
        }
        if (!existsSync(join(repository, ".git"))) {
            return;
        }
        await promisify(execFile)("git", ["-C", repository, "pull", "--ff-only", "--quiet"], {
            timeout: 20_000,
            env: { ...process.env, GIT_TERMINAL_PROMPT: "0" }
        });
    } catch (error) {
        log(`Could not update the mod itself, continuing with the installed copy. ${describeError(error)}`);
    }
}

async function main() {
    const { values } = parseArgs({
        options: {
            directory: { type: "string", default: join(dataDirectory(), "DiscordPhoenixP3R") },
            "update-only": { type: "boolean", default: false },
            quick: { type: "boolean", default: false },
            "no-mod-update": { type: "boolean", default: false },
            "no-theme-pin": { type: "boolean", default: false },
            palette: { type: "string" },
            "no-splash": { type: "boolean", default: false },
            "no-transitions": { type: "boolean", default: false },
            "no-update-notice": { type: "boolean", default: false },
            "windows-notifications": { type: "boolean", default: false },
            "check-update": { type: "boolean", default: false },
            "switch-build": { type: "boolean", default: false },
            report: { type: "boolean", default: false },
            help: { type: "boolean", short: "h" }
        }
    });
    if (values.help) {
        console.log(`Usage: node scripts/launch.ts [--directory PATH] [--update-only] [--quick] [--no-mod-update] [--no-theme-pin] [--palette ${Object.keys(palettes).join("|")}] [--no-splash] [--no-transitions] [--no-update-notice] [--windows-notifications]

Installs or updates the patched Discord Phoenix, then starts it.
If a new version cannot be patched or crashes at once, the last working version starts instead.
--update-only prints the app directory instead of starting Discord.
--quick exits with code ${updateRequired} instead of installing an update.
--no-mod-update does not update the mod itself.
--no-theme-pin uses the theme chosen in Discord's settings. The theme of the mod is named Onyx there.
--palette chooses the colors instead of the menu: p3r, p4g or p5r.
--no-splash skips the opening animation of the installed Windows version.
--no-transitions skips the animation between pages of the installed Windows version.
--no-update-notice does not offer mod updates while Discord runs.
--windows-notifications keeps the notifications of Windows instead of the cards of the mod.
--check-update offers a mod update if there is one, and then exits with code ${updateRequired}.
--switch-build goes back to the other installed version of Discord, and forth again.
--report writes a report for a bug report to report.txt in the app directory.`);
        return;
    }

    const platform = ({ darwin: "osx", win32: "win", linux: "linux" } as Record<string, string>)[process.platform];
    const arch = process.arch;
    if (!platform || !isPlatform(platform) || !isArchitecture(arch)) {
        throw new Error(`Unsupported system: ${process.platform} ${process.arch}.`);
    }

    if (values.palette !== undefined && !isPalette(values.palette)) {
        throw new Error(`Choose --palette ${Object.keys(palettes).join("|")}.`);
    }
    const chosenPalette = values.palette;

    const root = resolve(values.directory);
    logFile = join(root, "launcher.log");
    if (values.report) {
        console.log(await writeReport(root, repository));
        return;
    }
    if (values["switch-build"]) {
        const version = await switchBuild(root);
        if (!version) {
            throw new Error("There is no other build of Discord.");
        }
        log(`Switched to Discord ${version}.`);
        return;
    }
    const disabled = await readDisabled(root);
    const palette = chosenPalette ?? (await readPalette(root));
    const options: string[] = (
        [
            "no-theme-pin",
            "no-mod-update",
            "no-splash",
            "no-transitions",
            "no-update-notice",
            "windows-notifications"
        ] as const
    )
        .filter(name => values[name])
        .map(name => `--${name}`);
    if (chosenPalette) {
        options.push("--palette", chosenPalette);
    }
    const splash = (...extra: string[]) => playSplash(repository, join(root, "builds"), [...extra, ...options]);
    if (values["check-update"]) {
        const version = await findRelease(repository);
        if (version) {
            await splash("--offer", version);
            process.exitCode = updateRequired;
        }
        return;
    }
    // A quick start plays the animation at once. Otherwise an update window is open, so it waits for Discord.
    endSplash = values.quick && !values["update-only"] ? await splash() : undefined;
    const updated = values["no-mod-update"] ? undefined : await updateMod();
    const app = await updateApp({
        root,
        mod: await modRevision(["desktop", "native", "shared"].map(name => join(repository, "src", name))),
        async lookup() {
            const { filename } = await getDesktopPackage(platform, arch, AbortSignal.timeout(10_000));
            return filename.slice("discord-phoenix-".length, -`-${platform}-${arch}.zip`.length);
        },
        async build(destination) {
            const script = join(repository, "scripts", "patchDesktop.ts");
            const child = spawn(process.execPath, [script, "--output", destination], {
                stdio: ["ignore", "ignore", "inherit", "ipc"]
            });
            const result: PatcherMessage = {};
            child.on("message", (message: PatcherMessage) => {
                Object.assign(result, message);
                if (message.log) {
                    writeLog(join(root, "launcher.log"), message.log);
                }
            });
            // All messages have arrived once the channel is closed.
            const [[code]] = await Promise.all([once(child, "exit"), once(child, "disconnect")]);
            if (result.downloadFailed) {
                throw new DownloadError("The download failed, see above.");
            }
            if (code !== 0) {
                throw new Error("The patcher reported an error, see above.");
            }
            return { unthemed: result.unthemed };
        },
        log,
        checkOnly: values.quick
    });
    if (!app) {
        endSplash?.();
        process.exitCode = updateRequired;
        return;
    }
    if (values["update-only"]) {
        console.log(app);
        return;
    }

    endSplash ??= await splash();
    await startApp({
        root,
        app,
        async start(directory, watch) {
            const executable = executables[platform].map(path => join(directory, path)).find(path => existsSync(path));
            if (!executable) {
                throw new Error(`No Discord executable in ${directory}.`);
            }
            try {
                if (!(await applyPalette(directory, palette)) && palette !== "p3r") {
                    log("This build of Discord cannot change its palette.");
                }
            } catch (error) {
                // The files are in use while Discord is already open.
                log(`Could not change the palette. ${describeError(error)}`);
            }
            // Pinning applies the theme on this computer only. The theme synced with other devices stays as it is.
            const theme = values["no-theme-pin"] || disabled.has("theme") ? [] : ["--theme", replacedTheme];
            return startProgram(executable, theme, directory, watch ? crashDelay : 0);
        },
        async warnUnthemed() {
            log("This version of Discord changed its theme format, so it starts without the theme of the mod.");
            await playSplash(repository, join(root, "builds"), ["--unthemed"]);
        },
        log
    });
    if (updated) {
        // The running player still belongs to the previous version.
        await splash("--replace");
    }
}

main().catch(error => {
    endSplash?.();
    console.error(describeError(error));
    if (logFile) {
        writeLog(logFile, describeError(error));
    }
    process.exitCode = 1;
});
