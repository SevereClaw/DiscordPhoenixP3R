type Rgb = [number, number, number];

/** The built-in Discord theme that the palettes replace. */
export const replacedTheme = "midnight";

// Lightness of a neutral Discord color → the matching step between the night of the palette and white.
const neutralStops = [0, 0.045, 0.075, 0.1, 0.18, 0.27, 0.37, 0.52, 0.61, 0.83, 1];

// Lightness of a blurple Discord color → the matching step of the main color and the accent.
const accentStops = [0, 0.3, 0.45, 0.5, 0.65, 0.68, 0.8, 1];

interface Palette {
    /** One color for each of `neutralStops`. */
    neutrals: string[];
    /** One color for each of `accentStops`. */
    accents: string[];
    /** Translucent overlays and borders. */
    tint: string;
    deepest: string;
    base: string;
    raised: string;
    /** Selections, and buttons under white text. */
    main: string;
    mainPressed: string;
    /** Main buttons with `onAccent` as their text. */
    accent: string;
    accentLight: string;
    accentPressed: string;
    onAccent: string;
    /** Text on a white button under the cursor. */
    onWhite: string;
    border: string;
    link: string;
    mention: string;
    scrollbar: string;
}

export const palettes = {
    p3r: {
        neutrals: "#030d33 #081b57 #0b2470 #0c287c #12389c #1f4bb5 #3a6ac8 #86ade6 #9cc6f2 #dcf1ff #ffffff".split(" "),
        accents: "#020824 #06288f #0a3ac2 #0f49dc #1a5cff #45d9ff #7eeaff #ffffff".split(" "),
        tint: "#5cc8ff",
        deepest: "#020824",
        base: "#030d33",
        raised: "#051344",
        main: "#1a5cff",
        mainPressed: "#0f49dc",
        accent: "#45d9ff",
        accentLight: "#7eeaff",
        accentPressed: "#a5f0ff",
        onAccent: "#030d33",
        onWhite: "#0a2a8c",
        border: "#bdf3ff",
        link: "#5fe6ff",
        mention: "#8df0ff",
        scrollbar: "#2f7dff"
    },
    p4g: {
        neutrals: "#171204 #2a2108 #352a0b #3c300d #57461a #7a6427 #9c8338 #c9b26a #dbc884 #f7eec8 #ffffff".split(" "),
        accents: "#0d0a02 #4a2c00 #6e4200 #855000 #9c5c00 #ffe100 #fff06b #ffffff".split(" "),
        tint: "#ffd84d",
        deepest: "#0d0a02",
        base: "#171204",
        raised: "#1f1906",
        main: "#9c5c00",
        mainPressed: "#7d4900",
        accent: "#ffe100",
        accentLight: "#fff06b",
        accentPressed: "#fff6a8",
        onAccent: "#171204",
        onWhite: "#5c3a00",
        border: "#fff3a0",
        link: "#ffdf4d",
        mention: "#ffe97a",
        scrollbar: "#d9a300"
    },
    p5r: {
        neutrals: "#120406 #240a0d #2e0d11 #340f13 #4d181e #6b242b #8f3a42 #c98a8f #dba5a9 #f9e4e6 #ffffff".split(" "),
        accents: "#080003 #5c000c #8c0012 #b00017 #d4001a #ff5263 #ff98a2 #ffffff".split(" "),
        tint: "#ff8a94",
        deepest: "#080003",
        base: "#120406",
        raised: "#190609",
        main: "#d4001a",
        mainPressed: "#a80015",
        accent: "#e60020",
        accentLight: "#ff2d3f",
        accentPressed: "#a80015",
        onAccent: "#ffffff",
        onWhite: "#a80015",
        border: "#ffd0d4",
        link: "#ff7480",
        mention: "#ffa3ab",
        scrollbar: "#c8102e"
    }
} satisfies Record<string, Palette>;

export type PaletteName = keyof typeof palettes;

export function isPalette(name: string): name is PaletteName {
    return Object.hasOwn(palettes, name);
}

