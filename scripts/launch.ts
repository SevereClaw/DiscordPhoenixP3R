import { execFile, spawn } from "node:child_process";
import { once } from "node:events";
import { existsSync } from "node:fs";
import { homedir } from "node:os";
import { join, resolve } from "node:path";
import { parseArgs, promisify } from "node:util";

import { getDesktopPackage, isArchitecture, isPlatform } from "../src/desktop/download.ts";
import { replacedTheme } from "../src/desktop/theme/persona3r.ts";
import { modRevision, updateApp } from "./lib/updater.ts";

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

/** A git checkout follows its own repository, so theme and compatibility fixes arrive on their own. */
async function updateMod() {
    if (!existsSync(join(repository, ".git"))) {
        return;
    }
    try {
        await promisify(execFile)("git", ["-C", repository, "pull", "--ff-only", "--quiet"], {
            timeout: 20_000,
            env: { ...process.env, GIT_TERMINAL_PROMPT: "0" }
        });
    } catch {
        console.log("Could not update the mod itself, continuing with the installed copy.");
    }
}

async function main() {
    const { values } = parseArgs({
        options: {
            directory: { type: "string", default: join(dataDirectory(), "DiscordPhoenixP3R") },
            "update-only": { type: "boolean", default: false },
            "no-mod-update": { type: "boolean", default: false },
            "no-theme-pin": { type: "boolean", default: false },
            help: { type: "boolean", short: "h" }
        }
    });
    if (values.help) {
        console.log(`Usage: node scripts/launch.ts [--directory PATH] [--update-only] [--no-mod-update] [--no-theme-pin]

Installs or updates the patched Discord Phoenix, then starts it.
If a new version cannot be patched, the last working version starts instead.
--update-only prints the app directory instead of starting Discord.
--no-mod-update skips "git pull" in a cloned copy of the mod.
--no-theme-pin uses the theme chosen in Discord's settings. Persona 3 Reload is named Onyx there.`);
        return;
    }

    const platform = ({ darwin: "osx", win32: "win", linux: "linux" } as Record<string, string>)[process.platform];
    const arch = process.arch;
    if (!platform || !isPlatform(platform) || !isArchitecture(arch)) {
        throw new Error(`Unsupported system: ${process.platform} ${process.arch}.`);
    }

    if (!values["no-mod-update"]) {
        await updateMod();
    }
    const app = await updateApp({
        root: resolve(values.directory),
        mod: await modRevision(["desktop", "native", "shared"].map(name => join(repository, "src", name))),
        async lookup() {
            const { filename } = await getDesktopPackage(platform, arch, AbortSignal.timeout(10_000));
            return filename.slice("discord-phoenix-".length, -`-${platform}-${arch}.zip`.length);
        },
        async build(destination) {
            const script = join(repository, "scripts", "patchDesktop.ts");
            const child = spawn(process.execPath, [script, "--output", destination], { stdio: "inherit" });
            const [code] = await once(child, "exit");
            if (code !== 0) {
                throw new Error("The patcher reported an error, see above.");
            }
        },
        log: console.log
    });
    if (values["update-only"]) {
        console.log(app);
        return;
    }

    const executable = executables[platform].map(path => join(app, path)).find(path => existsSync(path));
    if (!executable) {
        throw new Error(`No Discord executable in ${app}.`);
    }
    // Pinning applies the theme on this computer only. The theme synced with other devices stays as it is.
    const discord = spawn(executable, values["no-theme-pin"] ? [] : ["--theme", replacedTheme], {
        cwd: app,
        detached: true,
        stdio: "ignore"
    });
    await once(discord, "spawn");
    discord.unref();
}

main().catch(error => {
    console.error(error.message);
    process.exitCode = 1;
});
