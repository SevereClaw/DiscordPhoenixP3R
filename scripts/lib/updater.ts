import { createHash } from "node:crypto";
import { existsSync } from "node:fs";
import { mkdir, readdir, readFile, rename, rm, stat, writeFile } from "node:fs/promises";
import { join } from "node:path";

const retryDelay = 6 * 60 * 60 * 1000;
const staleDelay = 24 * 60 * 60 * 1000;

interface Build {
    version: string;
    mod: string;
    directory: string;
}

interface State {
    current?: Build;
    previous?: Build;
    failed?: { version: string; mod: string; at: number };
}

export interface UpdateOptions {
    root: string;
    mod: string;
    lookup: () => Promise<string>;
    build: (destination: string) => Promise<void>;
    log: (message: string) => void;
    /** Only look for an update, and return undefined when one has to be built. */
    checkOnly?: boolean;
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

/** Returns the directory of the newest build that could be patched. */
export async function updateApp({ root, mod, lookup, build, log, checkOnly, now = Date.now }: UpdateOptions) {
    const builds = join(root, "builds");
    const statePath = join(root, "state.json");
    await mkdir(builds, { recursive: true });

    const state = await readState(statePath);
    const usable = (candidate?: Build) => !!candidate && existsSync(join(builds, candidate.directory));
    const current = usable(state.current) ? state.current : usable(state.previous) ? state.previous : undefined;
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

    if (installed && current.version === version && current.mod === mod) {
        return installed;
    }
    const { failed } = state;
    if (installed && failed?.version === version && failed.mod === mod && now() - failed.at < retryDelay) {
        log(`Discord ${version} could not be patched earlier, starting ${current.version}.`);
        return installed;
    }

    if (checkOnly) {
        return;
    }
    log(installed ? `Updating Discord ${current.version} to ${version}…` : `Installing Discord ${version}…`);
    const directory = `${version}-${mod}`;
    const destination = join(builds, directory);
    try {
        if (existsSync(destination)) {
            await rm(destination, { recursive: true });
        }
        await build(destination);
    } catch (error) {
        await writeState(statePath, { ...state, failed: { version, mod, at: now() } });
        if (!installed) {
            throw error;
        }
        log(`Update to ${version} failed, starting ${current.version}. ${describeError(error)}`);
        return installed;
    }

    await writeState(statePath, { current: { version, mod, directory }, previous: current });
    await prune(builds, new Set([directory, ...(current ? [current.directory] : [])]));
    return destination;
}
