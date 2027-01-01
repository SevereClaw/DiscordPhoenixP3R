import { patchPhoenixHost } from "../native/host.ts";
import { type Bytes, text } from "../shared/binary.ts";
import type { Progress } from "../shared/progress.ts";
import { compressFile, type Entry, pack, storeFile } from "../shared/zip.ts";
import type { architectures, platforms } from "./download.ts";
import { patchExperimentSettings } from "./experiments/settings.ts";
import { patchBuildExpiry } from "./expiry.ts";
import { type Codec, patchGlyphs } from "./theme/glyphs.ts";
import { findIcon, findTray, partAt, type Place, readArtwork } from "./theme/icon.ts";
import { patchTheme, type ThemeColors } from "./theme/patch.ts";

export const manifestName = "delta_manifest.json";

export const executables = {
    linux: ["bin/DiscordDevelopment", "bin/discord-phoenix"],
    osx: ["Discord Development.app/Contents/MacOS/Discord Development", "Discord Phoenix.app/Contents/MacOS/Discord"],
    win: ["DiscordDevelopment.exe", "Discord.exe"]
};

const hostAbi = {
    x64: "x86_64",
    arm64: "arm64-v8a"
};

export interface PatchedProgram {
    file: string;
    bytes: Bytes;
    theme?: ThemeColors;
    pictures: Place[];
}

export interface DesktopPatchOptions {
    experiments?: boolean;
    theme?: boolean;
    /** The theme also redraws the icons of the interface if it gets this. */
    zstandard?: Codec;
    onProgress?: (progress: Progress) => void;
    onWarning?: (message: string) => void;
    /** Gets the patched program, and where the theme and the icons are. */
    onPatched?: (patched: PatchedProgram) => void;
    onUnthemed?: () => void;
}

export function readTar(reader: ReadableStreamDefaultReader<Bytes>) {
    let remaining: Bytes | undefined;

    async function readChunk(size: number) {
        while (!remaining?.length) {
            const { done, value } = await reader.read();
            if (done) {
                throw new Error("Incomplete desktop tar archive.");
            }
            remaining = value;
        }
        if (remaining.length <= size) {
            const chunk = remaining;
            remaining = undefined;
            return chunk;
        }
        const chunk = remaining.subarray(0, size);
        remaining = remaining.subarray(chunk.length);
        return chunk;
    }

    async function readBytes(size: number) {
        const bytes = new Uint8Array(size);
        let offset = 0;
        while (offset < size) {
            const chunk = await readChunk(size - offset);
            bytes.set(chunk, offset);
            offset += chunk.length;
        }
        return bytes;
    }

    async function skip(size: number) {
        while (size > 0) {
            const chunk = await readChunk(size);
            size -= chunk.length;
        }
    }

    function stream(size: number) {
        return new ReadableStream<Bytes>(
            {
                async pull(controller) {
                    if (size > 0) {
                        const chunk = await readChunk(size);
                        controller.enqueue(chunk);
                        size -= chunk.length;
                    }
                    if (size === 0) {
                        controller.close();
                    }
                }
            },
            { highWaterMark: 0 }
        );
    }

    return { readBytes, skip, stream };
}

function stringField(bytes: Uint8Array) {
    const end = bytes.indexOf(0);
    return text.decode(end < 0 ? bytes : bytes.subarray(0, end));
}

function octalField(bytes: Uint8Array) {
    const field = stringField(bytes).trim();
    if (!/^[0-7]+$/.test(field)) {
        throw new Error("Invalid number in the desktop tar header.");
    }
    return parseInt(field, 8);
}

/** Yields the files of a desktop tar archive. The caller has to read or skip exactly `size` bytes of each from `input`. */
export async function* tarEntries(input: ReturnType<typeof readTar>) {
    const names = new Set<string>();
    let longName: string | undefined;
    let offset = 0;
    while (true) {
        const header = await input.readBytes(512);
        if (header.every(byte => byte === 0)) {
            return;
        }
        const checksum = octalField(header.subarray(148, 156));
        header.fill(32, 148, 156);
        if (header.reduce((sum, byte) => sum + byte, 0) !== checksum) {
            throw new Error("Invalid desktop tar header checksum.");
        }

        const size = octalField(header.subarray(124, 136));
        const padding = (512 - (size % 512)) % 512;
        const start = offset + 512;
        offset = start + size + padding;
        const type = header[156];
        if (type === 0x4c) {
            // Discord uses GNU long-name records for paths inside the macOS bundle.
            longName = stringField(await input.readBytes(size));
            await input.skip(padding);
            continue;
        }
        const path = longName ?? stringField(header.subarray(0, 100));
        longName = undefined;
        if (path === manifestName) {
            yield { name: path, size, start, permissions: 0 };
            await input.skip(padding);
            continue;
        }
        if ((type !== 0 && type !== 0x30) || !path.startsWith("files/")) {
            throw new Error(`Unexpected desktop tar entry: ${path}`);
        }
        const name = path.slice("files/".length);
        if (!isSafePath(name) || names.has(name)) {
            throw new Error(`Invalid or duplicate desktop file: ${name}`);
        }
        names.add(name);
        yield { name, size, start, permissions: octalField(header.subarray(100, 108)) & 0o777 };
        await input.skip(padding);
    }
}

