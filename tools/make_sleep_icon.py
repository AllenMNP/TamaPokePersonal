#!/usr/bin/env python3
"""Generate the 48x48 RGB565 sleep button icon from assets/sleep_moon.png.

Requires Pillow: python3 -m pip install Pillow
"""
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "tools/assets/sleep_moon.png"
OUTPUT = ROOT / "sleep_icon.h"
image = Image.open(SOURCE).convert("RGBA")
if image.size != (48, 48):
    raise ValueError(f"Expected 48x48 sleep image, got {image.size}")
# Keep the source art intact, but center a smaller version in the 48x48 button canvas.
icon_size = 42
smaller = image.resize((icon_size, icon_size), Image.Resampling.NEAREST)
image = Image.new("RGBA", (48, 48), (0, 0, 0, 0))
image.alpha_composite(smaller, ((48 - icon_size) // 2, (48 - icon_size) // 2))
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
    raise ValueError("Icon has too many RGB565 colors for 8-bit indices")

lines = [
    "// Generated from tools/assets/sleep_moon.png by tools/make_sleep_icon.py.",
    "// Index 0 is transparent; all other pixels use the RGB565 palette below.",
    "#pragma once",
    "#include <stdint.h>",
    "static const uint16_t SLEEP_PALETTE[] = {",
    "  0,",
]
for color in colors:
    lines.append(f"  0x{color:04X},")
lines += ["};", "static const uint8_t SLEEP_PIXELS[48][48] = {"]
for row in range(48):
    indices = pixels[row * 48:(row + 1) * 48]
    lines.append("  {" + ", ".join(str(i) for i in indices) + "},")
lines += ["};", ""]
OUTPUT.write_text("\n".join(lines))
print(f"Wrote {OUTPUT} with {len(colors)} RGB565 colors")
