#!/usr/bin/env python3
"""Generate RGB565 food-menu Pecha, Cheri, and Rare Candy icons (requires Pillow)."""
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
OUTPUT = ROOT / "food_menu_icons.h"
lines = [
    "// Generated from tools/assets/{pecha_berry,cheri_berry,rare_candy}.png by tools/make_food_menu_icons.py.",
    "// Pixel index 0 is transparent; other indices reference the RGB565 palette.",
    "#pragma once",
    "#include <stdint.h>",
]
for name, filename in (("pecha", "pecha_berry.png"),
                       ("cheri", "cheri_berry.png"),
                       ("rare_candy", "rare_candy.png")):
    image = Image.open(ROOT / "tools/assets" / filename).convert("RGBA")
    if image.size != (48, 48):
        raise ValueError(f"{name} icon must be 48x48, got {image.size}")
    if any(alpha not in (0, 255) for *_, alpha in image.getdata()):
        raise ValueError(f"{name} icon transparency must be binary")
    colors = {}
    pixels = []
    for r, g, b, a in image.getdata():
        if a == 0:
            pixels.append(0)
            continue
        rgb565 = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
        if rgb565 not in colors:
            colors[rgb565] = len(colors) + 1
        pixels.append(colors[rgb565])
    if len(colors) > 255:
        raise ValueError(f"{name} icon has too many colors for 8-bit indices")
    label = name.upper()
    lines += [f"static const uint16_t {label}_PALETTE[] = {{", "  0,"]
    lines += [f"  0x{color:04X}," for color in colors]
    lines += ["};", f"static const uint8_t {label}_PIXELS[48][48] = {{"]
    for row in range(48):
        lines.append("  {" + ", ".join(map(str, pixels[row * 48:(row + 1) * 48])) + "},")
    lines += ["};"]
lines.append("")
OUTPUT.write_text("\n".join(lines))
print(f"Wrote {OUTPUT}")
