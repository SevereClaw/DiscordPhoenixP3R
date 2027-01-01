export const platforms = { linux: "Linux", osx: "macOS", win: "Windows" };
export const architectures = { x64: "x64", arm64: "ARM64" };

export function isPlatform(value: string): value is keyof typeof platforms {
    return Object.hasOwn(platforms, value);
}

export function isArchitecture(value: string): value is keyof typeof architectures {
    return Object.hasOwn(architectures, value);
}

interface Package {
    host_version: number[];
    package_sha256: string;
    package_size: number;
    url: string;
}

function isPackage(value: Package | undefined): value is Package {
    return (
        Array.isArray(value?.host_version) &&
        value.host_version.length > 0 &&
        value.host_version.every(part => Number.isSafeInteger(part) && part >= 0) &&
        Number.isSafeInteger(value.package_size) &&
        value.package_size > 0 &&
        /^[a-f0-9]{64}$/.test(value.package_sha256) &&
        URL.canParse(value.url)
    );
}

export async function getDesktopPackage(
    platform: keyof typeof platforms,
    arch: keyof typeof architectures,
    signal?: AbortSignal
) {
    const manifest = new URL("https://updates.discord.com/distributions/phoenix/manifests/latest");
    manifest.search = new URLSearchParams({ platform, arch, channel: "development" }).toString();
    const response = await fetch(manifest, { signal });
    if (!response.ok) {
        throw new Error(`Discord's desktop manifest returned HTTP ${response.status}.`);
    }

    const { full, deltas = [] } = (await response.json()) as { full: Package; deltas?: Package[] };
    if (!isPackage(full)) {
        throw new Error("Missing full package in Discord's desktop manifest.");
    }

    const version = full.host_version.join(".");
    const base = `https://development.dl2.discordapp.net/distro/phoenix/development/${platform}/${arch}/${version}`;
    const url = new URL(full.url);
    if (url.origin + url.pathname !== `${base}/full.distro`) {
        throw new Error("Unexpected desktop package URL in Discord's manifest.");
    }

    return {
        url,
        sha256: full.package_sha256,
        size: full.package_size,
        version,
        /** Smaller packages that update another version to this one. */
        deltas: deltas.filter(isPackage).flatMap(delta => {
            const from = delta.host_version.join(".");
            const url = new URL(delta.url);
            const expected = url.origin + url.pathname === `${base}/from/${from}`;
            return expected ? [{ url, sha256: delta.package_sha256, size: delta.package_size, from }] : [];
        }),
        filename: `discord-phoenix-${version}-${platform}-${arch}.zip`
    };
}

export async function downloadDesktopPackage(
    { url, sha256, size }: { url: URL; sha256: string; size: number },
    signal?: AbortSignal
) {
    const download = await fetch(url, { signal, redirect: "manual" });
    if (download.status !== 200 || !download.body) {
        throw new Error(`Discord's desktop package returned HTTP ${download.status}.`);
    }
    const length = download.headers.get("content-length");
    if (length !== null && Number(length) !== size) {
        await download.body.cancel();
        throw new Error("Discord's desktop package size differs from its manifest.");
    }
    return {
        body: download.body,
        sha256,
        size
    };
}

export async function downloadDesktop(
    platform: keyof typeof platforms,
    arch: keyof typeof architectures,
    signal?: AbortSignal
) {
    const desktopPackage = await getDesktopPackage(platform, arch, signal);
    return { ...(await downloadDesktopPackage(desktopPackage, signal)), filename: desktopPackage.filename };
}
