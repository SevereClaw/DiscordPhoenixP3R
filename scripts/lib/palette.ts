import { open, readFile, writeFile } from "node:fs/promises";
import { join } from "node:path";

import type { PaletteName } from "../../src/desktop/theme/palettes.ts";
import { recolor, type ThemeColors } from "../../src/desktop/theme/patch.ts";

const recordName = "p3r-theme.json";

interface ThemeRecord extends ThemeColors {
    file: string;
}

export async function saveTheme(app: string, file: string, theme: ThemeColors) {
    await writeFile(join(app, recordName), JSON.stringify({ file, ...theme } satisfies ThemeRecord));
}

/** Recolors a built app, which needs no new download. Returns false if the app has no replaceable theme. */
export async function applyPalette(app: string, palette: PaletteName) {
    const record = await readFile(join(app, recordName), "utf8").catch(() => undefined);
    if (!record) {
        return false;
    }
    const { file, offset, colors } = JSON.parse(record) as ThemeRecord;
    const path = join(app, file);
    const wanted = Buffer.from(recolor(colors, palette));
    const current = Buffer.alloc(wanted.length);
    const reader = await open(path, "r");
    try {
        await reader.read(current, 0, current.length, offset);
    } finally {
        await reader.close();
    }
    if (current.equals(wanted)) {
        return true;
    }

    const names = (text: string) => text.replace(/#[0-9a-f]{8}/gi, "");
    if (names(current.toString("latin1")) !== names(colors)) {
        throw new Error(`The theme is not at its place in ${file}.`);
    }
    const writer = await open(path, "r+");
    try {
        await writer.write(wanted, 0, wanted.length, offset);
    } finally {
        await writer.close();
    }
    return true;
}
