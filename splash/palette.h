// The colors of everything that the mod draws. The theme of Discord has its own in src/desktop/theme/palettes.ts.
#pragma once
#include <string>

struct Palette {
    /** The name in the settings, and the one in the opening animation. */
    const wchar_t *setting;
    const char *word;
    // The background runs from night to sky.
    int night, sky, offerSky, dusk, deep;
    int main, accent, light, pale, text;
    int moon, crater, hand, tick;
    // Switches and text that are off. The selected row is white.
    int off, offKnob, offText, selectedOff, selectedOffText;
    // The band between two pages.
    int shimmerDeep, shimmerMain, shimmerLight, shimmerTint, shimmerGlow, bubble, edge;
};

const Palette palettes[] = {
    {L"p3r",   "P3R",    0x030d33, 0x1450e6, 0x0f49dc, 0x0b36b4, 0x0a3ac2, 0x1a5cff, 0x45d9ff, 0x7eeaff, 0xbdf3ff, 0xcdeeff, 0x9fdcff, 0x7fbdf0, 0x06185e,
     0x0a2a8c, 0x16307a, 0x7f9ad6, 0x5f7fc8, 0x9db4dd, 0x7f8fb5, 0x08249e, 0x1a66ff, 0x45e0ff, 0x7352ff, 0xe699ff, 0x8ccce6, 0xb89eff},
    {L"p4g",   "P4G",    0x171204, 0x946000, 0x8a5a00, 0x6e4700, 0x7d4900, 0xd99000, 0xffe100, 0xfff06b, 0xfff3a0, 0xfff8d0, 0xffe45c, 0xe0b83a, 0x3a2600,
     0x5c3a00, 0x4d3a10, 0xc9b26a, 0xa8904a, 0xd9c48a, 0xa3946a, 0x7a4300, 0xff9d00, 0xffe100, 0xff6a00, 0xfff8c0, 0xe6d98c, 0xffb300},
    {L"p5r",   "P5R",    0x120406, 0xb80018, 0xb00017, 0x850012, 0xa80015, 0xe60020, 0xff2d3f, 0xff98a2, 0xffd0d4, 0xffe4e6, 0xff8a94, 0xe8606c, 0x3d0008,
     0x6b0010, 0x4d141a, 0xc98a8f, 0xb0686f, 0xdba5a9, 0xb5888c, 0x4a0008, 0xe60020, 0xff2d3f, 0x1a0003, 0xffffff, 0xe69aa0, 0xff98a2},
};
const int paletteCount = sizeof(palettes) / sizeof(*palettes);

inline const Palette *palette = palettes;

/** An unknown name keeps the palette. */
inline void choosePalette(const std::wstring &setting) {
    for (const Palette &candidate : palettes) {
        if (setting == candidate.setting) {
            palette = &candidate;
        }
    }
}
