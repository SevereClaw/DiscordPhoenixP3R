import assert from "node:assert/strict";
import { existsSync } from "node:fs";
import { mkdir, mkdtemp, readFile, rm, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { afterEach, beforeEach, test } from "node:test";

import { findRelease, updateFromRelease } from "../scripts/lib/modUpdate.ts";

let root: string;
let mod: string;
beforeEach(async () => {
    root = await mkdtemp(join(tmpdir(), "mod-"));
    mod = join(root, "mod");
    await mkdir(mod);
    await writeFile(join(mod, "release.json"), JSON.stringify({ version: "1.9.0" }));
    await writeFile(join(mod, "removed.ts"), "");
});
afterEach(() => rm(root, { recursive: true, force: true }));

function github(version: string | undefined, files: Record<string, string> = {}, status = 200) {
    return (async (url: string) => {
        if (url.endsWith("/latest")) {
            const location = version
                ? `https://github.com/o/r/releases/tag/v${version}`
                : "https://github.com/o/r/releases";
            return new Response(null, { status: 302, headers: { location } });
        }
        assert.ok(url.endsWith(`/download/v${version}/mod.json`));
        const all = {
            "release.json": JSON.stringify({ version }),
            "scripts/launch.ts": "// new",
            "scripts/patchDesktop.ts": "",
            ...files
        };
        return new Response(JSON.stringify({ version, files: all }), { status });
    }) as typeof fetch;
}

const installed = async () => JSON.parse(await readFile(join(mod, "release.json"), "utf8")).version;

test("replaces the mod with a newer release", async () => {
    assert.equal(await updateFromRelease(mod, github("1.10.0")), "1.10.0");
    assert.equal(await installed(), "1.10.0");
    assert.equal(await readFile(join(mod, "scripts", "launch.ts"), "utf8"), "// new");
    assert.ok(!existsSync(join(mod, "removed.ts")));
    assert.ok(existsSync(join(`${mod}.old`, "removed.ts")));
});

test("finds a newer release without installing it", async () => {
    assert.equal(await findRelease(mod, github("1.10.0")), "1.10.0");
    assert.equal(await findRelease(mod, github("1.9.0")), undefined);
    assert.equal(await installed(), "1.9.0");
});

test("ignores the same, older and missing releases", async () => {
    for (const version of ["1.9.0", "1.8.5", undefined]) {
        assert.equal(await updateFromRelease(mod, github(version)), undefined);
    }
    assert.equal(await installed(), "1.9.0");
});

test("keeps the installed mod when a download is bad", async () => {
    await assert.rejects(updateFromRelease(mod, github("2.0.0", {}, 404)), /404/);
    for (const path of ["../evil.ts", "/evil.ts", "a/../../evil.ts", "C:\\evil.ts"]) {
        await assert.rejects(updateFromRelease(mod, github("2.0.0", { [path]: "" })), /Invalid path/);
    }
    await assert.rejects(updateFromRelease(mod, github("2.0.0", { "scripts/launch.ts": "" })), /incomplete/);
    assert.equal(await installed(), "1.9.0");
    assert.ok(!existsSync(join(root, "evil.ts")));
});

test("rejects a release that does not run, until the next one", async () => {
    for (const script of ["scripts/launch.ts", "scripts/patchDesktop.ts"]) {
        const broken = { [script]: 'import "./missing.ts";' };
        await assert.rejects(updateFromRelease(mod, github("2.0.0", broken)), /does not run/);
        assert.equal(await installed(), "1.9.0");
        assert.ok(!existsSync(`${mod}.new`));
        assert.equal(await findRelease(mod, github("2.0.0")), undefined);
        await writeFile(join(mod, "release.json"), JSON.stringify({ version: "1.9.0" }));
    }
    await assert.rejects(updateFromRelease(mod, github("2.0.0", { "scripts/launch.ts": "syntax error" })));
    assert.equal(await updateFromRelease(mod, github("2.0.1")), "2.0.1");
});
