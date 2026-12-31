import { readFile } from "node:fs/promises";
import { join } from "node:path";

/** Returns what the user turned off in the P3R menu, which writes this file. */
export async function readDisabled(root: string) {
    const text = await readFile(join(root, "settings.ini"), "utf8").catch(() => "");
    return new Set([...text.matchAll(/^([\w-]+)=0\r?$/gm)].map(([, name]) => name));
}
