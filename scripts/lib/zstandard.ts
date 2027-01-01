import { constants, type ZstdOptions, zstdCompressSync, zstdDecompressSync } from "node:zlib";

import type { Codec } from "../../src/desktop/theme/glyphs.ts";

export const zstandard: Codec = {
    compress(data, dictionary) {
        const options: ZstdOptions = {
            dictionary,
            params: { [constants.ZSTD_c_compressionLevel]: 19, [constants.ZSTD_c_dictIDFlag]: 0 }
        };
        return new Uint8Array(zstdCompressSync(data, options));
    },
    decompress(data, dictionary) {
        return new Uint8Array(zstdDecompressSync(data, { dictionary }));
    }
};
