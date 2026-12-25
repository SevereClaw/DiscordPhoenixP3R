import assert from "node:assert/strict";
import { existsSync } from "node:fs";
import { mkdir, mkdtemp, readdir, rm, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { basename, join } from "node:path";
import { afterEach, beforeEach, test } from "node:test";

import { updateApp } from "../scripts/lib/updater.ts";

let root: string;
let builds: string[];
beforeEach(async () => {
    root = await mkdtemp(join(tmpdir(), "updater-"));
    builds = [];
});
afterEach(() => rm(root, { recursive: true, force: true }));

function run(version: string | Error, { mod = "m1", fail = false, now = 0, checkOnly = false } = {}) {
    return updateApp({
        root,
        mod,
        checkOnly,
        now: () => now,
        log() {},
        async lookup() {
            if (version instanceof Error) {
                throw version;
            }
            return version;
        },
        async build(destination) {
            builds.push(basename(destination));
            if (fail) {
                throw new Error("patch failed");
            }
            await mkdir(destination);
            await writeFile(join(destination, "app"), "");
        }
    }).then(path => path && basename(path));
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
    await run("1");
    await run("2");
    await run("3");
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

test("only reports an update when asked to check", async () => {
    assert.equal(await run("1", { checkOnly: true }), undefined);
    assert.deepEqual(builds, []);
    await run("1");
    assert.equal(await run("1", { checkOnly: true }), "1-m1");
    assert.equal(await run("2", { checkOnly: true }), undefined);
    assert.deepEqual(builds, ["1-m1"]);
});
