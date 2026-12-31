import { spawn } from "node:child_process";
import { once } from "node:events";
import { setTimeout as delay } from "node:timers/promises";

/** A program can also close without a crash, for example when it is already open. */
export type StartResult = "running" | "closed" | "crashed";

/** Starts a program that outlives this one, and watches it for `watch` milliseconds. */
export async function startProgram(file: string, args: string[], cwd: string, watch = 0): Promise<StartResult> {
    const program = spawn(file, args, { cwd, detached: true, stdio: "ignore" });
    const exit = once(program, "exit").then(([code]) => (code === 0 ? "closed" : "crashed"));
    exit.catch(() => {});
    await once(program, "spawn");
    program.unref();
    if (!watch) {
        return "running";
    }
    const timer = new AbortController();
    try {
        return await Promise.race([exit, delay(watch, "running" as const, { signal: timer.signal })]);
    } finally {
        timer.abort();
    }
}
