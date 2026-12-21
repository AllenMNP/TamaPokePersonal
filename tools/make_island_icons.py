#!/usr/bin/env python3
"""Crop edge-connected water and build seven RGB565 Gather island images.

Requires Pillow. Input PNGs are kept in tools/assets; previews and the header
are reproducible. All seven islands use the same 210x210 transparent canvas.
"""
from collections import deque
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
ASSETS = ROOT / "tools/assets"
NAMES = ("greengrass", "beach", "canyon", "city", "lake", "snow", "mountain")
SIZE = 210


def island_image(name):
    source = "snow_island_source.png" if name == "snow" else f"{name}_source.png"
    im = Image.open(ASSETS / source).convert("RGB")
    if im.size != (300, 300):
        raise ValueError(f"Unexpected {name} size: {im.size}")
    w, h = im.size
    pixels = im.load()
    water = bytearray(w * h)
    queue = deque()

    def is_water(x, y):
        r, g, b = pixels[x, y]
        if name == "lake":
            # The lake's turquoise trees are also blue. Restrict removal to
            # the pale sky/water palette rather than erasing tree foliage.
            return ((55 <= r <= 135 and g >= 208 and b >= 225)
                    or (y < 85 and r >= 140 and g >= 225 and b >= 225)
                    or (y > 250 and b > g + 12 and b > r + 35 and g > 125))
        return b > r + 35 and b > g + 8 and g > 125

    for x in range(w):
        for y in (0, h - 1):
            if is_water(x, y):
                water[y * w + x] = 1
                queue.append((x, y))
    for y in range(h):
        for x in (0, w - 1):
            if is_water(x, y):
                water[y * w + x] = 1
                queue.append((x, y))
    while queue:
        x, y = queue.popleft()
        for nx, ny in ((x-1, y), (x+1, y), (x, y-1), (x, y+1)):
            if 0 <= nx < w and 0 <= ny < h:
                pos = ny * w + nx
                if not water[pos] and is_water(nx, ny):
                    water[pos] = 1
                    queue.append((nx, ny))

    # Retain only land connected to the island's center (not stray edge debris).
    land = bytearray(w * h)
    queue = deque([(150, 150)])
    land[150 * w + 150] = 1
    if water[150 * w + 150]:
        raise ValueError(f"Island center classified as water: {name}")
    while queue:
        x, y = queue.popleft()
        for nx, ny in ((x-1, y), (x+1, y), (x, y-1), (x, y+1)):
            if 0 <= nx < w and 0 <= ny < h:
                pos = ny * w + nx
                if not land[pos] and not water[pos]:
                    land[pos] = 1
                    queue.append((nx, ny))
    # Tree canopies enclose pockets of sky that edge flood-fill cannot reach.
    # Limit this colour key to the requested upper background regions so the
    # beach shoreline, Grasslands mountain, and other islands remain intact.
    if name in ("beach", "greengrass"):
        for y in range(135 if name == "beach" else 125):
            for x in range(w):
                if name == "greengrass" and x < 240:
                    continue
                r, g, b = pixels[x, y]
                if b > r + 35 and b > g + 12 and g > 125:
                    land[y * w + x] = 0
    # Follow each island's *upper* land-to-pedestal seam, not an approximate
    # shared ellipse. Points were traced on the original 300x300 images (the
    # red-circled white rim starts here). Snow already has no visible base.
    seams = {
        "greengrass": [(0, 193), (25, 216), (50, 239), (75, 252), (100, 260),
                       (125, 265), (150, 266), (175, 265), (200, 261),
                       (225, 254), (250, 241), (275, 219), (299, 193)],
        "beach": [(0, 175), (25, 202), (50, 227), (75, 240), (100, 248),
                  (125, 252), (150, 254), (175, 253), (200, 248),
                  (225, 240), (250, 228), (275, 202), (299, 175)],
        "canyon": [(0, 179), (25, 199), (50, 217), (75, 231), (100, 240),
                   (125, 244), (150, 245), (175, 244), (200, 239),
                   (225, 230), (250, 215), (275, 198), (299, 179)],
        "city": [(0, 188), (25, 214), (50, 234), (75, 249), (100, 258),
                 (125, 263), (150, 265), (175, 263), (200, 259),
                 (225, 250), (250, 236), (275, 215), (299, 188)],
        "lake": [(0, 195), (25, 219), (50, 242), (75, 255), (100, 264),
                 (125, 267), (150, 270), (175, 269), (200, 265),
                 (225, 257), (250, 245), (275, 225), (299, 195)],
        "mountain": [(0, 185), (25, 212), (50, 237), (75, 250), (100, 258),
                     (125, 263), (150, 265), (175, 263), (200, 259),
                     (225, 251), (250, 239), (275, 217), (299, 185)],
    }
    if name in seams:
        points = seams[name]
        for left, right in zip(points, points[1:]):
            x0, y0 = left
            x1, y1 = right
            for x in range(x0, x1):
                # The traced points mark the pale pedestal. Its dark/brown
                # outline begins about three pixels above that boundary; trim
                # it too, retaining the natural land colour immediately above.
                cutoff = round(y0 + (y1 - y0) * (x - x0) / (x1 - x0)) - 3
                for y in range(cutoff, h):
                    land[y * w + x] = 0
        for y in range(points[-1][1] - 3, h):
            land[y * w + points[-1][0]] = 0
    image = im.convert("RGBA")
    image.putalpha(Image.frombytes("L", (w, h), bytes(255 if v else 0 for v in land)))
    box = image.getchannel("A").getbbox()
    if not box:
        raise ValueError(f"Empty island: {name}")
    image = image.crop(box)
    image.thumbnail((SIZE, SIZE), Image.Resampling.NEAREST)
    canvas = Image.new("RGBA", (SIZE, SIZE))
    canvas.alpha_composite(image, ((SIZE-image.width)//2, (SIZE-image.height)//2))
    canvas.save(ASSETS / f"{name}_island.png")
    return canvas


lines = ["// Generated by tools/make_island_icons.py. First 7 Gather islands.",
         "#pragma once", "#include <stdint.h>",
         f"#define GATHER_ISLAND_COUNT {len(NAMES)}",
         f"#define GATHER_ISLAND_SIZE {SIZE}",
         f"static const uint16_t GATHER_ISLAND_PIXELS[{len(NAMES)}][{SIZE * SIZE}] = {{"]
for name in NAMES:
    image = island_image(name)
    lines.append("  {")
    for y in range(SIZE):
        values = []
        for x in range(SIZE):
            r, g, b, a = image.getpixel((x, y))
            color = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
            values.append(f"0x{(color or 1) if a > 127 else 0:04X}")
        lines.append("    " + ", ".join(values) + ",")
    lines.append("  },")
    print(f"Cropped {name}")
lines += ["};", ""]
(ROOT / "island_icons.h").write_text("\n".join(lines))
