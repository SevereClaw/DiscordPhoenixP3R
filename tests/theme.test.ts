import assert from "node:assert/strict";
import { test } from "node:test";

import { patchTheme } from "../src/desktop/theme/patch.ts";
import { persona3r } from "../src/desktop/theme/persona3r.ts";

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
        assert.equal(patchTheme(bytes), Object.keys(colors).length);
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
