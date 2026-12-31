import { readFile, writeFile } from "node:fs/promises";
import { homedir, release } from "node:os";
import { join } from "node:path";

/** Writes what is needed to look into a problem to report.txt. Nothing is sent. Returns the path. */
export async function writeReport(root: string, mod: string, home = homedir()) {
    const read = (path: string) => readFile(path, "utf8").catch(() => "(none)");
    const { version } = JSON.parse(await readFile(join(mod, "package.json"), "utf8")) as { version: string };
    const text = `Discord Phoenix P3R ${version}
System: ${process.platform} ${release()} ${process.arch}, Node.js ${process.version}

Read this before you share it. Report problems at https://github.com/SevereClaw/DiscordPhoenixP3R/issues

--- state.json
${await read(join(root, "state.json"))}

--- settings.ini
${await read(join(root, "settings.ini"))}

--- launcher.log
${await read(join(root, "launcher.log"))}
`;
    const path = join(root, "report.txt");
    // Paths contain the name of the user.
    await writeFile(path, text.replaceAll(home, "~").replaceAll(home.replaceAll("\\", "\\\\"), "~"));
    return path;
}
