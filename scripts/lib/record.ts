import { createHash } from "node:crypto";
import { existsSync } from "node:fs";
import { open, readFile, writeFile } from "node:fs/promises";
import { dirname, join } from "node:path";
import { setTimeout } from "node:timers/promises";

import type { PatchedProgram } from "../../src/desktop/archive.ts";
import { type Artwork, partAt, type Place, readArtwork } from "../../src/desktop/theme/icon.ts";
import { type PaletteName, palettes } from "../../src/desktop/theme/palettes.ts";
import { recolor, type ThemeColors } from "../../src/desktop/theme/patch.ts";

const blockSize = 4096;

/** Kept next to a built app. */
export interface ProgramRecord {
    file: string;
    /** The version of Discord, if it is known. */
    version?: string;
    theme?: ThemeColors;
    pictures: Place[];
    /** The blocks of the program that the patches changed. `originalName` holds what they were before. */
    blocks: number[];
    sha256: string;
}

const recordName = "p3r-record.json";
const originalName = "p3r-original.bin";
const colorsName = "p3r-colors.bin";
export const recordFiles = [recordName, originalName, colorsName];

export async function readRecord(app: string) {
    const text = await readFile(join(app, recordName), "utf8").catch(() => undefined);
    return text === undefined ? undefined : (JSON.parse(text) as ProgramRecord);
}

/** Saves what it takes to recolor the app, and to patch or update it without a full download. */
export async function saveRecord(
    app: string,
    { file, bytes, theme, pictures }: PatchedProgram,
    original: Blob,
    version?: string
) {
    const changed = new Set<number>();
    const hash = createHash("sha256");
    let position = 0;
    for await (const chunk of original.stream()) {
        hash.update(chunk);
        for (let start = 0; start < chunk.length;) {
            const block = Math.floor((position + start) / blockSize);
            const end = Math.min(chunk.length, (block + 1) * blockSize - position);
            if (Buffer.compare(chunk.subarray(start, end), bytes.subarray(position + start, position + end))) {
                changed.add(block);
            }
            start = end;
        }
        position += chunk.length;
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
    const parts = blocks.map(block => original.slice(block * blockSize, (block + 1) * blockSize));
    await writeFile(join(app, originalName), new Blob(parts).stream());
    const record: ProgramRecord = { file, version, theme, pictures, blocks, sha256: hash.digest("hex") };
    await writeFile(join(app, recordName), JSON.stringify(record));
}

/** Returns the program as it was before the patches. */
export async function readOriginal(app: string, { file, blocks, sha256 }: ProgramRecord) {
    const bytes = new Uint8Array(await readFile(join(app, file)));
    const original = await readFile(join(app, originalName));
    blocks.forEach((block, index) => {
        bytes.set(original.subarray(index * blockSize, (index + 1) * blockSize), block * blockSize);
    });
    if (createHash("sha256").update(bytes).digest("hex") !== sha256) {
        throw new Error("The installed app was changed.");
    }
    return bytes;
}

const withoutColors = (text: string) => text.replace(/#[0-9a-f]{8}/gi, "");

/** Windows frees the file of a program a moment after it ends. */
async function openFreed(path: string) {
    for (let attempt = 0; ; attempt++) {
        try {
            return await open(path, "r+");
        } catch (error) {
            if (attempt === 5) {
                throw error;
            }
            await setTimeout(200);
        }
    }
}

/** The colors of every palette as Discord holds them in its memory. The menu changes a running Discord with them. */
function colorTables(colors: string) {
    return Buffer.concat(
        (Object.keys(palettes) as PaletteName[]).flatMap(name =>
            [...recolor(colors, name).matchAll(/"#([0-9a-f]{8})"/gi)].map(([, color]) =>
                Buffer.from(color, "hex").reverse()
            )
        )
    );
}

/** Recolors a built app and its icons. Returns false if the app has no replaceable theme. */
export async function applyPalette(app: string, palette: PaletteName) {
    const record = await readRecord(app);
    if (!record) {
        return false;
    }
    const { file, theme, pictures } = record;
    if (theme) {
        await writeFile(join(app, dirname(file), colorsName), colorTables(theme.colors));
    }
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
        const writer = await openFreed(path);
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
