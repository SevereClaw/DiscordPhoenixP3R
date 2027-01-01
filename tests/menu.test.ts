import assert from "node:assert/strict";
import { mkdtemp, readFile, rm, stat, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { afterEach, beforeEach, test } from "node:test";

import { writeLog } from "../scripts/lib/log.ts";
import { writeReport } from "../scripts/lib/report.ts";
import { readDisabled, readPalette } from "../scripts/lib/settings.ts";

let root: string;
beforeEach(async () => {
    root = await mkdtemp(join(tmpdir(), "menu-"));
});
afterEach(() => rm(root, { recursive: true, force: true }));

test("reads the settings that the menu writes", async () => {
    assert.deepEqual(await readDisabled(root), new Set());
    await writeFile(join(root, "settings.ini"), "[mod]\r\nsplash=1\r\ntheme=0\r\nupdate-notice=0\r\n");
    assert.deepEqual(await readDisabled(root), new Set(["theme", "update-notice"]));
});

test("reads the palette and ignores an unknown one", async () => {
    assert.equal(await readPalette(root), "p3r");
    await writeFile(join(root, "settings.ini"), "[mod]\r\ntheme=1\r\npalette=p5r\r\n");
    assert.equal(await readPalette(root), "p5r");
    await writeFile(join(root, "settings.ini"), "[mod]\r\npalette=p6\r\n");
    assert.equal(await readPalette(root), "p3r");
});

test("keeps the log small and its newest lines whole", async () => {
    const path = join(root, "launcher.log");
    for (let index = 0; index < 3000; index++) {
        writeLog(path, `line ${index} ${"x".repeat(40)}`);
    }
    assert.ok((await stat(path)).size < 70 * 1024);
    const lines = (await readFile(path, "utf8")).trimEnd().split("\n");
    assert.ok(lines.every(line => /^\d{4}-\S+Z line \d+ x{40}$/.test(line)));
    assert.match(lines.at(-1)!, / line 2999 /);
});

test("leaves the home directory out of a report", async () => {
    await writeFile(join(root, "package.json"), JSON.stringify({ version: "1.2.3" }));
    writeLog(join(root, "launcher.log"), "Could not open C:\\Users\\Makoto\\file");
    const report = await readFile(await writeReport(root, root, "C:\\Users\\Makoto"), "utf8");
    assert.match(report, /P3R 1\.2\.3/);
    assert.match(report, /Could not open ~\\file/);
    assert.doesNotMatch(report, /Makoto/);
});
