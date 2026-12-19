#!/usr/bin/env python3
"""Crop the Meadow source to the pet's ground line and encode an SD RGB565 image.

Requires Pillow: python3 -m pip install Pillow
"""
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "tools/assets/meadow_day_source.webp"
PREVIEW = ROOT / "tools/assets/meadow_day.png"
OUTPUT = ROOT / "tools/sdcard/meadow-day.rgb565"

image = Image.open(SOURCE).convert("RGB")
if image.size != (1919, 1200):
    raise ValueError(f"Expected 1919x1200 source, got {image.size}")
# Move the scenery up 14px so the pet's feet (y=304) sit farther into grass.
image = image.crop((570, 649, 1036, 1115))
image.save(PREVIEW)
OUTPUT.parent.mkdir(parents=True, exist_ok=True)
with OUTPUT.open("wb") as out:
    out.write(b"MDAY")
    out.write((466).to_bytes(2, "little") * 2)
    for r, g, b in image.getdata():
        rgb565 = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
        out.write(rgb565.to_bytes(2, "little"))
print(f"Wrote {PREVIEW} and {OUTPUT} ({OUTPUT.stat().st_size} bytes)")
