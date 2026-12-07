"""Draws AQUARIA's application icon (M36) and writes Build/Windows/Application.ico.

An original, simple glyph: a fish in a rounded tile of aquarium water, with a plant leaf, sand and
bubbles. It is drawn at 1024 px and reduced to each size the icon holds (16 to 256 px), so it stays
readable in Explorer's list and on the taskbar. Unreal's build takes Build/Windows/Application.ico
for the game's executable (UBT) and the package's starter Aquaria.exe (UAT).

Run from the repository root (needs Pillow):
    python Scripts/Art/MakeIcon.py            # writes Build/Windows/Application.ico
    python Scripts/Art/MakeIcon.py --preview out.png   # also writes a 256 px preview
"""

import argparse
import io
import math
import os
import struct
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter

MASTER = 1024
SIZES = (16, 20, 24, 32, 40, 48, 64, 96, 128, 256)

WATER_TOP = (52, 178, 196)
WATER_BOTTOM = (9, 58, 92)
SAND = (226, 196, 140)
SAND_SHADE = (196, 160, 104)
LEAF = (70, 178, 96)
LEAF_DARK = (38, 128, 70)
FISH_BODY = (255, 138, 61)
FISH_BELLY = (255, 196, 120)
FISH_STRIPE = (86, 226, 240)
FISH_FIN = (236, 98, 44)
EYE_WHITE = (255, 255, 255)
EYE_DARK = (20, 30, 40)


def lerp(a, b, t):
    return tuple(int(round(x + (y - x) * t)) for x, y in zip(a, b))


def rounded_mask(size, radius):
    mask = Image.new("L", (size, size), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, size - 1, size - 1), radius=radius, fill=255)
    return mask


def draw_master():
    s = MASTER
    tile = Image.new("RGBA", (s, s), (0, 0, 0, 0))

    # Water: a vertical gradient.
    water = Image.new("RGBA", (s, s))
    wd = ImageDraw.Draw(water)
    for y in range(s):
        wd.line((0, y, s, y), fill=lerp(WATER_TOP, WATER_BOTTOM, y / (s - 1)) + (255,))
    tile.paste(water, (0, 0))

    d = ImageDraw.Draw(tile)
    # Sand: a gentle mound along the bottom.
    sand = [(0, s)]
    for i in range(0, 101):
        x = s * i / 100
        y = s * 0.84 - math.sin(i / 100 * math.pi) * s * 0.05 + math.sin(i / 100 * math.pi * 3) * s * 0.008
        sand.append((x, y))
    sand.append((s, s))
    d.polygon(sand, fill=SAND + (255,))
    d.polygon([(0, s), (0, s * 0.93), (s, s * 0.9), (s, s)], fill=SAND_SHADE + (255,))

    # A plant: two leaves rising from the sand on the left.
    def leaf(base, tip, width, colour):
        bx, by = base
        tx, ty = tip
        mx, my = (bx + tx) / 2, (by + ty) / 2
        nx, ny = -(ty - by), (tx - bx)
        length = math.hypot(nx, ny)
        nx, ny = nx / length * width, ny / length * width
        points = []
        for i in range(0, 41):
            t = i / 40
            # Quadratic curve on each side of the midrib.
            px = (1 - t) ** 2 * bx + 2 * (1 - t) * t * (mx + nx) + t ** 2 * tx
            py = (1 - t) ** 2 * by + 2 * (1 - t) * t * (my + ny) + t ** 2 * ty
            points.append((px, py))
        for i in range(40, -1, -1):
            t = i / 40
            px = (1 - t) ** 2 * bx + 2 * (1 - t) * t * (mx - nx * 0.35) + t ** 2 * tx
            py = (1 - t) ** 2 * by + 2 * (1 - t) * t * (my - ny * 0.35) + t ** 2 * ty
            points.append((px, py))
        d.polygon(points, fill=colour + (255,))

    leaf((s * 0.17, s * 0.86), (s * 0.08, s * 0.38), s * 0.07, LEAF_DARK)
    leaf((s * 0.19, s * 0.86), (s * 0.27, s * 0.30), s * 0.08, LEAF)

    # The fish: body, tail, fins, a bright stripe, an eye.
    cx, cy = s * 0.55, s * 0.50
    bw, bh = s * 0.25, s * 0.15
    tail = [(cx - bw * 0.85, cy), (cx - bw * 1.55, cy - bh * 0.95), (cx - bw * 1.35, cy), (cx - bw * 1.55, cy + bh * 0.95)]
    d.polygon(tail, fill=FISH_FIN + (255,))
    d.polygon([(cx - bw * 0.15, cy - bh * 0.80), (cx + bw * 0.25, cy - bh * 1.45), (cx + bw * 0.40, cy - bh * 0.75)], fill=FISH_FIN + (255,))
    d.polygon([(cx - bw * 0.05, cy + bh * 0.80), (cx + bw * 0.15, cy + bh * 1.25), (cx + bw * 0.30, cy + bh * 0.80)], fill=FISH_FIN + (255,))
    d.ellipse((cx - bw, cy - bh, cx + bw, cy + bh), fill=FISH_BODY + (255,))
    # Belly: the lower half lighter, clipped to the body.
    body = Image.new("L", (s, s), 0)
    ImageDraw.Draw(body).ellipse((cx - bw, cy - bh, cx + bw, cy + bh), fill=255)
    belly = Image.new("L", (s, s), 0)
    ImageDraw.Draw(belly).ellipse((cx - bw * 0.9, cy + bh * 0.05, cx + bw * 0.95, cy + bh * 1.6), fill=255)
    tile.paste(Image.new("RGBA", (s, s), FISH_BELLY + (255,)), (0, 0), ImageChops.multiply(body, belly))
    stripe = Image.new("L", (s, s), 0)
    ImageDraw.Draw(stripe).rounded_rectangle((cx - bw * 0.95, cy - bh * 0.30, cx + bw * 0.62, cy + bh * 0.02), radius=int(bh * 0.18), fill=255)
    tile.paste(Image.new("RGBA", (s, s), FISH_STRIPE + (255,)), (0, 0), ImageChops.multiply(body, stripe))
    ex, ey, er = cx + bw * 0.55, cy - bh * 0.28, bh * 0.24
    d.ellipse((ex - er, ey - er, ex + er, ey + er), fill=EYE_WHITE + (255,))
    d.ellipse((ex - er * 0.55 + er * 0.15, ey - er * 0.55, ex + er * 0.55 + er * 0.15, ey + er * 0.55), fill=EYE_DARK + (255,))

    # Bubbles rising from the fish's mouth.
    for bx, by, br in ((0.86, 0.36, 0.035), (0.80, 0.24, 0.026), (0.87, 0.14, 0.02)):
        x, y, r = s * bx, s * by, s * br
        d.ellipse((x - r, y - r, x + r, y + r), outline=(235, 250, 255, 230), width=max(2, int(s * 0.009)))

    # The glass: a soft diagonal highlight.
    glow = Image.new("L", (s, s), 0)
    ImageDraw.Draw(glow).polygon([(s * 0.05, 0), (s * 0.30, 0), (0, s * 0.30), (0, s * 0.05)], fill=70)
    glow = glow.filter(ImageFilter.GaussianBlur(s * 0.03))
    tile.paste(Image.new("RGBA", (s, s), (255, 255, 255, 255)), (0, 0), glow)

    # The rounded tile and a thin frame.
    radius = int(s * 0.19)
    out = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    out.paste(tile, (0, 0), rounded_mask(s, radius))
    ImageDraw.Draw(out).rounded_rectangle((0, 0, s - 1, s - 1), radius=radius, outline=(6, 34, 52, 255), width=int(s * 0.022))
    return out


