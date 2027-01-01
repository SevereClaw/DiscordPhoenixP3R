"""Draws every icon of the mod. Needs Pillow. Usage: python3 installer/icons.py"""
import base64
import io
import re
import struct
import zlib
from pathlib import Path

from PIL import Image, ImageDraw

repository = Path(__file__).resolve().parent.parent
theme = repository / "src/desktop/theme"
# Night, main color, accent, moon, hands.
palettes = {
    "p3r": ("#030d33", "#1a5cff", "#45d9ff", "#c9ecff", "#06185e"),
    "p4g": ("#2a1d00", "#d99000", "#ffe100", "#fff3b0", "#3a2600"),
    "p5r": ("#1c0206", "#e60020", "#ff5263", "#ffdde0", "#3d0008"),
}
icon_sizes = [16, 20, 24, 32, 40, 48, 64, 128, 256]
# Discord's app.ico holds these as bitmaps.
app_sizes = [16, 32, 48, 256]


def rgb(color):
    return tuple(int(color[i : i + 2], 16) for i in (1, 3, 5))


def draw(size, colors, menu=False, unread=False):
    night, main, accent, moon, hands = map(rgb, colors)
    scale = max(4, 1024 // size)
    unit = size * scale / 256
    full = size * scale
    small = size < 40

    def points(*values):
        return [(x * unit, y * unit) for x, y in values]

    # Everything leans like the cards.
    def slab(left, right, top, bottom):
        lean = 0.18
        return points((left - lean * top, top), (right - lean * top, top), (right - lean * bottom, bottom), (left - lean * bottom, bottom))

    # Turned in a larger picture, whose empty corners stay outside.
    edge = full // 4
    gradient = Image.linear_gradient("L").resize((full * 3 // 2, full * 3 // 2)).rotate(45, resample=Image.BICUBIC).crop((edge, edge, edge + full, edge + full))
    picture = Image.composite(Image.new("RGB", (full, full), main), Image.new("RGB", (full, full), night), gradient)
    pen = ImageDraw.Draw(picture)

    def disc(x, y, radius, color):
        pen.ellipse([(x - radius) * unit, (y - radius) * unit, (x + radius) * unit, (y + radius) * unit], fill=color)

    if menu:
        for row, color in enumerate([(255, 255, 255), accent, (255, 255, 255)]):
            top = 62 + row * 50
            pen.polygon(slab(92, 214 if row != 1 else 180, top, top + (30 if small else 26)), fill=color)
    else:
        pen.polygon(slab(0, 300, 190, 214), fill=accent)
        if not small:
            pen.polygon(slab(150, 300, 222, 230), fill=(255, 255, 255))
        x, y, radius = 130, 112, 84 if small else 76
        if not small:
            disc(x, y, radius + 12, tuple((a + b) // 2 for a, b in zip(main, accent)))
        disc(x, y, radius, moon)
        if size >= 48:
            for dx, dy, r in ((-36, -26, 11), (34, 36, 14), (-22, 40, 8)):
                disc(x + dx, y + dy, r, tuple((a * 2 + b) // 3 for a, b in zip(moon, accent)))
        width = 26 if size < 24 else 20 if small else 14
        for dx, dy in ((0, -56), (40, 24)):
            pen.line(points((x, y), (x + dx, y + dy)), fill=hands, width=round(width * unit))
            disc(x + dx, y + dy, width / 2, hands)
        disc(x, y, width / 2, hands)
    pen.polygon(slab(0, 74 if small else 70, 0, 256), fill=accent)

    shape = Image.new("L", (full, full), 0)
    ImageDraw.Draw(shape).polygon(slab(56, 252, 12, 244), fill=255)
    picture.putalpha(shape)
    if unread:
        badge = ImageDraw.Draw(picture)
        for radius, color in ((66, (255, 255, 255, 255)), (50, (242, 63, 67, 255))):
            badge.ellipse([(188 - radius) * unit, (188 - radius) * unit, (188 + radius) * unit, (188 + radius) * unit], fill=color)
    return picture.convert("RGBa").resize((size, size), Image.BOX).convert("RGBA")


def bitmap(picture):
    size = picture.width
    rows = picture.transpose(Image.FLIP_TOP_BOTTOM)
    red, green, blue, alpha = rows.split()
    pixels = Image.merge("RGBA", (blue, green, red, alpha)).tobytes()
    mask = bytearray()
    for y in range(size):
        bits = "".join("0" if rows.getpixel((x, y))[3] else "1" for x in range(size))
        bits = bits.ljust((size + 31) // 32 * 32, "0")
        mask += int(bits, 2).to_bytes(len(bits) // 8, "big")
    return struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0, len(pixels) + len(mask), 0, 0, 0, 0) + pixels + bytes(mask)


def png(picture):
    output = io.BytesIO()
    picture.save(output, "PNG", optimize=True)
    return output.getvalue()


def ico(pictures, packed):
    header, body = struct.pack("<HHH", 0, 1, len(pictures)), b""
    for picture in pictures:
        content = png(picture) if picture.width >= packed else bitmap(picture)
        header += struct.pack("<BBBBHHII", picture.width % 256, picture.width % 256, 0, 0, 1, 32, len(content), 6 + 16 * len(pictures) + len(body))
        body += content
    return header + body


def chunk(kind, content):
    return struct.pack(">I", len(content)) + kind + content + struct.pack(">I", zlib.crc32(kind + content))


def tray_picture(picture, length):
    """Returns an indexed PNG of exactly `length` bytes, which a private chunk fills up."""
    for count in range(128, 3, -4):
        indexed = picture.quantize(count, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE)
        used = sorted({index for _, index in indexed.getcolors()}, key=lambda index: indexed.palette.palette[index * 4 + 3])
        position = {index: place for place, index in enumerate(used)}
        entries = [indexed.palette.palette[index * 4 : index * 4 + 4] for index in used]
        pixels = [position[index] for index in indexed.tobytes()]
        size = picture.width
        rows = b"".join(b"\0" + bytes(pixels[y * size : (y + 1) * size]) for y in range(size))
        result = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 3, 0, 0, 0))
        result += chunk(b"PLTE", b"".join(entry[:3] for entry in entries))
        result += chunk(b"tRNS", bytes(entry[3] for entry in entries if entry[3] < 255)) + chunk(b"IDAT", zlib.compress(rows, 9))
        rest = length - len(result) - 12
        if rest == 0 or rest >= 12:
            return result + (chunk(b"piDd", bytes(rest - 12)) if rest else b"") + chunk(b"IEND", b"")
    raise ValueError(f"{picture.width} pixels do not fit into {length} bytes")


def encode(content):
    return base64.b64encode(zlib.compress(content, 9)).decode()


def main():
    tray_source = (theme / "trayData.ts").read_text()
    sizes = [(int(width), int(length)) for width, length in re.findall(r"\[(\d+), (\d+), \"", tray_source)]
    app_icons, trays = {}, {}
    for name, colors in palettes.items():
        (repository / f"installer/icons/{name}.ico").write_bytes(ico([draw(size, colors) for size in icon_sizes], 64))
        (repository / f"installer/icons/{name}-menu.ico").write_bytes(ico([draw(size, colors, menu=True) for size in icon_sizes[:7]], 64))
        app_icons[name] = encode(ico([draw(size, colors) for size in app_sizes], 999))
        half = len(sizes) // 2
        trays[name] = encode(b"".join(tray_picture(draw(width, colors, unread=index >= half), length) for index, (width, length) in enumerate(sizes)))

    def record(values):
        return "{\n" + ",\n".join(f'    {name}: "{value}"' for name, value in values.items()) + "\n};\n"

    (theme / "iconData.ts").write_text(
        "/** Made by installer/icons.py: app.ico in Discord's format for each palette, as zlib and Base64. */\nexport const iconData = " + record(app_icons)
    )
    start = tray_source.index("/** Their replacements")
    (theme / "trayData.ts").write_text(
        tray_source[:start]
        + "/** Their replacements for each palette, made by installer/icons.py in the same order and with the same lengths, as zlib and Base64. */\nexport const trayData = "
        + record(trays)
    )


if __name__ == "__main__":
    main()
