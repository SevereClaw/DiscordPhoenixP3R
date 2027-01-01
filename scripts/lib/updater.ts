import { createHash } from "node:crypto";
import { existsSync } from "node:fs";
import { mkdir, readdir, readFile, rename, rm, stat, writeFile } from "node:fs/promises";
import { basename, join } from "node:path";
import { setTimeout as delay } from "node:timers/promises";

import type { StartResult } from "./startProgram.ts";

const retryDelay = 6 * 60 * 60 * 1000;
const staleDelay = 24 * 60 * 60 * 1000;
const lockLimit = 3 * 60 * 60 * 1000;

interface Build {
    version: string;
    mod: string;
    directory: string;
    /** Set until the app has started without a crash. */
    untested?: boolean;
    /** Set until the user has been told that the theme could not be applied. */
    unthemed?: boolean;
}

interface State {
    current?: Build;
    previous?: Build;
    /** `chosen` is set when the user went back to another build, which holds until there is a newer one. */
    failed?: { version: string; mod: string; at: number; chosen?: boolean };
}

/** The download failed, which says nothing about whether the version can be patched. */
export class DownloadError extends Error {}

export interface UpdateOptions {
    root: string;
    mod: string;
    lookup: () => Promise<string>;
    /** `from` is an installed build, which can save a download. */
    build: (destination: string, from?: string) => Promise<{ unthemed?: boolean } | void>;
    /** Downloads the newest version again, even if it is installed or failed earlier. */
    fresh?: boolean;
    log: (message: string) => void;
    now?: () => number;
}

/** Includes the cause, because a failed fetch only says "fetch failed" by itself. */
export function describeError(error: unknown) {
    const { message, cause } = error as Error;
    return cause instanceof Error ? `${message}: ${cause.message}` : message;
}

/** Changes whenever the patches or the theme change, so an updated mod rebuilds the same Discord version. */
export async function modRevision(directories: string[]) {
    const hash = createHash("sha256");
    for (const directory of directories) {
        const files = await readdir(directory, { recursive: true, withFileTypes: true });
        const paths = files.filter(file => file.isFile()).map(file => join(file.parentPath, file.name));
        for (const path of paths.sort()) {
            hash.update(path.slice(directory.length).replaceAll("\\", "/"));
            hash.update(await readFile(path));
        }
    }
    return hash.digest("hex").slice(0, 12);
}

async function readState(path: string): Promise<State> {
    try {
        return JSON.parse(await readFile(path, "utf8")) as State;
    } catch {
        return {};
    }
}

async function writeState(path: string, state: State) {
    await writeFile(`${path}.tmp`, JSON.stringify(state, null, 4));
    await rename(`${path}.tmp`, path);
}

async function prune(builds: string, keep: Set<string>) {
    for (const name of await readdir(builds)) {
        if (keep.has(name)) {
            continue;
        }
        // The patcher works in such a directory, which may belong to a second launcher.
        if (name.startsWith(".discord-phoenix-")) {
            const info = await stat(join(builds, name)).catch(() => undefined);
            if (!info || Date.now() - info.mtimeMs < staleDelay) {
                continue;
            }
        }
        // Windows refuses to rename a directory that is in use, which protects an app that is still running.
        const trash = join(builds, `.trash-${name.replace(/^\.trash-/, "")}`);
        try {
            await rename(join(builds, name), trash);
            await rm(trash, { recursive: true, force: true });
        } catch {}
    }
}

function findInstalled(root: string, { current, previous }: State) {
    return [current, previous].find(build => build && existsSync(join(root, "builds", build.directory)));
}

/** Returns the directory of the installed build, if there is one. */
export async function installedApp(root: string) {
    const build = findInstalled(root, await readState(join(root, "state.json")));
    return build && join(root, "builds", build.directory);
}

/** Lets only one process update. Returns a function that ends this, or nothing if another process is busy and `wait` is off. */
export async function lockUpdates(root: string, wait: boolean) {
    const path = join(root, "update.lock");
    await mkdir(root, { recursive: true });
    while (true) {
        try {
            await writeFile(path, String(process.pid), { flag: "wx" });
            return () => rm(path, { force: true });
        } catch (error) {
            if ((error as NodeJS.ErrnoException).code !== "EEXIST") {
                throw error;
            }
        }
        const owner = Number(await readFile(path, "utf8").catch(() => ""));
        const info = await stat(path).catch(() => undefined);
        if (info && (!isRunning(owner) || Date.now() - info.mtimeMs > lockLimit)) {
            await rm(path, { force: true });
        } else if (info && !wait) {
            return;
        } else {
            await delay(300);
        }
    }
}

