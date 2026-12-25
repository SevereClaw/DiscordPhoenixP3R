type Rgb = [number, number, number];

/** The built-in Discord theme that Persona 3 Reload replaces. */
export const replacedTheme = "midnight";

// Lightness of a neutral Discord color → the matching step between Dark Hour navy and white.
const neutrals: [number, string][] = [
    [0, "#030d33"],
    [0.045, "#081b57"],
    [0.075, "#0b2470"],
    [0.1, "#0c287c"],
    [0.18, "#12389c"],
    [0.27, "#1f4bb5"],
    [0.37, "#3a6ac8"],
    [0.52, "#86ade6"],
    [0.61, "#9cc6f2"],
    [0.83, "#dcf1ff"],
    [1, "#ffffff"]
];

// Lightness of a blurple Discord color → the matching step of the menu blue and cyan.
const accents: [number, string][] = [
    [0, "#020824"],
    [0.3, "#06288f"],
    [0.45, "#0a3ac2"],
    [0.5, "#0f49dc"],
    [0.65, "#1a5cff"],
    [0.68, "#45d9ff"],
    [0.8, "#7eeaff"],
    [1, "#ffffff"]
];

const overrides: Record<string, string> = {
    "app-frame-background": "#020824ff",
    "background-base-lowest": "#020824ff",
    "background-base-lower": "#030d33ff",
    "background-base-low": "#051344ff",
    "interactive-background-selected": "#1a5cff8c",
    "interactive-background-hover": "#45d9ff24",
    "interactive-text-active": "#ffffffff",
    "interactive-text-hover": "#ffffffff",
    "text-strong": "#ffffffff",
    "text-link": "#5fe6ffff",
    "icon-link": "#5fe6ffff",
    "border-focus": "#5fe6ffff",
    "input-border-active": "#5fe6ffff",
    "mention-foreground": "#8df0ffff",
    "mention-background": "#1a5cff66",
    "scrollbar-auto-thumb": "#2f7dffff",
    "scrollbar-auto-scrollbar-color-thumb": "#2f7dffff",
    "scrollbar-thin-thumb": "#2f7dffff"
};

// Colors with a meaning of their own: terminal and chart palettes, Nitro, quests, and text over images.
const untouched =
    /^(ansi|chart|chip|expressive-gradient|quest-home|collectibles|nitro|premium|badge-(epic|mythic|premium|rare)|profile-gradient|hexagon|steam|global-banner|creator|content-inventory|redesign-button-premium|background-tile|text-overlay|icon-overlay|control-overlay)-|^(black|white)$/;

function parse(hex: string): Rgb {
    return [1, 3, 5].map(offset => parseInt(hex.slice(offset, offset + 2), 16)) as Rgb;
}

function hex(value: number) {
    return Math.round(value).toString(16).padStart(2, "0");
}

function interpolate(stops: [number, string][], position: number) {
    const next = Math.max(
        1,
        stops.findIndex(([stop]) => stop >= position)
    );
    const [start, from] = stops[next - 1];
    const [end, to] = stops[next];
    const amount = (position - start) / (end - start);
    const target = parse(to);
    return `#${parse(from)
        .map((channel, index) => hex(channel + (target[index] - channel) * amount))
        .join("")}`;
}

/** Maps a Discord color token (#rrggbbaa) to its Persona 3 Reload color. */
export function persona3r(name: string, color: string) {
    if (Object.hasOwn(overrides, name)) {
        return overrides[name];
    }
    if (untouched.test(name)) {
        return color;
    }

    const [red, green, blue] = parse(color);
    const alpha = color.slice(7);
    const max = Math.max(red, green, blue);
    const min = Math.min(red, green, blue);
    const chroma = max - min;
    const lightness = (max + min) / 510;
    if (chroma <= 16) {
        // Translucent grays are overlays and borders, which look best as a cyan tint.
        const overlay = alpha !== "ff" && lightness > 0.3 && lightness < 0.9;
        return (overlay ? "#5cc8ff" : interpolate(neutrals, lightness)) + alpha;
    }

    const hue = max === blue ? 240 + (60 * (red - green)) / chroma : -1;
    return hue >= 226 && hue <= 246 ? interpolate(accents, lightness) + alpha : color;
}
