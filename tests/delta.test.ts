import assert from "node:assert/strict";
import { test } from "node:test";

import { applyBsdiff } from "../scripts/lib/reuse.ts";

/** One step of a patch: bytes to add to the old file, new bytes, and how far to move in the old file. */
function step(added: number[], inserted: number[], seek: number) {
    const control = Buffer.alloc(24);
    control.writeBigUInt64LE(BigInt(added.length), 0);
    control.writeBigUInt64LE(BigInt(inserted.length), 8);
    control.writeBigUInt64LE(BigInt(Math.abs(seek)) | (seek < 0 ? 1n << 63n : 0n), 16);
    return Buffer.concat([control, Buffer.from(added), Buffer.from(inserted)]);
}

async function apply(old: number[], patch: Buffer, size = patch.length) {
    let position = 0;
    const readPatch = async (length: number) => new Uint8Array(patch.subarray(position, (position += length)));
    const parts = [];
    for await (const part of applyBsdiff(readPatch, size, Uint8Array.from(old))) {
        parts.push(part);
    }
    return [...Buffer.concat(parts)];
}

test("applies a delta that adds, inserts and moves back", async () => {
    const patch = Buffer.concat([step([0, 1, 255], [9, 9], -2), step([0, 0, 0], [], 0), step([], [7], 0)]);
    assert.deepEqual(await apply([10, 20, 30, 40], patch), [10, 21, 29, 9, 9, 20, 30, 40, 7]);
});

test("rejects a delta that leaves its file or the old one", async () => {
    const patch = step([0, 0], [1, 2, 3], 0);
    await assert.rejects(apply([1, 2], patch, patch.length - 1), /Invalid delta/);
    await assert.rejects(apply([1], patch), /Invalid delta/);
});