function isRunning(id: number) {
    try {
        return process.kill(id, 0);
    } catch (error) {
        return (error as NodeJS.ErrnoException).code === "EPERM";
    }
}

/** Returns the directory of the newest build that could be patched. */
export async function updateApp({ root, mod, lookup, build, fresh = false, log, now = Date.now }: UpdateOptions) {
    const builds = join(root, "builds");
    const statePath = join(root, "state.json");
    await mkdir(builds, { recursive: true });

    const state = await readState(statePath);
    const usable = (candidate?: Build) => !!candidate && existsSync(join(builds, candidate.directory));
    const current = findInstalled(root, state);
    const installed = current && join(builds, current.directory);

    let version: string;
    try {
        version = await lookup();
    } catch (error) {
        if (!installed) {
            throw error;
        }
        log(`Could not check for updates, starting ${current.version}. ${describeError(error)}`);
        return installed;
    }

    if (installed && !fresh && current.version === version && current.mod === mod) {
        return installed;
    }
    const { failed } = state;
    if (installed && !fresh && failed?.version === version && failed.mod === mod) {
        if (failed.chosen) {
            return installed;
        }
        if (now() - failed.at < retryDelay) {
            log(`Discord ${version} did not work earlier, starting ${current.version}.`);
            return installed;
        }
    }

    log(installed ? `Updating Discord ${current.version} to ${version}…` : `Installing Discord ${version}…`);
    // The installed build of the same version may be running.
    const directory = fresh ? `${version}-${mod}-${now().toString(36)}` : `${version}-${mod}`;
    const destination = join(builds, directory);
    let result: { unthemed?: boolean } | void;
    try {
        if (existsSync(destination)) {
            await rm(destination, { recursive: true });
        }
        result = await build(destination, fresh ? undefined : installed);
    } catch (error) {
        if (!(error instanceof DownloadError)) {
            await writeState(statePath, { ...state, failed: { version, mod, at: now() } });
        }
        if (!installed) {
            throw error;
        }
        log(`Update to ${version} failed, starting ${current.version}. ${describeError(error)}`);
        return installed;
    }

    // A build that never ran is no use as a fallback, so an older one that did stays.
    const previous = current?.untested && usable(state.previous) ? state.previous : current;
    await writeState(statePath, { current: { version, mod, directory, untested: true, ...result }, previous });
    const kept = [current, previous].flatMap(build => (build ? [build.directory] : []));
    await prune(builds, new Set([directory, ...kept]));
    return destination;
}

/** Switches to the other installed build. Returns its version, if there is one. */
export async function switchBuild(root: string, now = Date.now) {
    const statePath = join(root, "state.json");
    const { current, previous } = await readState(statePath);
    if (!current || !previous || !existsSync(join(root, "builds", previous.directory))) {
        return;
    }
    const failed = { version: current.version, mod: current.mod, at: now(), chosen: true };
    await writeState(statePath, { current: previous, previous: current, failed });
    return previous.version;
}

export interface StartOptions {
    root: string;
    app: string;
    /** Starts the app. When asked to watch it, waits a moment and returns how it went. */
    start: (app: string, watch: boolean) => Promise<StartResult>;
    warnUnthemed: () => Promise<void>;
    log: (message: string) => void;
    now?: () => number;
}

/** Starts a build. A new build that crashes at once is replaced by the previous one. */
export async function startApp({ root, app, start, warnUnthemed, log, now = Date.now }: StartOptions) {
    const statePath = join(root, "state.json");
    const { current, previous } = await readState(statePath);
    const build = current?.directory === basename(app) ? current : undefined;
    const result = await start(app, !!build?.untested);
    if (result === "crashed") {
        const fallback = previous && join(root, "builds", previous.directory);
        if (!build || !fallback || !existsSync(fallback)) {
            throw new Error("Discord crashed right after it started.");
        }
        log(`Discord ${build.version} crashed right after it started, starting ${previous.version}.`);
        const failed = { version: build.version, mod: build.mod, at: now() };
        await writeState(statePath, { current: previous, failed });
        await start(fallback, false);
        return;
    }
    if (!build || (!build.unthemed && !(build.untested && result === "running"))) {
        return;
    }
    if (build.unthemed) {
        await warnUnthemed();
    }
    const { untested, unthemed: _, ...rest } = build;
    const settled = result === "running" ? rest : { ...rest, untested };
    // An update may have finished in the meantime.
    const state = await readState(statePath);
    if (state.current?.directory === build.directory) {
        await writeState(statePath, { ...state, current: settled });
    }
}
