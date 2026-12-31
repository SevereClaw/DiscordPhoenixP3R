import { appendFileSync, mkdirSync, readFileSync, statSync, writeFileSync } from "node:fs";
import { dirname } from "node:path";

const maxSize = 64 * 1024;

/** Appends to a file that keeps only its newest lines. Discord starts even when the log cannot be written. */
export function writeLog(path: string, message: string, now = new Date()) {
    try {
        mkdirSync(dirname(path), { recursive: true });
        if ((statSync(path, { throwIfNoEntry: false })?.size ?? 0) > maxSize) {
            const text = readFileSync(path, "utf8").slice(-maxSize / 2);
            writeFileSync(path, text.slice(text.indexOf("\n") + 1));
        }
        appendFileSync(path, `${now.toISOString()} ${message}\n`);
    } catch {}
}
