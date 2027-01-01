import { createHash } from "node:crypto";
import { existsSync } from "node:fs";
import { open, readFile, writeFile } from "node:fs/promises";
import { join } from "node:path";

import type { PatchedProgram } from "../../src/desktop/archive.ts";
import { type Artwork, partAt, type Place, readArtwork } from "../../src/desktop/theme/icon.ts";
import { type PaletteName, palettes } from "../../src/desktop/theme/palettes.ts";
import { recolor, type ThemeColors } from "../../src/desktop/theme/patch.ts";

const blockSize = 4096;

/** Kept next to a built app. */
interface ProgramRecord {
    file: string;
    theme?: ThemeColors;
    pictures: Place[];
    /** The blocks of the program that the patches changed. `originalName` holds what they were before. */
    blocks: number[];
    sha256: string;
}

const recordName = "p3r-record.json";
const originalName = "p3r-original.bin";
export const recordFiles = [recordName, originalName];

const sha256 = (bytes: Uint8Array) => createHash("sha256").update(bytes).digest("hex");

async function readRecord(app: string) {
    const text = await readFile(join(app, recordName), "utf8").catch(() => undefined);
    return text === undefined ? undefined : (JSON.parse(text) as ProgramRecord);
}

/** Saves what it takes to recolor the app, and to patch it again without a download. */
export async function saveRecord(app: string, { file, original, bytes, theme, pictures }: PatchedProgram) {
    const changed = new Set<number>();
    for (let block = 0; block * blockSize < original.length; block++) {
        const range = [block * blockSize, (block + 1) * blockSize] as const;
        if (Buffer.compare(original.subarray(...range), bytes.subarray(...range))) {
            changed.add(block);
        }
    }
    // Another palette can change bytes that this one left alone.
    const spans = pictures.map(({ offset, length }) => [offset, length]);
    if (theme) {
        spans.push([theme.offset, theme.colors.length]);
    }
    for (const [offset, length] of spans) {
        for (let block = Math.floor(offset / blockSize); block * blockSize < offset + length; block++) {
            changed.add(block);
        }
    }
    const blocks = [...changed].sort((a, b) => a - b);
    const parts = blocks.map(block => original.subarray(block * blockSize, (block + 1) * blockSize));
    await writeFile(join(app, originalName), Buffer.concat(parts));
    const record: ProgramRecord = { file, theme, pictures, blocks, sha256: sha256(original) };
    await writeFile(join(app, recordName), JSON.stringify(record));
}

/** Returns the program as it was before the patches, if the app was built with a record. */
export async function readOriginal(app: string) {
    const record = await readRecord(app);
    if (!record) {
        return;
    }
    const bytes = new Uint8Array(await readFile(join(app, record.file)));
    const original = await readFile(join(app, originalName));
    let position = 0;
    for (const block of record.blocks) {
        const part = original.subarray(position, position + blockSize);
        bytes.set(part, block * blockSize);
        position += part.length;
    }
    if (sha256(bytes) !== record.sha256) {
        throw new Error("The installed app was changed.");
    }
    return { file: record.file, bytes };
}

const withoutColors = (text: string) => text.replace(/#[0-9a-f]{8}/gi, "");

/** Recolors a built app and its icons. Returns false if the app has no replaceable theme. */
export async function applyPalette(app: string, palette: PaletteName) {
    const record = await readRecord(app);
    if (!record) {
        return false;
    }
    const { file, theme, pictures } = record;
    const artworks = new Map<PaletteName, Artwork>();
    if (pictures.length) {
        for (const name of Object.keys(palettes) as PaletteName[]) {
            artworks.set(name, await readArtwork(name));
        }
    }
    const path = join(app, file);
    const changes: { offset: number; wanted: Uint8Array }[] = [];
    const reader = await open(path, "r");
    try {
        const plan = async (offset: number, wanted: Uint8Array, isKnown: (current: Buffer) => boolean) => {
            const current = Buffer.alloc(wanted.length);
            await reader.read(current, 0, current.length, offset);
            if (!isKnown(current)) {
                throw new Error(`The theme is not at its place in ${file}.`);
            }
            if (!current.equals(wanted)) {
                changes.push({ offset, wanted });
            }
        };
        if (theme) {
            const names = withoutColors(theme.colors);
            await plan(
                theme.offset,
                Buffer.from(recolor(theme.colors, palette)),
                current => withoutColors(current.toString("latin1")) === names
            );
        }
        for (const place of pictures) {
            await plan(place.offset, partAt(artworks.get(palette)!, place), current =>
                [...artworks.values()].some(artwork => current.equals(partAt(artwork, place)))
            );
        }
    } finally {
        await reader.close();
    }

    if (changes.length) {
        const writer = await open(path, "r+");
        try {
            for (const { offset, wanted } of changes) {
                await writer.write(wanted, 0, wanted.length, offset);
            }
        } finally {
            await writer.close();
        }
        if (pictures.length && existsSync(join(app, "app.ico"))) {
            await writeFile(join(app, "app.ico"), artworks.get(palette)!.icon);
        }
    }
    return !!theme;
}
