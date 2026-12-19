#!/usr/bin/env python3
"""Crop the new Beach scene and encode it as RGB565 for microSD (requires Pillow)."""
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "tools/assets/beach_source.jpg"
PREVIEW = ROOT / "tools/assets/beach_day.png"
OUTPUT = ROOT / "tools/sdcard/beach-day.rgb565"
image = Image.open(SOURCE).convert("RGB")
if image.size != (400, 225):
    raise ValueError(f"Expected 400x225 source, got {image.size}")
# Square crop preserves proportions; move the viewport right to shift the
# scene left and show the right-hand palm. PET_GROUND remains on sand.
image = image.crop((175, 0, 400, 225))
assert image.size == (225, 225)
image = image.resize((466, 466), Image.Resampling.NEAREST)
image.save(PREVIEW)
OUTPUT.parent.mkdir(parents=True, exist_ok=True)
with OUTPUT.open("wb") as out:
    out.write(b"BDAY")
    out.write((466).to_bytes(2, "little") * 2)
    for r, g, b in image.getdata():
        rgb565 = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
        out.write(rgb565.to_bytes(2, "little"))
print(f"Wrote {PREVIEW} and {OUTPUT} ({OUTPUT.stat().st_size} bytes)")