const overrides = (palette: Palette): Record<string, string> => ({
    "app-frame-background": `${palette.deepest}ff`,
    "background-base-lowest": `${palette.deepest}ff`,
    "background-base-lower": `${palette.base}ff`,
    "background-base-low": `${palette.raised}ff`,
    "interactive-background-selected": `${palette.main}8c`,
    "interactive-background-hover": `${palette.accent}24`,
    "interactive-text-active": "#ffffffff",
    "interactive-text-hover": "#ffffffff",
    "text-strong": "#ffffffff",
    "text-link": `${palette.link}ff`,
    "icon-link": `${palette.link}ff`,
    "border-focus": `${palette.link}ff`,
    "input-border-active": `${palette.link}ff`,
    "mention-foreground": `${palette.mention}ff`,
    "mention-background": `${palette.main}66`,
    // Buttons follow the menus of the games: bright, and white under the cursor.
    "control-primary-background-default": `${palette.accent}ff`,
    "control-primary-background-hover": "#ffffffff",
    "control-primary-background-active": `${palette.accentPressed}ff`,
    "control-primary-border-default": `${palette.border}ff`,
    "control-primary-border-hover": `${palette.accent}ff`,
    "control-primary-border-active": `${palette.accent}ff`,
    "control-primary-text-default": `${palette.onAccent}ff`,
    "control-primary-text-hover": `${palette.onWhite}ff`,
    "control-primary-text-active": `${palette.onAccent}ff`,
    "control-primary-icon-default": `${palette.onAccent}ff`,
    "control-primary-icon-hover": `${palette.onWhite}ff`,
    "control-primary-icon-active": `${palette.onAccent}ff`,
    "control-secondary-background-default": `${palette.main}40`,
    "control-secondary-background-hover": `${palette.main}ff`,
    "control-secondary-background-active": `${palette.mainPressed}ff`,
    "control-secondary-border-default": `${palette.accent}b3`,
    "control-secondary-border-hover": `${palette.border}ff`,
    "control-secondary-border-active": `${palette.border}ff`,
    "control-icon-only-background-hover": `${palette.main}99`,
    "control-icon-only-background-active": `${palette.main}cc`,
    "chat-input-send-button-active-background": `${palette.accent}ff`,
    "chat-input-send-button-icon-active-tint": `${palette.onAccent}ff`,
    "checkbox-background-selected-default": `${palette.accent}ff`,
    "checkbox-background-selected-hover": `${palette.accentLight}ff`,
    "checkbox-icon-active": `${palette.onAccent}ff`,
    "radio-background-selected-default": `${palette.accent}ff`,
    "radio-background-selected-hover": `${palette.accentLight}ff`,
    "radio-foreground-active": `${palette.onAccent}ff`,
    "scrollbar-auto-thumb": `${palette.scrollbar}ff`,
    "scrollbar-auto-scrollbar-color-thumb": `${palette.scrollbar}ff`,
    "scrollbar-thin-thumb": `${palette.scrollbar}ff`
});

// Colors with a meaning of their own: terminal and chart palettes, Nitro, quests, and text over images.
const untouched =
    /^(ansi|chart|chip|expressive-gradient|quest-home|collectibles|nitro|premium|badge-(epic|mythic|premium|rare)|profile-gradient|hexagon|steam|global-banner|creator|content-inventory|redesign-button-premium|background-tile|text-overlay|icon-overlay|control-overlay)-|^(black|white)$/;

function parse(hex: string): Rgb {
    return [1, 3, 5].map(offset => parseInt(hex.slice(offset, offset + 2), 16)) as Rgb;
}

function hex(value: number) {
    return Math.round(value).toString(16).padStart(2, "0");
}

function interpolate(stops: number[], colors: string[], position: number) {
    const next = Math.max(
        1,
        stops.findIndex(stop => stop >= position)
    );
    const amount = (position - stops[next - 1]) / (stops[next] - stops[next - 1]);
    const target = parse(colors[next]);
    return `#${parse(colors[next - 1])
        .map((channel, index) => hex(channel + (target[index] - channel) * amount))
        .join("")}`;
}

/** Returns a function that maps a Discord color token (#rrggbbaa) to its color in the palette. */
export function createRecolor(name: PaletteName) {
    const palette: Palette = palettes[name];
    const fixed = overrides(palette);
    return (token: string, color: string) => {
        if (Object.hasOwn(fixed, token)) {
            return fixed[token];
        }
        if (untouched.test(token)) {
            return color;
        }

        const [red, green, blue] = parse(color);
        const alpha = color.slice(7);
        const max = Math.max(red, green, blue);
        const min = Math.min(red, green, blue);
        const chroma = max - min;
        const lightness = (max + min) / 510;
        if (chroma <= 16) {
            // Translucent grays are overlays and borders, which look best as a tint.
            const overlay = alpha !== "ff" && lightness > 0.3 && lightness < 0.9;
            return (overlay ? palette.tint : interpolate(neutralStops, palette.neutrals, lightness)) + alpha;
        }

        const hue = max === blue ? 240 + (60 * (red - green)) / chroma : -1;
        return hue >= 226 && hue <= 246 ? interpolate(accentStops, palette.accents, lightness) + alpha : color;
    };
}
