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
# Zoom another ~7% from 2.1x to 2.25x. Use ONE factor for both axes;
# crop the edges instead of stretching the pixel art. Keep the bridge at x=229.
scale = 2.25
# Repeat the last full 16px wooden plank, at its original width and position.
# Extend past the screen bottom so the Retrieve overlay covers the bridge,
# without altering any of the existing map artwork or its aspect ratio.
bridge_plank = image.crop((96, 160, 144, 176))
extended = Image.new("RGBA", (235, 224))
extended.paste(image, (0, 0))
for y in range(176, extended.height, bridge_plank.height):
    extended.paste(bridge_plank, (96, y))
bridge_x = 119.5  # center of the steps in the original artwork
bridge_screen_x = 229
scene_top = 25
zoomed = extended.transform(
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