export function isSafePath(name: string) {
    return !/[\\:\0]/.test(name) && !name.split("/").some(part => !part || part === "." || part === "..");
}

/** Patches the main program of the app in place. */
export async function patchProgram(
    bytes: Bytes,
    file: string,
    platform: keyof typeof platforms,
    arch: keyof typeof architectures,
    {
        experiments = true,
        theme = true,
        zstandard,
        onProgress,
        onWarning,
        onPatched,
        onUnthemed
    }: DesktopPatchOptions = {}
) {
    const report = (status: string) => onProgress?.({ status, completed: 0, total: 0 });
    const attempt = async (problem: string, patch: () => void | Promise<void>) => {
        try {
            await patch();
            return true;
        } catch (error) {
            onWarning?.(`${problem} ${file}. ${error instanceof Error ? error.message : String(error)}`);
            return false;
        }
    };
    const patched: PatchedProgram = { file, bytes, pictures: [] };

    report(`Patching ${file}`);
    patchPhoenixHost(bytes, hostAbi[arch]);
    await attempt("Could not turn off the expiry of", () => patchBuildExpiry(bytes));
    if (experiments) {
        report("Patching Experiments settings…");
        await attempt("Could not enable Experiments in", () => patchExperimentSettings(bytes));
    }
    if (theme) {
        report("Applying the theme…");
        const themed = await attempt("Could not apply the theme to", () => {
            patched.theme = patchTheme(bytes);
        });
        if (!themed) {
            onUnthemed?.();
        }
    }
    if (theme && zstandard) {
        report("Redrawing the icons…");
        await attempt("Could not redraw the icons of", () => patchGlyphs(bytes, zstandard));
    }
    if (theme && platform === "win") {
        const artwork = await readArtwork("p3r");
        await attempt(
            "Could not change the icon of",
            () => void patched.pictures.push(...findIcon(bytes, artwork.icon))
        );
        await attempt("Could not change the tray icon of", () => void patched.pictures.push(...findTray(bytes)));
        for (const place of patched.pictures) {
            bytes.set(partAt(artwork, place), place.offset);
        }
    }
    onPatched?.(patched);
}

export async function* desktopFiles(
    tar: Blob | ReadableStream<Bytes>,
    platform: keyof typeof platforms,
    arch: keyof typeof architectures,
    options: DesktopPatchOptions = {}
) {
    const executablePaths = executables[platform];
    const names = new Set<string>();
    const total = tar instanceof Blob ? tar.size : 0;
    const reader = (tar instanceof Blob ? tar.stream() : tar).getReader();
    const input = readTar(reader);
    try {
        for await (const { name, size, start, permissions } of tarEntries(input)) {
            if (name === manifestName) {
                await input.skip(size);
                continue;
            }
            names.add(name);

            let file: ReadableStream<Bytes>;
            if (executablePaths.includes(name)) {
                const report = ({ status }: Pick<Progress, "status">) =>
                    options.onProgress?.({ status, completed: start, total });
                const bytes = await input.readBytes(size);
                await patchProgram(bytes, name, platform, arch, { ...options, onProgress: report });
                let position = 0;
                file = new ReadableStream({
                    pull(controller) {
                        const chunk = bytes.subarray(position, position + 64 * 1024);
                        controller.enqueue(chunk);
                        position += chunk.length;
                        if (position === bytes.length) {
                            controller.close();
                        }
                    }
                });
            } else if (options.theme !== false && platform === "win" && name === "app.ico") {
                await input.skip(size);
                file = new Blob([(await readArtwork("p3r")).icon]).stream();
            } else {
                file = input.stream(size);
            }
            yield { name, file, permissions, start };
        }
        if (!executablePaths.some(path => names.has(path))) {
            throw new Error(`The archive is missing ${executablePaths.join(" or ")}.`);
        }
        // Consume any trailing tar padding so a failed download still rejects the build.
        let trailing = await reader.read();
        while (!trailing.done) {
            trailing = await reader.read();
        }
    } finally {
        await reader.cancel().catch(() => undefined);
        reader.releaseLock();
    }
}

export async function desktopZip(
    tar: Blob | ReadableStream<Bytes>,
    platform: keyof typeof platforms,
    arch: keyof typeof architectures,
    { compress = true, ...options }: DesktopPatchOptions & { compress?: boolean } = {}
) {
    const { onProgress } = options;
    const entries: Entry[] = [];
    const total = tar instanceof Blob ? tar.size : 0;
    for await (const { name, file, permissions, start } of desktopFiles(tar, platform, arch, options)) {
        const status = compress ? `Compressing ${name}` : `Adding ${name} to the ZIP`;
        onProgress?.({ status, completed: start, total });
        const unixMode = 0o100000 | permissions;
        if (!compress) {
            entries.push(await storeFile(name, file, unixMode));
            continue;
        }
        entries.push(
            await compressFile(name, file, unixMode, bytesRead => {
                onProgress?.({ status, completed: start + bytesRead, total });
            })
        );
    }
    onProgress?.({ status: "Finalizing the ZIP…", completed: total, total });
    const { files, directory, end } = pack(entries);
    return new Blob([files, directory, end], { type: "application/zip" });
}
