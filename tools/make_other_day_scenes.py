#!/usr/bin/env python3
"""Generate the Forest, Volcano, Mountain (cave) and Snow SD backgrounds.

Requires Pillow: python3 -m pip install Pillow
"""
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
# Crop boundaries are on the original source; PET_GROUND is screen y=304.
# Only the cave extends below its source; Volcano uses an unextended source crop.
SCENES = (
    ("forest", "forest_source.jpg", (105, 0, 483, 378), b"FDAY"),
    ("volcano", "volcano_source.png", (235, 0, 1219, 984), b"VDAY"),
    ("mountain", "mountain_source.jpg", (130, 365, 850, 1085), b"CDAY"),
    ("snow", "snow_source.png", (0, 0, 466, 466), b"SDAY"),
)


def extend_floor(image, height):
    """Continue existing floor texture below the image without stretching it."""
    if height <= image.height:
        return image
    extended = Image.new("RGB", (image.width, height))
    extended.paste(image, (0, 0))
    for j in range(height - image.height):
        source_y = image.height - 1 - j % min(image.height, 140)
        extended.paste(image.crop((0, source_y, image.width, source_y + 1)),
                       (0, image.height + j))
    return extended


def shift_down(image, pixels):
    """Move scenery down; mirror the canopy/ceiling into the exposed top."""
    shifted = Image.new("RGB", image.size)
    shifted.paste(image, (0, pixels))
    for y in range(pixels):
        shifted.paste(image.crop((0, pixels - y, image.width, pixels - y + 1)), (0, y))
    return shifted


for name, source, box, magic in SCENES:
    if box[2] - box[0] != box[3] - box[1]:
        raise ValueError(f"{name}: source crop must be square to preserve proportions")
    image = Image.open(ROOT / "tools/assets" / source).convert("RGB")
    image = extend_floor(image, box[3]).crop(box)
    image = image.resize((466, 466), Image.Resampling.NEAREST)
    if name == "forest":
        image = shift_down(image, 30)  # feet at the lower edge of the upper pink flowers
    elif name == "snow":
        # Bring the snowy surface to PET_GROUND without repeating the white
        # snowbank. Extend the exposed bottom using only the bottom ice rows.
        pixels = 30
        source = image
        image = Image.new("RGB", (466, 466))
        image.paste(source.crop((0, pixels, 466, 466)), (0, 0))
        for row in range(pixels):
            ice_y = 465 - row if row <= 25 else 440 + (row - 26) % 26
            image.paste(source.crop((0, ice_y, 466, ice_y + 1)), (0, 466 - pixels + row))
    preview = ROOT / f"tools/assets/{name}_day.png"
    preview.parent.mkdir(parents=True, exist_ok=True)
    image.save(preview)
    output = ROOT / f"tools/sdcard/{name}-day.rgb565"
    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open("wb") as out:
        out.write(magic)
        out.write((466).to_bytes(2, "little") * 2)
        for r, g, b in image.getdata():
            rgb565 = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
            out.write(rgb565.to_bytes(2, "little"))
    print(f"Wrote {preview} and {output} ({output.stat().st_size} bytes)")
