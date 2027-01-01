import { createHash } from "node:crypto";
import { createWriteStream, openAsBlob } from "node:fs";
import { chmod, mkdir, mkdtemp, readFile, rename, rm, stat, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { basename, dirname, join, resolve } from "node:path";
import { pipeline } from "node:stream/promises";
import { parseArgs } from "node:util";
import { createBrotliDecompress } from "node:zlib";

import {
    desktopFiles,
    type DesktopPatchOptions,
    desktopZip,
    type PatchedProgram,
    patchProgram
} from "../src/desktop/archive.ts";
import {
    type architectures,
    downloadDesktopPackage,
    getDesktopPackage,
    isArchitecture,
    isPlatform,
    type platforms
} from "../src/desktop/download.ts";
import { readArtwork } from "../src/desktop/theme/icon.ts";
import { writeArchive } from "./lib/archiveOutput.ts";
import { checkOutput } from "./lib/output.ts";
import { createProgressDisplay, trackBytes } from "./lib/progress.ts";
import { type ProgramRecord, readRecord, saveRecord } from "./lib/record.ts";
import { applyDelta, restoreApp } from "./lib/reuse.ts";
import { createStallGuard } from "./lib/stallGuard.ts";
import { describeError } from "./lib/updater.ts";
import { zstandard } from "./lib/zstandard.ts";

/** Tells the launcher what an exit code cannot. */
export interface PatcherMessage {
    downloadFailed?: boolean;
    unthemed?: boolean;
    log?: string;
}

type DesktopPackage = Awaited<ReturnType<typeof getDesktopPackage>>;

const progress = createProgressDisplay();
let downloading = false;

function report(message: PatcherMessage) {
    process.send?.(message);
}

async function extractDesktop(
    tar: Blob,
    platform: keyof typeof platforms,
    arch: keyof typeof architectures,
    directory: string,
    options: DesktopPatchOptions,
    version?: string
) {
    const total = tar.size;
    let program: PatchedProgram | undefined;
    let original: Blob | undefined;
    const files = desktopFiles(tar, platform, arch, { ...options, onPatched: patched => (program = patched) });
    for await (const { name, file, permissions, start } of files) {
        if (name === program?.file) {
            original = tar.slice(start, start + program.bytes.length);
        }
        const parts = name.split("/");
        if (process.platform === "win32" && parts.some(part => /[ .]$/.test(part))) {
            throw new Error(`Invalid Windows file path: ${name}`);
        }
        const destination = join(directory, ...parts);
        await mkdir(dirname(destination), { recursive: true });

        const status = `Extracting ${name}`;
        const stream = file.pipeThrough(
            trackBytes(bytesRead => progress.update({ status, completed: start + bytesRead, total }))
        );
        await pipeline(stream, createWriteStream(destination));
        await chmod(destination, permissions).catch(() => {});
    }
    if (program && original) {
        await saveRecord(directory, program, original, version);
    }
}

/** Patches the program of an unpacked app. */
async function patchDirectory(
    app: string,
    file: string,
    version: string,
    platform: keyof typeof platforms,
    arch: keyof typeof architectures,
    options: DesktopPatchOptions
) {
    const path = join(app, file);
    const bytes = new Uint8Array(await readFile(path));
    let program: PatchedProgram | undefined;
    await patchProgram(bytes, file, platform, arch, { ...options, onPatched: patched => (program = patched) });
    await saveRecord(app, program!, await openAsBlob(path), version);
    await writeFile(path, bytes);
    if (options.theme && platform === "win") {
        await writeFile(join(app, "app.ico"), (await readArtwork("p3r")).icon);
    }
}

/** Downloads Discord's delta and writes the version that it makes of the installed app. */
async function downloadDelta(
    from: string,
    record: ProgramRecord,
    delta: DesktopPackage["deltas"][number],
    staging: string
) {
    const status = "Downloading the changes";
    const guard = createStallGuard();
    try {
        const { body, sha256, size } = await downloadDesktopPackage(delta, guard.signal);
        const counted = body.pipeThrough(
            trackBytes(
                completed => {
                    progress.update({ status, completed, total: size });
                    if (completed >= size) {
                        guard.stop();
                    }
                },
                chunk => guard.count(chunk)
            )
        );
        await applyDelta(from, record, counted, sha256, staging);
    } finally {
        guard.stop();
    }
}

/** Builds the app from an installed one. Returns false if that does not work and a full download is necessary. */
async function buildFrom(
    from: string,
    { version, deltas }: DesktopPackage,
    platform: keyof typeof platforms,
    arch: keyof typeof architectures,
    destination: string,
    force: boolean,
    options: DesktopPatchOptions
) {
    const record = await readRecord(from);
    if (!record) {
        return false;
    }
    const delta = deltas.find(({ from }) => from === record.version);
    if (record.version !== version && !delta) {
        return false;
    }
    let unpacked = false;
    try {
        await writeDesktopDirectory(destination, force, async staging => {
            if (record.version === version) {
                progress.message("Reusing the installed app…");
                await restoreApp(from, record, staging);
            } else {
                await downloadDelta(from, record, delta!, staging);
            }
            unpacked = true;
            await patchDirectory(staging, record.file, version, platform, arch, options);
        });
        return true;
    } catch (error) {
        // A full download does not help when the patches themselves fail.
        if (unpacked) {
            throw error;
        }
        options.onWarning?.(`Could not reuse the installed app. ${describeError(error)}`);
        return false;
    }
}

/** `fill` writes the app into a temporary directory, which then replaces the destination. */
async function writeDesktopDirectory(destination: string, force: boolean, fill: (staging: string) => Promise<void>) {
    const stagingDirectory = await mkdtemp(join(dirname(destination), ".discord-phoenix-"));
    const staging = join(stagingDirectory, "app");
    const backup = join(stagingDirectory, "previous");
    let keepBackup = false;
    try {
        await fill(staging);
        const replacing = checkOutput(destination, force, "directory");
        if (replacing) {
            await rename(destination, backup);
        }
        try {
            await rename(staging, destination);
        } catch (error) {
            if (replacing) {
                try {
                    await rename(backup, destination);
                } catch (restoreError) {
                    keepBackup = true;
                    throw new Error(`Could not replace or restore ${destination}. Previous output is at ${backup}.`, {
                        cause: new AggregateError([error, restoreError])
                    });
                }
            }
            throw error;
        }
    } finally {
        if (!keepBackup) {
            await rm(stagingDirectory, { recursive: true, force: true });
        }
    }
}

function parseSha256(value: string) {
    if (/^[a-f0-9]{64}$/i.test(value)) {
        return value.toLowerCase();
    }
    const sri = /^sha256-([A-Za-z0-9+/]+={0,2})$/.exec(value);
    if (sri) {
        const digest = Buffer.from(sri[1], "base64");
        if (digest.length === 32) {
            return digest.toString("hex");
        }
    }
    throw new Error("--sha256 must be a 64-character hex digest or a sha256-<base64> SRI hash.");
}

async function openLocalArchive(input: string, sha256?: string) {
    const path = resolve(input);
    const info = await stat(path).catch(() => undefined);
    if (!info?.isFile()) {
        throw new Error(`Input archive not found: ${input}`);
    }
    const archive = await openAsBlob(path);
    return {
        body: archive.stream(),
        sha256,
        size: archive.size
    };
}

async function main() {
    const { values } = parseArgs({
        options: {
            platform: { type: "string" },
            architecture: { type: "string", default: process.arch },
            input: { type: "string" },
            from: { type: "string" },
            sha256: { type: "string" },
            output: { type: "string" },
            force: { type: "boolean", short: "f", default: false },
            "no-experiments": { type: "boolean" },
            "no-theme": { type: "boolean" },
            help: { type: "boolean", short: "h" }
        }
    });
    if (values.help) {
        console.log(
            `
Usage: pnpm patch-desktop [--input FILE.distro] [--sha256 HASH] [--platform linux|osx|win] [--architecture x64|arm64] [--output PATH] [--force|-f] [--no-experiments] [--no-theme]

Without --input, downloads the latest Phoenix build for this computer's platform and architecture.
With --input, patches an already downloaded full.distro archive instead, which also works offline.
--from DIRECTORY reuses an app that this command built, so that only the changes are downloaded.
--sha256 accepts a hex digest or an SRI hash (sha256-…) and verifies the input archive.
--no-experiments skips the optional patch that enables Experiments in Settings.
--no-theme keeps Discord's original Midnight theme instead of Persona 3 Reload.
Saves the patched app to a directory. Use --output FILE.zip to write a ZIP.
--force, -f replaces the existing output ZIP or the entire output directory.`.trim()
        );
        return;
    }
    const hostPlatforms: Record<string, string> = { darwin: "osx", win32: "win", linux: "linux" };
    const platform = values.platform ?? hostPlatforms[process.platform];
    const arch = values.architecture;
    if (!isPlatform(platform) || !isArchitecture(arch)) {
        throw new Error("Choose --platform linux|osx|win and --architecture x64|arm64.");
    }

    if (values.input === "") {
        throw new Error("--input cannot be empty");
    }
    if (values.output === "") {
        throw new Error("--output cannot be empty");
    }
    if (values.sha256 === "") {
        throw new Error("--sha256 cannot be empty");
    }
    if (values.sha256 && !values.input) {
        throw new Error("--sha256 cannot be used without --input");
    }

    const expectedSha256 = values.sha256 ? parseSha256(values.sha256) : undefined;
    const input = values.input;
    let output = values.output;
    let desktopPackage: DesktopPackage | undefined;
    if (output === undefined) {
        if (input) {
            output = `discord-phoenix-${platform}-${arch}`;
        } else {
            progress.message(`Looking up the latest Phoenix desktop build for ${platform} ${arch}…`);
            desktopPackage = await getDesktopPackage(platform, arch);
            output = basename(desktopPackage.filename, ".zip");
        }
    }
    const destination = resolve(output);
    const zip = output.toLowerCase().endsWith(".zip");
    checkOutput(destination, values.force, zip ? "file" : "directory");

    const options: DesktopPatchOptions = {
        experiments: !values["no-experiments"],
        zstandard,
        theme: !values["no-theme"],
        onProgress: progress.update,
        onWarning(message) {
            progress.clear();
            console.warn(message);
            report({ log: message });
        },
        onUnthemed: () => report({ unthemed: true })
    };
    if (!input) {
        downloading = true;
        desktopPackage ??= await getDesktopPackage(platform, arch, AbortSignal.timeout(30_000));
        downloading = false;
        const from = values.from && !zip ? resolve(values.from) : undefined;
        if (from && (await buildFrom(from, desktopPackage, platform, arch, destination, values.force, options))) {
            progress.update({ status: "Desktop patch complete", completed: 1, total: 1 });
            progress.finish();
            console.log(output);
            return;
        }
    }

    progress.message(
        input
            ? `Patching the existing build for ${platform} ${arch}…`
            : `Downloading the Phoenix desktop build for ${platform} ${arch}…`
    );
    downloading = !input;
    const guard = input ? undefined : createStallGuard();
    const { body, sha256, size } = input
        ? await openLocalArchive(input, expectedSha256)
        : await downloadDesktopPackage(desktopPackage!, guard?.signal);

    const directory = await mkdtemp(join(tmpdir(), "discord-phoenix-"));
    try {
        const tarPath = join(directory, "full.tar");
        const hash = createHash("sha256");
        const downloadStatus = input ? "Reading and unpacking the build" : "Downloading and unpacking the build";
        progress.message(downloadStatus);
        const checked = body.pipeThrough(
            trackBytes(
                completed => {
                    progress.update({ status: downloadStatus, completed, total: size });
                    if (completed >= size) {
                        guard?.stop();
                    }
                },
                chunk => {
                    hash.update(chunk);
                    guard?.count(chunk);
                }
            )
        );
        await pipeline(checked, createBrotliDecompress(), createWriteStream(tarPath));
        const digest = hash.digest("hex");
        if (sha256) {
            progress.message("Verifying the SHA-256…");
            if (digest !== sha256) {
                throw new Error(
                    input
                        ? "The input archive does not match the expected SHA-256 digest."
                        : "The downloaded package does not match Discord's SHA-256 digest."
                );
            }
        }

        downloading = false;

        const tar = await openAsBlob(tarPath);
        if (zip) {
            progress.message("Patching and compressing the app…");
            const archive = await desktopZip(tar, platform, arch, options);
            const writeStatus = "Writing the ZIP";
            progress.message(writeStatus);
            await writeArchive(archive, destination, values.force, writeStatus, progress.update);
        } else {
            progress.message("Patching and extracting the app…");
            await writeDesktopDirectory(destination, values.force, staging =>
                extractDesktop(tar, platform, arch, staging, options, desktopPackage?.version)
            );
        }
        progress.update({ status: "Desktop patch complete", completed: 1, total: 1 });
        progress.finish();
        if (platform === "osx") {
            console.warn("Patching invalidates Discord's code signature. macOS may refuse to run the modified app.");
        }
        console.log(output);
    } finally {
        await rm(directory, { recursive: true, force: true });
    }
}

main().catch(error => {
    report({ downloadFailed: downloading, log: describeError(error) });
    progress.clear();
    console.error(describeError(error));
    process.exitCode = 1;
});
