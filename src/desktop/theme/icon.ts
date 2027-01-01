import { readPe } from "../../native/pe.ts";
import { type Bytes, byteSequenceOffsets, view } from "../../shared/binary.ts";
import { iconData } from "./iconData.ts";
import type { PaletteName } from "./palettes.ts";
import { trayData, trayPictures } from "./trayData.ts";

const pngStart = Uint8Array.of(0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a);

export interface Artwork {
    /** In the format of Discord's app.ico. */
    icon: Bytes;
    tray: Bytes;
}

/** A copy of a part of the artwork in the program. The parts are the same in every palette. */
export interface Place {
    offset: number;
    source: keyof Artwork;
    start: number;
    length: number;
}

async function unpack(data: string): Promise<Bytes> {
    const compressed = Uint8Array.from(atob(data), character => character.charCodeAt(0));
    const stream = new Blob([compressed]).stream().pipeThrough(new DecompressionStream("deflate"));
    return new Uint8Array(await new Response(stream).arrayBuffer());
}

export async function readArtwork(palette: PaletteName): Promise<Artwork> {
    return { icon: await unpack(iconData[palette]), tray: await unpack(trayData[palette]) };
}

export function partAt(artwork: Artwork, { source, start, length }: Place) {
    return artwork[source].subarray(start, start + length);
}

/** Finds the icon of a Windows program and the copies of app.ico inside it. Every picture keeps its size. */
export function findIcon(bytes: Bytes, icon: Bytes): Place[] {
    const section = readPe(bytes).section(".rsrc").bytes;
    const sectionStart = section.byteOffset - bytes.byteOffset;
    const directory = view(icon);
    const pictures = directory.getUint16(4, true);
    const places: Place[] = [];
    for (let index = 0; index < pictures; index++) {
        const entry = 6 + index * 16;
        const length = directory.getUint32(entry + 8, true);
        const start = directory.getUint32(entry + 12, true);
        // The start of a bitmap header holds its width, height and color depth.
        for (const offset of byteSequenceOffsets(section, icon.subarray(start, start + 16))) {
            if (offset + length <= section.length) {
                places.push({ offset: sectionStart + offset, source: "icon", start, length });
            }
        }
    }
    if (!places.length) {
        throw new Error("Could not find the icon.");
    }

    // Begins with the length of the first picture, because the search is slow for a sequence that starts with zeros.
    const list = icon.subarray(14, 6 + pictures * 16);
    for (const offset of byteSequenceOffsets(bytes, list)) {
        if (offset >= 14 && offset - 14 + icon.length <= bytes.length) {
            places.push({ offset: offset - 14, source: "icon", start: 0, length: icon.length });
        }
    }
    return places;
}

/** Finds the logos that Discord shows in the tray. */
export function findTray(bytes: Bytes): Place[] {
    const data = view(bytes);
    let start = 0;
    const missing = new Map(
        trayPictures.map(([width, length, checksum]) => {
            const picture = { width, start, length };
            start += length;
            return [checksum, picture];
        })
    );
    const places: Place[] = [];
    for (const offset of byteSequenceOffsets(bytes, pngStart)) {
        for (const [checksum, { width, start, length }] of missing) {
            const end = offset + length;
            // The checksum of the pixels stands before the last chunk, which has 12 bytes.
            if (
                end <= bytes.length &&
                data.getUint32(offset + 16) === width &&
                data.getUint32(end - 16) === parseInt(checksum, 16)
            ) {
                places.push({ offset, source: "tray", start, length });
                missing.delete(checksum);
                break;
            }
        }
        if (!missing.size) {
            return places;
        }
    }
    throw new Error(`Could not find ${missing.size} of ${trayPictures.length} pictures for the tray.`);
}
