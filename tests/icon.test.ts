import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { join } from "node:path";
import { test } from "node:test";
import { crc32 } from "node:zlib";

import { findIcon, findTray, partAt, type Place, readArtwork } from "../src/desktop/theme/icon.ts";
import { type PaletteName, palettes } from "../src/desktop/theme/palettes.ts";
import { trayPictures } from "../src/desktop/theme/trayData.ts";

const names = Object.keys(palettes) as PaletteName[];
const artwork = await readArtwork("p3r");

function insert(bytes: Uint8Array, places: Place[], from = artwork) {
    for (const place of places) {
        bytes.set(partAt(from, place), place.offset);
    }
}

function pictures(icon: Uint8Array) {
    const data = Buffer.from(icon);
    return new Map(
        Array.from({ length: data.readUInt16LE(4) }, (_, index) => {
            const entry = 6 + index * 16;
            const start = data.readUInt32LE(entry + 12);
            return [data[entry] || 256, data.subarray(start, start + data.readUInt32LE(entry + 8))];
        })
    );
}

/** A program that only has a resource section. */
function program(resources: Uint8Array) {
    const start = 0x200;
    const bytes = Buffer.alloc(start + resources.length);
    bytes.write("MZ");
    bytes.writeUInt32LE(0x40, 0x3c);
    bytes.write("PE\0\0", 0x40);
    bytes.writeUInt16LE(0x8664, 0x44);
    bytes.writeUInt16LE(1, 0x46);
    bytes.writeUInt16LE(240, 0x54);
    bytes.writeUInt16LE(0x20b, 0x58);
    const section = 0x58 + 240;
    bytes.write(".rsrc", section);
    bytes.writeUInt32LE(resources.length, section + 8);
    bytes.writeUInt32LE(0x1000, section + 12);
    bytes.writeUInt32LE(resources.length, section + 16);
    bytes.writeUInt32LE(start, section + 20);
    bytes.set(resources, start);
    return new Uint8Array(bytes);
}

for (const name of names) {
    test(`matches the icon of the installer and the layout of the other palettes in ${name}`, async () => {
        const { icon, tray } = await readArtwork(name);
        const installer = pictures(
            await readFile(join(import.meta.dirname, "..", "installer", "icons", `${name}.ico`))
        );
        const own = pictures(icon);
        assert.deepEqual([...own.keys()], [16, 32, 48, 256]);
        for (const size of [16, 32, 48]) {
            assert.ok(own.get(size)!.equals(installer.get(size)!));
        }
        assert.deepEqual(icon.subarray(0, 70), artwork.icon.subarray(0, 70));
        assert.equal(tray.length, artwork.tray.length);
    });
}

test("replaces every picture inside a program and nothing else", async () => {
    const { icon } = artwork;
    const old = icon.slice();
    for (const picture of pictures(old).values()) {
        const start = Buffer.from(old).indexOf(picture);
        old.fill(7, start + 16, start + picture.length);
    }
    const app = program(Buffer.concat([Buffer.from("before"), old, Buffer.from("after")]));
    const places = findIcon(app, icon);
    assert.equal(places.length, 5);
    insert(app, places);
    assert.deepEqual(app, program(Buffer.concat([Buffer.from("before"), icon, Buffer.from("after")])));
});

test("rejects a program without the icon", async () => {
    assert.throws(() => findIcon(program(new Uint8Array(100)), new Uint8Array(6)), /icon/);
});

/** A stand-in for one of Discord's pictures, with the same width, length and checksum. */
function trayPicture([width, length, checksum]: (typeof trayPictures)[number]) {
    const picture = Buffer.alloc(length);
    picture.write("89504e470d0a1a0a", "hex");
    picture.writeUInt32BE(width, 16);
    picture.write(checksum, length - 16, "hex");
    return picture;
}

for (const name of names)
    test(`replaces the pictures for the tray with valid ones of the same length in ${name}`, async () => {
        const other = trayPicture([48, 700, "00c0ffee"]);
        const app = new Uint8Array(Buffer.concat([other, ...trayPictures.map(trayPicture), other]));
        insert(app, findTray(app), await readArtwork(name));
        let position = other.length;
        for (const [width, length] of trayPictures) {
            const picture = Buffer.from(app.subarray(position, position + length));
            assert.equal(picture.readUInt32BE(16), width);
            let end = 8;
            for (let type = ""; type !== "IEND"; end += 12 + picture.readUInt32BE(end)) {
                type = picture.toString("latin1", end + 4, end + 8);
                const body = picture.subarray(end + 4, end + 8 + picture.readUInt32BE(end));
                assert.equal(crc32(body), picture.readUInt32BE(end + 4 + body.length));
            }
            assert.equal(end, length);
            position += length;
        }
        assert.ok(other.equals(app.subarray(0, other.length)) && other.equals(app.subarray(position)));
    });

test("reports pictures for the tray that are missing", () => {
    assert.throws(() => findTray(new Uint8Array(trayPicture(trayPictures[0]))), /21 of 22/);
});
