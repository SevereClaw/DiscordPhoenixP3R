import { type Bytes, byteSequenceOffsets, text, utf8 } from "../../shared/binary.ts";
import { persona3r, replacedTheme } from "./persona3r.ts";

const maxThemeSize = 256 * 1024;

/** Recolors one theme of the theme JSON embedded in the executable. Every color keeps its length. */
export function patchTheme(bytes: Bytes) {
    const candidates: { offset: number; colors: string }[] = [];
    for (const id of byteSequenceOffsets(bytes, utf8.encode(`"${replacedTheme}"`))) {
        const before = text.decode(bytes.subarray(Math.max(0, id - 16), id));
        if (!/"id":\s*$/.test(before)) {
            continue;
        }
        // Latin-1 keeps string indices equal to byte offsets.
        const section = Array.from(bytes.subarray(id, id + maxThemeSize), byte => String.fromCharCode(byte)).join("");
        const start = section.search(/"colors":\s*\{/);
        const end = section.indexOf("}", start);
        if (start >= 0 && end >= 0) {
            candidates.push({ offset: id + start, colors: section.slice(start, end) });
        }
    }
    if (candidates.length !== 1) {
        throw new Error(`Could not uniquely identify the ${replacedTheme} theme.`);
    }

    const [{ offset, colors }] = candidates;
    let count = 0;
    const patched = colors.replace(/"([\w-]+)":(\s*)"(#[0-9a-f]{8})"/gi, (_, name: string, space: string, color) => {
        count++;
        return `"${name}":${space}"${persona3r(name, color)}"`;
    });
    if (!count || patched.length !== colors.length) {
        throw new Error("Unexpected color format in the theme.");
    }
    bytes.set(utf8.encode(patched), offset);
    return count;
}
