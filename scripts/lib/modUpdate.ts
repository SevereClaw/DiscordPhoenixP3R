import { execFile } from "node:child_process";
import { existsSync } from "node:fs";
import { mkdir, readFile, rename, rm, writeFile } from "node:fs/promises";
import { dirname, join } from "node:path";
import { promisify } from "node:util";

export const releases = "https://github.com/SevereClaw/DiscordPhoenixP3R/releases";

export interface Release {
    version: string;
    /** SHA-256 of splash.exe. */
    splash?: string;
    /** A later release that does not run on this computer. */
    rejected?: string;
}

export interface Bundle {
    version: string;
    files: Record<string, string>;
}

function isNewer(version: string, installed: string) {
    const parts = version.split(".").map(Number);
    const current = installed.split(".").map(Number);
    const index = parts.findIndex((part, index) => part !== current[index]);
    return index >= 0 && parts[index] > current[index];
}

export async function readRelease(mod: string) {
    return JSON.parse(await readFile(join(mod, "release.json"), "utf8")) as Release;
}

/** Returns the version of the latest GitHub release if it is newer than the installed mod. */
export async function findRelease(mod: string, request: typeof fetch = fetch) {
    const { version: installed, rejected } = await readRelease(mod);

    // The redirect names the latest version without spending GitHub's API rate limit.
    const latest = await request(`${releases}/latest`, { redirect: "manual", signal: AbortSignal.timeout(5000) });
    const version = /\/tag\/v(\d+\.\d+\.\d+)$/.exec(latest.headers.get("location") ?? "")?.[1];
    return version && version !== rejected && isNewer(version, installed) ? version : undefined;
}

/** Loads the programs of a downloaded mod, which finds missing files and code that this Node.js cannot run. */
async function checkMod(mod: string) {
    for (const script of ["launch.ts", "patchDesktop.ts"]) {
        await promisify(execFile)(process.execPath, [join(mod, "scripts", script), "--help"], {
            timeout: 30_000,
            windowsHide: true
        });
    }
}

/** Replaces an installed mod with the latest GitHub release and keeps the old one as a backup. Returns the new version, if there is one. */
export async function updateFromRelease(mod: string, request: typeof fetch = fetch) {
    const version = await findRelease(mod, request);
    if (!version) {
        return;
    }

    const response = await request(`${releases}/download/v${version}/mod.json`, {
        signal: AbortSignal.timeout(30_000)
    });
    if (!response.ok) {
        throw new Error(`The mod download returned HTTP ${response.status}.`);
    }
    const bundle = (await response.json()) as Bundle;
    if (bundle.version !== version || !bundle.files["scripts/launch.ts"]) {
        throw new Error("The mod download is incomplete.");
    }

    const staging = `${mod}.new`;
    const backup = `${mod}.old`;
    await rm(staging, { recursive: true, force: true });
    for (const [path, content] of Object.entries(bundle.files)) {
        if (!/^[\w.-]+(\/[\w.-]+)*$/.test(path) || path.split("/").includes("..")) {
            throw new Error(`Invalid path in the mod download: ${path}`);
        }
        const destination = join(staging, path);
        await mkdir(dirname(destination), { recursive: true });
        await writeFile(destination, content);
    }

    try {
        await checkMod(staging);
    } catch (error) {
        // Only an exit code blames the release. A timeout or a virus scanner may not happen again.
        if (typeof (error as { code?: unknown }).code === "number") {
            const release: Release = { ...(await readRelease(mod)), rejected: version };
            await writeFile(join(mod, "release.json.tmp"), JSON.stringify(release));
            await rename(join(mod, "release.json.tmp"), join(mod, "release.json"));
        }
        await rm(staging, { recursive: true, force: true });
        throw new Error(`Version ${version} of the mod does not run on this computer.`, { cause: error });
    }

    await rm(backup, { recursive: true, force: true });
    await rename(mod, backup);
    try {
        await rename(staging, mod);
    } catch (error) {
        await rename(backup, mod);
        throw error;
    }
    return version;
}

export function isInstalled(mod: string) {
    return existsSync(join(mod, "release.json"));
}
