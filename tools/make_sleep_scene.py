#!/usr/bin/env python3
"""Pack the supplied square Rest background as a 466x466 RGB565 SD scene."""
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parent
SOURCE = ROOT / "assets/sleep.jpg"
OUTPUT = ROOT / "sdcard/sleep.rgb565"
SIZE = 466
image = Image.open(SOURCE).convert("RGB")
if image.size != (447, 447):
    raise ValueError(f"Unexpected sleep art size: {image.size}")
# Zoom 10% more than the previous 526px view, uniformly on both axes.
# Crop around the sleeper's center so it stays in the same place on screen.
# Every output pixel comes from the art; no edge repetition or stretching.
ZOOM_SIZE = 579
zoomed = image.resize((ZOOM_SIZE, ZOOM_SIZE), Image.Resampling.NEAREST)
crop_x = (ZOOM_SIZE - SIZE) // 2
crop_y = 36  # keep the source midpoint near its previous screen y=253
canvas = zoomed.crop((crop_x, crop_y, crop_x + SIZE, crop_y + SIZE))
with OUTPUT.open("wb") as out:
    out.write(b"SLPY" + SIZE.to_bytes(2, "little") * 2)
    for r, g, b in canvas.getdata():
        out.write((((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)).to_bytes(2, "little"))
print(f"Wrote {OUTPUT}")
