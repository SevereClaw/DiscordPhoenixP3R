import assert from "node:assert/strict";
import { once } from "node:events";
import { createServer } from "node:http";
import type { AddressInfo } from "node:net";
import { afterEach, beforeEach, test } from "node:test";

import { createStallGuard } from "../scripts/lib/stallGuard.ts";

let server: ReturnType<typeof createServer>;
let url: string;
beforeEach(async () => {
    server = createServer((request, response) => {
        if (request.url === "/silent") {
            return;
        }
        // Sends 10 bytes every 10 ms, and ends after 30 chunks unless it is endless.
        let chunks = 0;
        const timer = setInterval(() => {
            response.write("0123456789");
            if (++chunks === 30 && request.url === "/ends") {
                response.end();
            }
        }, 10);
        response.on("close", () => clearInterval(timer));
    }).listen(0, "127.0.0.1");
    await once(server, "listening");
    url = `http://127.0.0.1:${(server.address() as AddressInfo).port}`;
});
afterEach(() => {
    server.closeAllConnections();
    server.close();
});

async function download(path: string, minimum: number) {
    const guard = createStallGuard(100, minimum);
    const response = await fetch(url + path, { signal: guard.signal });
    let size = 0;
    for await (const chunk of response.body!) {
        guard.count(chunk);
        size += chunk.length;
    }
    guard.stop();
    return size;
}

test("aborts a download that never starts or is too slow", async () => {
    await assert.rejects(download("/silent", 1), /stalled/);
    await assert.rejects(download("/endless", 1000), /stalled/);
});

test("finishes a slow download that keeps moving", async () => {
    assert.equal(await download("/ends", 1), 300);
});
