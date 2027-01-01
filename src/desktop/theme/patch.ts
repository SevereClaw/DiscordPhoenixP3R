import { type Bytes, byteSequenceOffsets, text, utf8 } from "../../shared/binary.ts";
import { createRecolor, type PaletteName, replacedTheme } from "./palettes.ts";

const maxThemeSize = 256 * 1024;

/** The original colors of the theme and their place in the executable, which allow another palette later. */
export interface ThemeColors {
    offset: number;
    colors: string;
}

/** Every color keeps its length. */
export function recolor(colors: string, palette: PaletteName) {
    const convert = createRecolor(palette);
    return colors.replace(
        /"([\w-]+)":(\s*)"(#[0-9a-f]{8})"/gi,
        (_, name: string, space: string, color: string) => `"${name}":${space}"${convert(name, color)}"`
    );
}

/** Recolors one theme of the theme JSON embedded in the executable. */
export function patchTheme(bytes: Bytes, palette: PaletteName = "p3r"): ThemeColors {
    const candidates: ThemeColors[] = [];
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

    const [theme] = candidates;
    const patched = recolor(theme.colors, palette);
    if (patched === theme.colors || patched.length !== theme.colors.length) {
        throw new Error("Unexpected color format in the theme.");
    }
    bytes.set(utf8.encode(patched), theme.offset);
    return theme;
}