def bmp_entry(image):
    """An icon image as Windows stores it: a 32-bit DIB, bottom-up, height doubled, then its mask."""
    width, height = image.size
    header = struct.pack("<IiiHHIIiiII", 40, width, height * 2, 1, 32, 0, 0, 0, 0, 0, 0)
    flipped = image.transpose(Image.FLIP_TOP_BOTTOM)
    pixels = flipped.tobytes("raw", "BGRA")
    row_bytes = ((width + 31) // 32) * 4
    alpha = flipped.getchannel("A").load()
    mask = bytearray()
    for y in range(height):
        row = bytearray(row_bytes)
        for x in range(width):
            if alpha[x, y] == 0:
                row[x // 8] |= 0x80 >> (x % 8)
        mask += row
    return header + pixels + bytes(mask)


def png_entry(image):
    buffer = io.BytesIO()
    image.save(buffer, format="PNG", optimize=True)
    return buffer.getvalue()


def write_ico(path, images):
    """Writes images (RGBA, square) as an .ico: PNG at 256 px, BMP below, as Windows recommends."""
    payloads = [png_entry(image) if image.size[0] >= 256 else bmp_entry(image) for image in images]
    offset = 6 + 16 * len(images)
    directory = bytearray(struct.pack("<HHH", 0, 1, len(images)))
    for image, payload in zip(images, payloads):
        width, height = image.size
        directory += struct.pack("<BBBBHHII", width % 256, height % 256, 0, 0, 1, 32, len(payload), offset)
        offset += len(payload)
    with open(path, "wb") as out:
        out.write(bytes(directory))
        for payload in payloads:
            out.write(payload)


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", default=os.path.join("Build", "Windows", "Application.ico"))
    parser.add_argument("--preview", help="also write a 256 px PNG preview here")
    args = parser.parse_args(argv)

    master = draw_master()
    images = [master.resize((size, size), Image.LANCZOS) for size in SIZES]
    os.makedirs(os.path.dirname(args.out) or ".", exist_ok=True)
    write_ico(args.out, images)
    if args.preview:
        images[-1].save(args.preview)
    with Image.open(args.out) as check:
        held = sorted(check.info.get("sizes", set()))
    print(f"[AQUARIA] MakeIcon OK: {args.out} holds {', '.join(f'{w}x{h}' for w, h in held)}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
