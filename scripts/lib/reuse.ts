import { createHash } from "node:crypto";
import { constants } from "node:fs";
import { chmod, copyFile, mkdir, open, readdir, readFile, stat, writeFile } from "node:fs/promises";
import { dirname, join } from "node:path";
import { Readable } from "node:stream";
import { createBrotliDecompress } from "node:zlib";

import { isSafePath, manifestName, readTar, tarEntries } from "../../src/desktop/archive.ts";
import { type Bytes, text } from "../../src/shared/binary.ts";
import { type ProgramRecord, readOriginal, recordFiles } from "./record.ts";

type Hash = { Sha256: string };

interface DeltaManifest {
    manifest_version: number;
    files: Record<
        string,
        { Existing: Hash } | { New: Hash } | { Bsdiff: { src_hash: Hash; hash: Hash; length: number } }
    >;
}

const chunkSize = 1024 * 1024;

/** Writes `chunks` and returns their SHA-256. */
async function writeChunks(path: string, chunks: AsyncIterable<Uint8Array>, permissions: number) {
    await mkdir(dirname(path), { recursive: true });
    const hash = createHash("sha256");
    const file = await open(path, "w");
    try {
        for await (const chunk of chunks) {
            hash.update(chunk);
            await file.writeFile(chunk);
        }
    } finally {
        await file.close();
    }
    await chmod(path, permissions).catch(() => {});
    return hash.digest("hex");
}

/** Copies an installed app to `staging`, with its program as it was before the patches. */
export async function restoreApp(from: string, record: ProgramRecord, staging: string) {
    for (const entry of await readdir(from, { recursive: true, withFileTypes: true })) {
        const path = join(entry.parentPath, entry.name);
        const name = path.slice(from.length + 1).replaceAll("\\", "/");
        if (!entry.isFile() || name === record.file || recordFiles.includes(name)) {
            continue;
        }
        await mkdir(dirname(join(staging, name)), { recursive: true });
        await copyFile(path, join(staging, name), constants.COPYFILE_FICLONE);
    }
    const path = join(staging, record.file);
    await mkdir(dirname(path), { recursive: true });
    await writeFile(path, await readOriginal(from, record));
    await chmod(path, (await stat(join(from, record.file))).mode).catch(() => {});
}

/** Applies a bsdiff patch without a header, whose parts follow each other as in Discord's packages. */
export async function* applyBsdiff(readPatch: (size: number) => Promise<Bytes>, size: number, source: Bytes) {
    let output = new Uint8Array(chunkSize);
    let filled = 0;
    let position = 0;
    while (size > 0) {
        const control = new DataView((await readPatch(24)).buffer);
        // The highest bit of a number is its sign.
        const [added, inserted, seek] = [0, 8, 16].map(offset => {
            const value = Number(control.getBigUint64(offset, true) & 0x7fffffffffffffffn);
            return control.getUint8(offset + 7) & 0x80 ? -value : value;
        });
        size -= 24 + added + inserted;
        if (added < 0 || inserted < 0 || size < 0) {
            throw new Error("Invalid delta.");
        }
        for (let rest = added + inserted; rest > 0;) {
            const adding = rest > inserted;
            const length = Math.min(adding ? rest - inserted : rest, chunkSize - filled);
            const part = await readPatch(length);
            output.set(part, filled);
            if (adding) {
                if (position < 0 || position + length > source.length) {
                    throw new Error("Invalid delta.");
                }
                for (let index = 0; index < length; index++) {
                    output[filled + index] += source[position + index];
                }
                position += length;
            }
            filled += length;
            rest -= length;
            if (filled === chunkSize) {
                yield output;
                output = new Uint8Array(chunkSize);
                filled = 0;
            }
        }
        position += seek;
    }
    yield output.subarray(0, filled);
}

/** Writes the version that Discord's delta package makes of an installed app to `staging`, before any patches. */
export async function applyDelta(
    from: string,
    record: ProgramRecord,
    body: AsyncIterable<Uint8Array>,
    sha256: string,
    staging: string
) {
    const packageHash = createHash("sha256");
    const decompressed = Readable.from(body)
        .on("data", chunk => packageHash.update(chunk))
        .compose(createBrotliDecompress());
    const reader = (Readable.toWeb(decompressed as Readable) as ReadableStream<Bytes>).getReader();
    const input = readTar(reader);
    const entries = tarEntries(input);
    try {
        const first = await entries.next();
        if (first.done || first.value.name !== manifestName) {
            throw new Error("The delta has no manifest.");
        }
        const manifest = JSON.parse(text.decode(await input.readBytes(first.value.size))) as DeltaManifest;
        if (manifest.manifest_version !== 1 || !Object.keys(manifest.files).every(isSafePath)) {
            throw new Error("Unknown format of the delta.");
        }
        const missing = new Set(Object.keys(manifest.files));
        const check = (name: string, actual: string, expected: string) => {
            if (actual !== expected) {
                throw new Error(`${name} does not match Discord's SHA-256 digest.`);
            }
            missing.delete(name);
        };

        for (const [name, change] of Object.entries(manifest.files)) {
            if (!("Existing" in change)) {
                continue;
            }
            if (name === record.file) {
                throw new Error("The delta does not change the program.");
            }
            await mkdir(dirname(join(staging, name)), { recursive: true });
            await copyFile(join(from, name), join(staging, name), constants.COPYFILE_FICLONE);
            if (name === "app.ico") {
                // The patches replace it anyway.
                missing.delete(name);
                continue;
            }
            const content = await readFile(join(staging, name));
            check(name, createHash("sha256").update(content).digest("hex"), change.Existing.Sha256);
        }

        for await (const { name, size, permissions } of entries) {
            const change = Object.hasOwn(manifest.files, name) ? manifest.files[name] : undefined;
            const path = join(staging, name);
            if (change && "New" in change) {
                check(name, await writeChunks(path, input.stream(size), permissions), change.New.Sha256);
            } else if (change && "Bsdiff" in change) {
                const source =
                    name === record.file ? await readOriginal(from, record) : await readFile(join(from, name));
                const chunks = applyBsdiff(
                    input.readBytes,
                    size,
                    new Uint8Array(source.buffer, source.byteOffset, source.length)
                );
                check(name, await writeChunks(path, chunks, permissions), change.Bsdiff.hash.Sha256);
            } else {
                throw new Error(`Unexpected file in the delta: ${name}`);
            }
        }
        while (!(await reader.read()).done) {}
        if (missing.size) {
            throw new Error(`The delta is missing ${[...missing][0]}.`);
        }
        if (packageHash.digest("hex") !== sha256) {
            throw new Error("The delta does not match Discord's SHA-256 digest.");
        }
    } finally {
        await reader.cancel().catch(() => {});
    }
}
