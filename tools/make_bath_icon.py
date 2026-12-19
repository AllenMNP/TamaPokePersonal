#!/usr/bin/env python3
"""Generate RGB565 bath button art from assets/bubbles.png (requires Pillow)."""
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "tools/assets/bubbles.png"
OUTPUT = ROOT / "bath_icon.h"
image = Image.open(SOURCE).convert("RGBA")
if image.size != (48, 48):
    raise ValueError(f"Expected 48x48 canvas with 42px-high art, got {image.size}")
if any(alpha not in (0, 255) for *_, alpha in image.getdata()):
    raise ValueError("Icon transparency must be fully opaque or fully transparent")

colors = {}
pixels = []
for r, g, b, a in image.getdata():
    if not a:
        pixels.append(0)
        continue
    color = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
    if color not in colors:
        colors[color] = len(colors) + 1
    pixels.append(colors[color])
if len(colors) > 255:
    raise ValueError("Too many RGB565 colors for 8-bit indices")

lines = [
    "// Generated from tools/assets/bubbles.png by tools/make_bath_icon.py.",
    "// Index 0 is transparent; remaining pixels use the RGB565 palette below.",
    "#pragma once",
    "#include <stdint.h>",
    "static const uint16_t BATH_PALETTE[] = {",
    "  0,",
]
for color in colors:
    lines.append(f"  0x{color:04X},")
lines += ["};", "static const uint8_t BATH_PIXELS[48][48] = {"]
for row in range(48):
    indices = pixels[row * 48:(row + 1) * 48]
    lines.append("  {" + ", ".join(str(i) for i in indices) + "},")
lines += ["};", ""]
OUTPUT.write_text("\n".join(lines))
print(f"Wrote {OUTPUT} with {len(colors)} RGB565 colors")
