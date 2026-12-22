#!/usr/bin/env python3
"""Convert the supplied Daycare artwork into a 466x466 SD scene (requires Pillow)."""
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parent
SOURCE = ROOT / "assets/daycare.webp"
OUTPUT = ROOT / "sdcard/daycare.rgb565"
SIZE = 466
MAGIC = b"DCAY"

image = Image.open(SOURCE).convert("RGBA")
if image.size != (235, 176):
    raise ValueError(f"Unexpected Daycare source size: {image.size}")
# Zoom about 5% from the previous 2x scale. Use ONE factor for both axes,
# cropping the outer edges instead of stretching the pixel art. Move the
# bridge at x=229 after shifting the scene 4 pixels right from x=225.
scale = 2.1
bridge_x = 119.5  # center of the steps in the original artwork
bridge_screen_x = 229
scene_top = 25
zoomed = image.transform(
    (SIZE, SIZE), Image.Transform.AFFINE,
    (1 / scale, 0, bridge_x - bridge_screen_x / scale,
     0, 1 / scale, -scene_top / scale),
    resample=Image.Resampling.NEAREST,
)
canvas = Image.new("RGB", (SIZE, SIZE), (24, 76, 48))
canvas.paste(zoomed, (0, 0), zoomed)
with OUTPUT.open("wb") as file:
    file.write(MAGIC + SIZE.to_bytes(2, "little") * 2)
    for r, g, b in canvas.getdata():
        file.write((((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)).to_bytes(2, "little"))
print(f"Wrote {OUTPUT}")
