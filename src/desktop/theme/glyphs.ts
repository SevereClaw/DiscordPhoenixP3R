import { type Bytes, byteSequenceOffsets, concat, text, utf8, view } from "../../shared/binary.ts";
import { restyle } from "./facet.ts";

const dictionaryStart = Uint8Array.of(0x37, 0xa4, 0x30, 0xec);
const recordSize = 16;
/** The icon is compressed, and with the dictionary. */
const compressedFlags = 0x101;

/** Zstandard with a dictionary. Browsers do not have it. */
export interface Codec {
    compress(data: Bytes, dictionary: Bytes): Bytes;
    decompress(data: Bytes, dictionary: Bytes): Bytes;
}

/**
 * Finds the icons of Discord. A dictionary stands before the compressed icons, and a record for each icon before the
 * dictionary: where it starts and ends after the dictionary's start, its full size, and its flags.
 */
function findGlyphs(bytes: Bytes) {
    const data = view(bytes);
    for (const start of byteSequenceOffsets(bytes, dictionaryStart)) {
        // Some platforms keep the place of the dictionary after the records.
        for (const last of [start - recordSize, start - recordSize - 8]) {
            const records: number[] = [];
            let next = 0;
            for (let record = last; record >= 0; record -= recordSize) {
                const [from, to, size, flags] = [0, 4, 8, 12].map(field => data.getUint32(record + field, true));
                if (flags !== compressedFlags || from >= to || !size || (records.length && to !== next)) {
                    break;
                }
                records.unshift(record);
                next = from;
            }
            if (records.length > 100) {
                return { start, records, dictionary: bytes.slice(start, start + next) };
            }
        }
    }
    throw new Error("Could not find the icons.");
}

/** Redraws the icons of the interface in the style of the cards, in the space of the old ones. */
export function patchGlyphs(bytes: Bytes, { compress, decompress }: Codec) {
    const { start, records, dictionary } = findGlyphs(bytes);
    const data = view(bytes);
    const icons = records.map(record => {
        const [from, to] = [data.getUint32(record, true), data.getUint32(record + 4, true)];
        const old = bytes.slice(start + from, start + to);
        const styled = restyle(text.decode(decompress(old, dictionary)));
        if (!styled) {
            return { packed: old, size: data.getUint32(record + 8, true) };
        }
        const picture = utf8.encode(styled);
        return { packed: compress(picture, dictionary), size: picture.length };
    });
    const packed = concat(...icons.map(icon => icon.packed));
    const end = data.getUint32(records.at(-1)! + 4, true);
    if (dictionary.length + packed.length > end) {
        throw new Error("The new icons are too large.");
    }
    bytes.set(packed, start + dictionary.length);
    let from = dictionary.length;
    icons.forEach(({ packed, size }, index) => {
        const to = from + packed.length;
        [from, to, size].forEach((value, field) => data.setUint32(records[index] + field * 4, value, true));
        from = to;
    });
}
