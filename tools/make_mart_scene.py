#!/usr/bin/env python3
"""Convert the Mart scene to a full-screen, aspect-preserving RGB565 image.

Requires Pillow. Crop the source's black margin, scale uniformly to screen
height, then crop the right side rather than stretching the pixel art.
"""
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "tools/assets/mart_source.png"
OUTPUT = ROOT / "mart_scene.h"
WIDTH, HEIGHT = 466, 466
image = Image.open(SOURCE).convert("RGB")
if image.size != (588, 390):
    raise ValueError(f"Unexpected Mart art dimensions: {image.size}")
# Keep the source proportions. Anchoring the left edge retains the register and
# second fridge; shelves on the right are intentionally allowed to be cropped.
image = image.crop((34, 33, 548, 361))
scaled_width = round(image.width * HEIGHT / image.height)
image = image.resize((scaled_width, HEIGHT), Image.Resampling.NEAREST)
image = image.crop((0, 0, WIDTH, HEIGHT))
lines = [
    "// Generated from tools/assets/mart_source.png by tools/make_mart_scene.py.",
    "#pragma once",
    "#include <stdint.h>",
    f"static const int MART_WIDTH = {WIDTH}, MART_HEIGHT = {HEIGHT};",
    f"static const uint16_t MART_PIXELS[{WIDTH * HEIGHT}] = {{",
]
for y in range(HEIGHT):
    row = []
    for x in range(WIDTH):
        r, g, b = image.getpixel((x, y))
        row.append(f"0x{((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3):04X}")
    lines.append("  " + ", ".join(row) + ",")
lines += ["};", ""]
OUTPUT.write_text("\n".join(lines))
print(f"Wrote {OUTPUT}: {WIDTH}x{HEIGHT} RGB565")
