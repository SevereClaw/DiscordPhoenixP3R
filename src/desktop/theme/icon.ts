import { readPe } from "../../native/pe.ts";
import { byteSequenceOffsets, type Bytes, view } from "../../shared/binary.ts";
import { iconData } from "./iconData.ts";
import { trayData, trayPictures } from "./trayData.ts";

const pngStart = Uint8Array.of(0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a);

async function unpack(data: string): Promise<Bytes> {
    const compressed = Uint8Array.from(atob(data), character => character.charCodeAt(0));
    const stream = new Blob([compressed]).stream().pipeThrough(new DecompressionStream("deflate"));
    return new Uint8Array(await new Response(stream).arrayBuffer());
}

/** Returns the icon of the mod in the format of Discord's app.ico. */
export const modIcon = () => unpack(iconData);

/** Replaces the icon of a Windows program and the copies of app.ico inside it. Every picture keeps its size. */
export function patchIcon(bytes: Bytes, icon: Bytes) {
    const resources = readPe(bytes).section(".rsrc").bytes;
    const directory = view(icon);
    const pictures = directory.getUint16(4, true);
    let count = 0;
    for (let index = 0; index < pictures; index++) {
        const entry = 6 + index * 16;
        const start = directory.getUint32(entry + 12, true);
        const picture = icon.subarray(start, start + directory.getUint32(entry + 8, true));
        // The start of a bitmap header holds its width, height and color depth.
        for (const offset of [...byteSequenceOffsets(resources, picture.subarray(0, 16))]) {
            if (offset + picture.length <= resources.length) {
                resources.set(picture, offset);
                count++;
            }
        }
    }
    if (!count) {
        throw new Error("Could not find the icon.");
    }

    // Begins with the length of the first picture, because the search is slow for a sequence that starts with zeros.
    const list = icon.subarray(14, 6 + pictures * 16);
    for (const offset of byteSequenceOffsets(bytes, list)) {
        if (offset >= 14 && offset - 14 + icon.length <= bytes.length) {
            bytes.set(icon, offset - 14);
        }
    }
    return count;
}

/** Replaces the logo that Discord shows in the tray. */
export async function patchTray(bytes: Bytes) {
    const data = view(bytes);
    const replacements = await unpack(trayData);
    let position = 0;
    const missing = new Map(
        trayPictures.map(([width, length, checksum]) => {
            const picture = replacements.subarray(position, position + length);
            position += length;
            return [checksum, { width, picture }];
        })
    );
    for (const offset of byteSequenceOffsets(bytes, pngStart)) {
        for (const [checksum, { width, picture }] of missing) {
            const end = offset + picture.length;
            // The checksum of the pixels stands before the last chunk, which has 12 bytes.
            if (
                end <= bytes.length &&
                data.getUint32(offset + 16) === width &&
                data.getUint32(end - 16) === parseInt(checksum, 16)
            ) {
                bytes.set(picture, offset);
                missing.delete(checksum);
                break;
            }
        }
        if (!missing.size) {
            return;
        }
    }
    throw new Error(`Could not find ${missing.size} of ${trayPictures.length} pictures for the tray.`);
}
