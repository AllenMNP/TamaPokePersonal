#!/usr/bin/env python3
"""Generate the Guess game background for SD (requires Pillow).

The grass platform is raised toward the silhouette; answer buttons overlay the lower area.
"""
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
source = ROOT / "tools/assets/guess_background_source.jpg"
preview = ROOT / "tools/assets/guess_background.png"
output = ROOT / "tools/sdcard/guess-background.rgb565"
image = Image.open(source).convert("RGB")
if image.size != (640, 640):
    raise ValueError(f"Expected 640x640, got {image.size}")
image = image.resize((466, 466), Image.Resampling.NEAREST)
background = Image.new("RGB", (466, 466), (24, 76, 48))
# Crop 20px farther down the source to move the entire scenery up on screen.
background.paste(image.crop((0, 124, 466, 444)), (0, 0))
# Slide the whole scene right to center the grass platform beneath the E in
# GUESS and the silhouette. Extend only the exposed left edge, without scaling.
shift = 10
shifted = Image.new("RGB", (466, 466), (24, 76, 48))
shifted.paste(background.crop((0, 0, 466 - shift, 466)), (shift, 0))
shifted.paste(background.crop((0, 0, 1, 466)).resize((shift, 466)), (0, 0))
background = shifted
background.save(preview)
with output.open("wb") as file:
    file.write(b"GDAY" + (466).to_bytes(2, "little") * 2)
    for r, g, b in background.getdata():
        file.write((((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)).to_bytes(2, "little"))
print(f"Wrote {preview} and {output}")
