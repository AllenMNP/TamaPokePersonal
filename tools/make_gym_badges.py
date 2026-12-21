#!/usr/bin/env python3
"""Crop the first 3 rows (8 badges each) from assets/gym_badges.webp.

Requires Pillow. Run from the repo root with a Python environment containing Pillow.
The original atlas and individually cropped transparent PNGs are kept as source
assets; the generated RGB565 header is used by the firmware.
"""
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "tools/assets/gym_badges.webp"
OUTPUT = ROOT / "gym_badges.h"
CROPS = ROOT / "tools/assets/gym_badges"
SIZE = 40

atlas = Image.open(SOURCE).convert("RGBA")
if atlas.size != (692, 484):
    raise ValueError(f"Unexpected badge atlas dimensions: {atlas.size}")
CROPS.mkdir(parents=True, exist_ok=True)
lines = [
    "// Generated from tools/assets/gym_badges.webp by tools/make_gym_badges.py.",
    "// First 3 rows: Kanto, Johto, Hoenn; 8 badges each.",
    "// 0 = transparent; near-black opaque pixels use 0x0001.",
    "#pragma once",
    "#include <stdint.h>",
    f"#define GYM_BADGE_SIZE {SIZE}",
    f"static const uint16_t GYM_BADGES[3][8][{SIZE}][{SIZE}] = {{",
]
for gen in range(3):
    lines.append("  {")
    for badge in range(8):
        # The 68px-wide cells start at x=136; the row 3 art reaches y=204.
        cell = atlas.crop((136 + 68 * badge, 68 * gen, 204 + 68 * badge, 68 * (gen + 1)))
        box = cell.getchannel("A").point(lambda a: 255 if a >= 128 else 0).getbbox()
        if box is None:
            raise ValueError(f"Empty badge {gen + 1}/{badge + 1}")
        art = cell.crop(box)
        # Keep pixel-art edges sharp, retaining transparent padding in a square icon.
        art.thumbnail((SIZE - 2, SIZE - 2), Image.Resampling.NEAREST)
        icon = Image.new("RGBA", (SIZE, SIZE))
        icon.alpha_composite(art, ((SIZE - art.width) // 2, (SIZE - art.height) // 2))
        icon.save(CROPS / f"gen{gen + 1}-{badge + 1}.png")
        lines.append("    {")
        for y in range(SIZE):
            pixels = []
            for x in range(SIZE):
                r, g, b, a = icon.getpixel((x, y))
                color = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
                pixels.append(f"0x{(color or 1) if a >= 128 else 0:04X}")
            lines.append("      {" + ", ".join(pixels) + "},")
        lines.append("    },")
    lines.append("  },")
lines += ["};", ""]
OUTPUT.write_text("\n".join(lines))
print(f"Wrote {OUTPUT} and 24 cropped badges to {CROPS}")
