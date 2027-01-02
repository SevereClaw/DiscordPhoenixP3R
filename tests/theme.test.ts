import assert from "node:assert/strict";
import { mkdtemp, readFile, rm, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { test } from "node:test";

import { applyPalette, readRecord, saveRecord } from "../scripts/lib/record.ts";
import { restoreApp } from "../scripts/lib/reuse.ts";
import { partAt, type Place, readArtwork } from "../src/desktop/theme/icon.ts";
import { createRecolor, type PaletteName, palettes } from "../src/desktop/theme/palettes.ts";
import { patchTheme } from "../src/desktop/theme/patch.ts";

const names = Object.keys(palettes) as PaletteName[];
const persona3r = createRecolor("p3r");

const colors = {
    "background-base-lower": "#000000ff",
    "background-new-token": "#17181bff",
    "control-primary-background-default": "#5865f2ff",
    "status-online": "#3d9e60ff",
    white: "#ffffffff"
};

function host(ids: string[], indent?: number) {
    const themes = ids.map(id => ({ name: id, id, mode: "dark", colors, high_contrast: colors }));
    const json = JSON.stringify({ name: "Mana", themes }, null, indent);
    // Binary data and an unrelated "midnight" string surround the JSON.
    return new Uint8Array(
        Buffer.concat([Buffer.from([0xff, 0, 0x80]), Buffer.from(`"midnight"${json}`), Buffer.from([0xfe])])
    );
}

function readThemes(bytes: Uint8Array) {
    const content = Buffer.from(bytes).toString("latin1");
    return JSON.parse(content.slice(content.indexOf("{"), content.lastIndexOf("}") + 1)).themes;
}

for (const indent of [undefined, 2]) {
    test(`recolors only Midnight and keeps the size (indent ${indent})`, () => {
        const bytes = host(["dark", "midnight", "darker"], indent);
        const size = bytes.length;
        assert.deepEqual(JSON.parse(patchTheme(bytes).colors.replace(/^"colors":\s*/, "") + "}"), colors);
        assert.equal(bytes.length, size);

        const [dark, midnight, darker] = readThemes(bytes);
        assert.deepEqual(dark.colors, colors);
        assert.deepEqual(darker.colors, colors);
        assert.deepEqual(midnight.high_contrast, colors);
        assert.equal(midnight.colors["background-base-lower"], "#030d33ff");
        assert.equal(midnight.colors["status-online"], colors["status-online"]);
    });
}

test("recolors tokens it does not know by name", () => {
    assert.notEqual(persona3r("background-new-token", "#17181bff"), "#17181bff");
    assert.notEqual(persona3r("new-brand-token", "#5865f2ff"), "#5865f2ff");
});

test("keeps the alpha of recolored tokens and always returns #rrggbbaa", () => {
    for (let value = 0; value < 256; value++) {
        const gray = value.toString(16).padStart(2, "0");
        const color = persona3r("token", `#${gray}${gray}${gray}3d`);
        assert.match(color, /^#[0-9a-f]{6}3d$/);
    }
});

test("rejects a missing or ambiguous theme", () => {
    assert.throws(() => patchTheme(host(["dark"])), /uniquely/);
    assert.throws(() => patchTheme(host(["midnight", "midnight"])), /uniquely/);
});

function luminance(color: string) {
    const [red, green, blue] = [1, 3, 5].map(offset => {
        const channel = parseInt(color.slice(offset, offset + 2), 16) / 255;
        return channel <= 0.04045 ? channel / 12.92 : ((channel + 0.055) / 1.055) ** 2.4;
    });
    return 0.2126 * red + 0.7152 * green + 0.0722 * blue;
}

function contrast(one: string, other: string) {
    const [dark, light] = [luminance(one), luminance(other)].sort((a, b) => a - b);
    return (light + 0.05) / (dark + 0.05);
}

for (const name of names) {
    test(`keeps text readable in ${name}`, () => {
        const { neutrals, accents, base, main, mainPressed, accent, accentPressed, onAccent, onWhite, link, mention } =
            palettes[name];
        assert.equal(neutrals.length, 11);
        assert.equal(accents.length, 8);
        for (const [text, background] of [
            ["#ffffff", main],
            ["#ffffff", mainPressed],
            [onAccent, accent],
            [onAccent, accentPressed],
            [onWhite, "#ffffff"],
            [link, base],
            [mention, base],
            [neutrals[7], base]
        ]) {
            assert.ok(contrast(text, background) >= 4.5, `${text} on ${background}`);
        }
    });
}

test("changes the palette of a built app and back, and restores the original", async () => {
    const app = await mkdtemp(join(tmpdir(), "palette-"));
    const staging = await mkdtemp(join(tmpdir(), "palette-"));
    try {
        const path = join(app, "Discord.exe");
        const original = new Uint8Array(Buffer.concat([host(["dark", "midnight"]), Buffer.alloc(300_000, 7)]));
        const pictures: Place[] = [
            { offset: 20_000, source: "icon", start: 100, length: 5000 },
            { offset: 290_000, source: "tray", start: 0, length: 359 }
        ];
        const patch = async (name: PaletteName) => {
            const bytes = original.slice();
            const theme = patchTheme(bytes, name);
            const artwork = await readArtwork(name);
            for (const place of pictures) {
                bytes.set(partAt(artwork, place), place.offset);
            }
            return { bytes, theme };
        };
        assert.equal(await applyPalette(app, "p5r"), false);
        assert.equal(await readRecord(app), undefined);
        const { bytes, theme } = await patch("p3r");
        await saveRecord(app, { file: "Discord.exe", bytes, theme, pictures }, new Blob([original]), "1.2");
        await writeFile(path, bytes);
        await writeFile(join(app, "app.ico"), "");
        const restore = async () => {
            const record = (await readRecord(app))!;
            assert.equal(record.version, "1.2");
            await restoreApp(app, record, staging);
        };
        for (const name of ["p5r", "p4g", "p4g", "p3r"] as const) {
            assert.equal(await applyPalette(app, name), true);
            assert.deepEqual(new Uint8Array(await readFile(path)), (await patch(name)).bytes);
            assert.deepEqual(new Uint8Array(await readFile(join(app, "app.ico"))), (await readArtwork(name)).icon);
            await restore();
            assert.deepEqual(new Uint8Array(await readFile(join(staging, "Discord.exe"))), original);
        }

        const tables = await readFile(join(app, "p3r-colors.bin"));
        const count = Object.keys(colors).length;
        assert.equal(tables.length, names.length * count * 4);
        assert.equal(tables.readUInt32LE(0), 0x030d33ff);
        assert.equal(tables.readUInt32LE(names.indexOf("p5r") * count * 4), 0x120406ff);

        await writeFile(path, new Uint8Array(bytes.length));
        await assert.rejects(applyPalette(app, "p5r"), /not at its place/);
        await assert.rejects(restore(), /was changed/);
        assert.deepEqual(new Uint8Array(await readFile(path)), new Uint8Array(bytes.length));
    } finally {
        await rm(app, { recursive: true, force: true });
        await rm(staging, { recursive: true, force: true });
    }
});
