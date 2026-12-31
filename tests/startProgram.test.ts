import assert from "node:assert/strict";
import { test } from "node:test";

import { startProgram } from "../scripts/lib/startProgram.ts";

const run = (code: string, watch?: number) => startProgram(process.execPath, ["-e", code], process.cwd(), watch);

test("tells a crash from a normal exit", async () => {
    assert.equal(await run("process.exit(1)", 10_000), "crashed");
    assert.equal(await run("process.abort()", 10_000), "crashed");
    assert.equal(await run("", 10_000), "closed");
});

test("stops watching a program that keeps running", async () => {
    assert.equal(await run("setTimeout(() => {}, 1000)", 200), "running");
});

test("does not wait unless asked to", async () => {
    assert.equal(await run("process.exit(1)"), "running");
});

test("rejects a program that cannot be started", async () => {
    await assert.rejects(startProgram("/missing/program", [], process.cwd(), 100), /ENOENT/);
});
