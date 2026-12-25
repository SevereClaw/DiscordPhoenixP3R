// Usage: node installer/bundle.ts OUTPUT_DIRECTORY SPLASH_EXE
// Writes the files that an installed mod needs as a directory and as mod.json for updates.
import { createHash } from "node:crypto";
import { cp, mkdir, readdir, readFile, writeFile } from "node:fs/promises";
import { join, relative, resolve } from "node:path";

import type { Bundle, Release } from "../scripts/lib/modUpdate.ts";

const repository = resolve(import.meta.dirname, "..");
const output = resolve(process.argv[2]);
const { version } = JSON.parse(await readFile(join(repository, "package.json"), "utf8")) as { version: string };

const mod = join(output, "mod");
await mkdir(mod, { recursive: true });
const animation = await readFile(process.argv[3]);
const splash = createHash("sha256").update(animation).digest("hex");
await writeFile(join(mod, "release.json"), JSON.stringify({ version, splash } satisfies Release));
await mkdir(join(output, "runtime"), { recursive: true });
await writeFile(join(output, "runtime", `splash-${splash.slice(0, 8)}.exe`), animation);
for (const path of [
    "package.json",
    "scripts/launch.ts",
    "scripts/patchDesktop.ts",
    "scripts/lib",
    "src/desktop",
    "src/native",
    "src/shared"
]) {
    await cp(join(repository, path), join(mod, path), { recursive: true });
}

const files: Bundle["files"] = {};
for (const entry of await readdir(mod, { recursive: true, withFileTypes: true })) {
    if (entry.isFile()) {
        const path = join(entry.parentPath, entry.name);
        files[relative(mod, path).replaceAll("\\", "/")] = await readFile(path, "utf8");
    }
}
await writeFile(join(output, "mod.json"), JSON.stringify({ version, files } satisfies Bundle));
console.log(version);
