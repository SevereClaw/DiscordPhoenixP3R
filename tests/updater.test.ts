import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { existsSync } from "node:fs";
import { mkdir, mkdtemp, readdir, rm, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { basename, join } from "node:path";
import { afterEach, beforeEach, test } from "node:test";

import type { StartResult } from "../scripts/lib/startProgram.ts";
import { DownloadError, installedApp, lockUpdates, startApp, switchBuild, updateApp } from "../scripts/lib/updater.ts";

let root: string;
let builds: string[];
let sources: (string | undefined)[];
beforeEach(async () => {
    root = await mkdtemp(join(tmpdir(), "updater-"));
    builds = [];
    sources = [];
});
afterEach(() => rm(root, { recursive: true, force: true }));

function run(
    version: string | Error,
    { mod = "m1", fail = false, offline = false, unthemed = false, fresh = false, now = 0 } = {}
) {
    return updateApp({
        fresh,
        root,
        mod,
        now: () => now,
        log() {},
        async lookup() {
            if (version instanceof Error) {
                throw version;
            }
            return version;
        },
        async build(destination, from) {
            builds.push(basename(destination));
            sources.push(from && basename(from));
            if (offline) {
                throw new DownloadError("connection lost");
            }
            if (fail) {
                throw new Error("patch failed");
            }
            await mkdir(destination);
            await writeFile(join(destination, "app"), "");
            return { unthemed };
        }
    }).then(path => path && basename(path));
}

/** Starts the current build and returns what was started, whether it was watched, and how often the user was warned. */
async function launch(version: string, result: StartResult = "running", now = 0) {
    const started: [string, boolean][] = [];
    let warnings = 0;
    await startApp({
        root,
        app: join(root, "builds", `${version}-m1`),
        now: () => now,
        log() {},
        async start(app, watch) {
            started.push([basename(app), watch]);
            return watch ? result : "running";
        },
        async warnUnthemed() {
            warnings++;
        }
    });
    return { started, warnings };
}

test("installs once and reuses the build", async () => {
    assert.equal(await run("1"), "1-m1");
    assert.equal(await run("1"), "1-m1");
    assert.deepEqual(builds, ["1-m1"]);
});

test("updates when Discord or the mod changes", async () => {
    await run("1");
    assert.equal(await run("2"), "2-m1");
    assert.equal(await run("2", { mod: "m2" }), "2-m2");
});

test("keeps only the current and previous builds", async () => {
    for (const version of ["1", "2", "3"]) {
        await run(version);
        await launch(version);
    }
    assert.deepEqual((await readdir(join(root, "builds"))).sort(), ["2-m1", "3-m1"]);
});

test("falls back to the installed build when a patch fails, and retries later", async () => {
    await run("1");
    assert.equal(await run("2", { fail: true }), "1-m1");
    assert.equal(await run("2", { now: 1000 }), "1-m1");
    assert.deepEqual(builds, ["1-m1", "2-m1"]);
    assert.equal(await run("2", { now: 7 * 60 * 60 * 1000 }), "2-m1");
});

test("a mod update retries a failed version immediately", async () => {
    await run("1");
    await run("2", { fail: true });
    assert.equal(await run("2", { mod: "m2" }), "2-m2");
});

test("starts offline when a build exists, and fails otherwise", async () => {
    await assert.rejects(run(new Error("offline")), /offline/);
    await run("1");
    assert.equal(await run(new Error("offline")), "1-m1");
});

test("reinstalls when the build directory was deleted", async () => {
    await run("1");
    await rm(join(root, "builds"), { recursive: true });
    assert.equal(await run("1"), "1-m1");
    assert.ok(existsSync(join(root, "builds", "1-m1", "app")));
});

test("finds the installed build without looking for an update", async () => {
    assert.equal(await installedApp(root), undefined);
    await run("1");
    assert.equal(await installedApp(root), join(root, "builds", "1-m1"));
    await run("2");
    await rm(join(root, "builds", "2-m1"), { recursive: true });
    assert.equal(await installedApp(root), join(root, "builds", "1-m1"));
});

test("offers the installed build for reuse", async () => {
    await run("1");
    await run("1", { mod: "m2" });
    await run("2", { mod: "m2" });
    assert.deepEqual(sources, [undefined, "1-m1", "1-m2"]);
});

test("downloads the same version again on request, next to the installed build", async () => {
    await run("1");
    assert.equal(await run("1", { fresh: true, now: 36 }), "1-m1-10");
    assert.deepEqual(sources, [undefined, undefined]);
    assert.deepEqual((await readdir(join(root, "builds"))).sort(), ["1-m1", "1-m1-10"]);
    assert.equal(await run("1"), "1-m1-10");
});

test("tries a version that failed again on request", async () => {
    await run("1");
    await run("2", { fail: true });
    assert.equal(await run("2"), "1-m1");
    assert.equal(await run("2", { fresh: true }), "2-m1-0");
});

test("keeps an update that finishes while the previous build starts", async () => {
    await run("1");
    await startApp({
        root,
        app: join(root, "builds", "1-m1"),
        log() {},
        async start() {
            await run("2");
            return "running";
        },
        async warnUnthemed() {}
    });
    assert.equal(await installedApp(root), join(root, "builds", "2-m1"));
});

test("lets only one process update", async () => {
    const unlock = await lockUpdates(root, false);
    assert.ok(unlock);
    assert.equal(await lockUpdates(root, false), undefined);
    const next = lockUpdates(root, true);
    await unlock();
    await (await next)!();

    // A process that was killed leaves its lock.
    const ended = spawnSync(process.execPath, ["--version"]).pid;
    await writeFile(join(root, "update.lock"), String(ended));
    assert.ok(await lockUpdates(root, false));
});

test("retries at the next start when the download failed", async () => {
    await run("1");
    assert.equal(await run("2", { offline: true }), "1-m1");
    assert.equal(await run("2"), "2-m1");
});

test("watches a build only until it has worked once", async () => {
    await run("1");
    assert.deepEqual((await launch("1", "closed")).started, [["1-m1", true]]);
    assert.deepEqual((await launch("1")).started, [["1-m1", true]]);
    assert.deepEqual((await launch("1")).started, [["1-m1", false]]);
});

test("returns to the previous build when a new one crashes, and retries later", async () => {
    await run("1");
    await launch("1");
    await run("2");
    assert.deepEqual((await launch("2", "crashed")).started, [
        ["2-m1", true],
        ["1-m1", false]
    ]);
    assert.equal(await run("2", { now: 1000 }), "1-m1");
    assert.equal(await run("2", { now: 7 * 60 * 60 * 1000 }), "2-m1");
});

test("keeps the last build that worked when newer ones never ran", async () => {
    await run("1");
    await launch("1");
    await run("2");
    await run("3");
    assert.deepEqual((await launch("3", "crashed")).started.at(-1), ["1-m1", false]);
});

test("reports a crash when there is no other build", async () => {
    await run("1");
    await assert.rejects(launch("1", "crashed"), /crashed/);
    assert.equal(await run("1"), "1-m1");
});

test("warns once about a missing theme", async () => {
    await run("1", { unthemed: true });
    assert.equal((await launch("1")).warnings, 1);
    assert.equal((await launch("1")).warnings, 0);
});

test("switches between two builds until there is a newer version", async () => {
    await run("1");
    assert.equal(await switchBuild(root), undefined);
    await launch("1");
    await run("2");
    await launch("2");
    assert.equal(await switchBuild(root), "1");
    assert.equal(await run("2", { now: 1e12 }), "1-m1");
    assert.equal(await switchBuild(root), "2");
    assert.equal(await run("2"), "2-m1");
    await switchBuild(root);
    assert.equal(await run("3"), "3-m1");
});
