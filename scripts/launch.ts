import { execFile, spawn } from "node:child_process";
import { once } from "node:events";
import { existsSync } from "node:fs";
import { homedir } from "node:os";
import { join, resolve } from "node:path";
import { parseArgs, promisify } from "node:util";

import { getDesktopPackage, isArchitecture, isPlatform } from "../src/desktop/download.ts";
import { replacedTheme } from "../src/desktop/theme/persona3r.ts";
import { findRelease, isInstalled, updateFromRelease } from "./lib/modUpdate.ts";
import { plainText } from "./lib/progress.ts";
import { downloadSplash, playSplash } from "./lib/splash.ts";
import { describeError, modRevision, updateApp } from "./lib/updater.ts";

const updateRequired = 10;
let endSplash: (() => void) | undefined;
const repository = resolve(import.meta.dirname, "..");
const executables = {
    linux: ["bin/DiscordDevelopment", "bin/discord-phoenix"],
    osx: ["Discord Development.app/Contents/MacOS/Discord Development", "Discord Phoenix.app/Contents/MacOS/Discord"],
    win: ["DiscordDevelopment.exe", "Discord.exe"]
};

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
                console.log(`Updated the mod to ${version}.`);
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
        console.log(`Could not update the mod itself, continuing with the installed copy. ${describeError(error)}`);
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
            "no-splash": { type: "boolean", default: false },
            "no-transitions": { type: "boolean", default: false },
            "no-update-notice": { type: "boolean", default: false },
            "windows-notifications": { type: "boolean", default: false },
            "check-update": { type: "boolean", default: false },
            help: { type: "boolean", short: "h" }
        }
    });
    if (values.help) {
        console.log(`Usage: node scripts/launch.ts [--directory PATH] [--update-only] [--quick] [--no-mod-update] [--no-theme-pin] [--no-splash] [--no-transitions] [--no-update-notice] [--windows-notifications]

Installs or updates the patched Discord Phoenix, then starts it.
If a new version cannot be patched, the last working version starts instead.
--update-only prints the app directory instead of starting Discord.
--quick exits with code ${updateRequired} instead of installing an update.
--no-mod-update does not update the mod itself.
--no-theme-pin uses the theme chosen in Discord's settings. Persona 3 Reload is named Onyx there.
--no-splash skips the opening animation of the installed Windows version.
--no-transitions skips the animation between pages of the installed Windows version.
--no-update-notice does not offer mod updates while Discord runs.
--windows-notifications keeps the notifications of Windows instead of the cards of the mod.
--check-update offers a mod update if there is one, and then exits with code ${updateRequired}.`);
        return;
    }

    const platform = ({ darwin: "osx", win32: "win", linux: "linux" } as Record<string, string>)[process.platform];
    const arch = process.arch;
    if (!platform || !isPlatform(platform) || !isArchitecture(arch)) {
        throw new Error(`Unsupported system: ${process.platform} ${process.arch}.`);
    }

    const root = resolve(values.directory);
    const options = (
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
                stdio: ["ignore", "ignore", "inherit"]
            });
            const [code] = await once(child, "exit");
            if (code !== 0) {
                throw new Error("The patcher reported an error, see above.");
            }
        },
        log: message => console.log(plainText(message)),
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

    const executable = executables[platform].map(path => join(app, path)).find(path => existsSync(path));
    if (!executable) {
        throw new Error(`No Discord executable in ${app}.`);
    }
    endSplash ??= await splash();
    // Pinning applies the theme on this computer only. The theme synced with other devices stays as it is.
    const discord = spawn(executable, values["no-theme-pin"] ? [] : ["--theme", replacedTheme], {
        cwd: app,
        detached: true,
        stdio: "ignore"
    });
    await once(discord, "spawn");
    discord.unref();
    if (updated) {
        // The running player still belongs to the previous version.
        await splash("--replace");
    }
}

main().catch(error => {
    endSplash?.();
    console.error(describeError(error));
    process.exitCode = 1;
});
