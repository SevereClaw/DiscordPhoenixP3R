import { readFile } from "node:fs/promises";
import { join } from "node:path";

import { isPalette, type PaletteName } from "../../src/desktop/theme/palettes.ts";

/** The P3R menu writes this file. */
function readSettings(root: string) {
    return readFile(join(root, "settings.ini"), "utf8").catch(() => "");
}

/** Returns what the user turned off in the menu. */
export async function readDisabled(root: string) {
    const text = await readSettings(root);
    return new Set([...text.matchAll(/^([\w-]+)=0\r?$/gm)].map(([, name]) => name));
}

/** Returns the palette that the user chose in the menu. */
export async function readPalette(root: string): Promise<PaletteName> {
    const name = /^palette=(\w+)\r?$/m.exec(await readSettings(root))?.[1] ?? "";
    return isPalette(name) ? name : "p3r";
}
