/** Aborts a download that receives fewer than `minimum` bytes in an interval, including one that never starts. */
export function createStallGuard(interval = 30_000, minimum = 256 * 1024) {
    const controller = new AbortController();
    let received = 0;
    const timer = setInterval(() => {
        if (received < minimum) {
            controller.abort(new Error("The download from Discord's server stalled. Check your internet connection."));
        }
        received = 0;
    }, interval);
    timer.unref();

    return {
        signal: controller.signal,
        count(chunk: Uint8Array) {
            received += chunk.length;
        },
        stop: () => clearInterval(timer)
    };
}
