import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { mkdir, mkdtemp, readdir, readFile, rm, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { afterEach, beforeEach, test } from "node:test";

import { downloadSplash, playSplash } from "../scripts/lib/splash.ts";

const animation = "animation";
const sha256 = createHash("sha256").update(animation).digest("hex");
let root: string;
let mod: string;
let requests: string[];
beforeEach(async () => {
    root = await mkdtemp(join(tmpdir(), "splash-"));
    mod = join(root, "mod");
    requests = [];
    await mkdir(mod);
    await writeFile(join(mod, "release.json"), JSON.stringify({ version: "1.1.0", splash: sha256 }));
});
afterEach(() => rm(root, { recursive: true, force: true }));

function github(content: string) {
    return (async (url: string) => {
        requests.push(url);
        return new Response(content);
    }) as typeof fetch;
}

test("downloads the animation of the installed release once", async () => {
    await downloadSplash(mod, github(animation));
    await downloadSplash(mod, github(animation));
    assert.equal(requests.length, 1);
    assert.match(requests[0], /\/download\/v1\.1\.0\/splash\.exe$/);
    assert.equal(await readFile(join(root, "runtime", `splash-${sha256.slice(0, 8)}.exe`), "utf8"), animation);
});

test("rejects an animation with the wrong digest", async () => {
    await assert.rejects(downloadSplash(mod, github("other")), /SHA-256/);
    assert.deepEqual(await readdir(root), ["mod"]);
});

test("does nothing for releases and checkouts without an animation", async () => {
    await writeFile(join(mod, "release.json"), JSON.stringify({ version: "1.0.0" }));
    await downloadSplash(mod, github(animation));
    assert.deepEqual(requests, []);
    (await playSplash(join(root, "checkout"), root))();
});
