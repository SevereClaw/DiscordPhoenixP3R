import { execFile, spawn } from "node:child_process";
import { createHash } from "node:crypto";
import { existsSync } from "node:fs";
import { mkdir, readFile, rename, writeFile } from "node:fs/promises";
import { dirname, join } from "node:path";

import { type Release, releases } from "./modUpdate.ts";

/** The hash in the name lets a new animation be installed while the old one is still playing. */
function splashPath(mod: string, sha256: string) {
    return join(dirname(mod), "runtime", `splash-${sha256.slice(0, 8)}.exe`);
}

async function readRelease(mod: string) {
    return JSON.parse(await readFile(join(mod, "release.json"), "utf8")) as Release;
}

/** Downloads the animation of the installed release unless the installer or an earlier start already did. */
export async function downloadSplash(mod: string, request: typeof fetch = fetch) {
    const { version, splash } = await readRelease(mod);
    if (!splash || existsSync(splashPath(mod, splash))) {
        return;
    }
    const response = await request(`${releases}/download/v${version}/splash.exe`, {
        signal: AbortSignal.timeout(30_000)
    });
    if (!response.ok) {
        throw new Error(`The animation download returned HTTP ${response.status}.`);
    }
    const bytes = new Uint8Array(await response.arrayBuffer());
    if (createHash("sha256").update(bytes).digest("hex") !== splash) {
        throw new Error("The animation download does not match its SHA-256 digest.");
    }
    const path = splashPath(mod, splash);
    await mkdir(dirname(path), { recursive: true });
    await writeFile(`${path}.tmp`, bytes);
    await rename(`${path}.tmp`, path);
}

/**
 * Starts the animation player, which ends together with Discord. Returns a function that ends it early.
 * `options` can hold --no-splash and --no-transitions.
 */
export async function playSplash(mod: string, builds: string, options: string[] = []) {
    const splash = (await readRelease(mod).catch(() => undefined))?.splash;
    if (process.platform !== "win32" || options.length === 2 || !splash || !existsSync(splashPath(mod, splash))) {
        return () => {};
    }
    const player = spawn(splashPath(mod, splash), [builds, ...options], { detached: true, stdio: "ignore" });
    // The animation is optional, so Discord starts even when Windows refuses to run it.
    player.on("error", () => {});
    player.unref();
    return () => {
        if (player.pid) {
            // Without /F this asks the window to close, which plays the closing animation.
            execFile("taskkill", ["/PID", String(player.pid)], () => {});
        }
    };
}
