import assert from "node:assert/strict";
import { test } from "node:test";

import { zstandard } from "../scripts/lib/zstandard.ts";
import { outlines, restyle } from "../src/desktop/theme/facet.ts";
import { patchGlyphs } from "../src/desktop/theme/glyphs.ts";

const svg = (content: string) =>
    `<svg xmlns="http://www.w3.org/2000/svg" fill="none" viewBox="0 0 24 24" width="24" height="24"> ${content} </svg>`;
const microphone = svg(
    '<path fill="#000" d="M12 2a4 4 0 0 0-4 4v4a4 4 0 0 0 8 0V6a4 4 0 0 0-4-4Z" /> <path fill="#000" d="M6 10a1 1 0 0 0-2 0 8 8 0 0 0 7 7.94V20H9a1 1 0 1 0 0 2h6a1 1 0 1 0 0-2h-2v-2.06A8 8 0 0 0 20 10a1 1 0 1 0-2 0 6 6 0 0 1-12 0Z" />'
);
const brand = svg('<path fill="#D3343B" d="M2 12a10 10 0 1 1 20 0 10 10 0 1 1-20 0Z" />');

/** A program that only has icons. Its dictionary is plain text after the magic number, which the codec skips. */
function program(icons: string[], gap: number) {
    const dictionary = Buffer.concat([Uint8Array.of(0x37, 0xa4, 0x30, 0xec), Buffer.from(restyle(microphone)!)]);
    const packed = icons.map(icon => codec.compress(new Uint8Array(Buffer.from(icon)), new Uint8Array(dictionary)));
    const records = Buffer.alloc(icons.length * 16);
    let from = dictionary.length;
    packed.forEach((icon, index) => {
        [from, (from += icon.length), icons[index].length, 0x101].forEach((value, field) =>
            records.writeUInt32LE(value, index * 16 + field * 4)
        );
    });
    const before = Buffer.alloc(64, 1);
    const bytes = Buffer.concat([before, records, Buffer.alloc(gap), dictionary, ...packed, Buffer.alloc(32, 7)]);
    return { bytes: new Uint8Array(bytes), records: before.length, start: before.length + records.length + gap };
}

const codec: typeof zstandard = {
    compress: (data, dictionary) => zstandard.compress(data, dictionary.slice(4)),
    decompress: (data, dictionary) => zstandard.decompress(data, dictionary.slice(4))
};

for (const gap of [0, 8]) {
    test(`redraws the icons in place with ${gap} bytes before the dictionary`, () => {
        const icons = Array.from({ length: 150 }, (_, index) => (index % 3 ? microphone : brand));
        const { bytes, records, start } = program(icons, gap);
        const old = bytes.slice();
        patchGlyphs(bytes, codec);
        const data = Buffer.from(bytes.buffer);
        const dictionary = bytes.slice(start, start + data.readUInt32LE(records));
        icons.forEach((icon, index) => {
            const [from, to, size] = [0, 4, 8].map(field => data.readUInt32LE(records + index * 16 + field));
            const picture = Buffer.from(codec.decompress(bytes.slice(start + from, start + to), dictionary)).toString();
            assert.equal(picture, index % 3 ? restyle(microphone) : icon);
            assert.equal(picture.length, size);
        });
        assert.equal(bytes.length, old.length);
        assert.deepEqual(bytes.subarray(-32), old.subarray(-32));
        assert.deepEqual(bytes.subarray(0, records), old.subarray(0, records));
    });
}

test("refuses a program without icons", () => {
    assert.throws(() => patchGlyphs(new Uint8Array(4096), codec), /Could not find the icons/);
});

test("turns a circle into an octagon and a rounded corner into a sharp one", () => {
    assert.equal(outlines("M2 12a10 10 0 1 1 20 0 10 10 0 1 1-20 0Z")[0].length, 8);
    const [square] = outlines("M3 6a3 3 0 0 1 3-3h12a3 3 0 0 1 3 3v12a3 3 0 0 1-3 3H6a3 3 0 0 1-3-3Z");
    const corners = square.map(point => point.map(Math.round).join(" ")).sort();
    assert.deepEqual(corners, ["21 21", "21 3", "3 21", "3 3"]);
});

test("reads arc flags without spaces", () => {
    assert.deepEqual(outlines("M0 0a5 5 0 0110 0v5H0Z"), outlines("M0 0a5 5 0 0 1 10 0v5H0Z"));
});
