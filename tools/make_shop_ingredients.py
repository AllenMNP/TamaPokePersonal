#!/usr/bin/env python3
"""Pack Serebii Pokemon Sleep ingredient icons for the TamaPoke microSD.

Source: https://www.serebii.net/pokemonsleep/ingredients.shtml
Run: uv run --no-project --with pillow python tools/make_shop_ingredients.py --download
After the first download, run without --download to regenerate offline.
"""
import argparse
import io
import struct
import urllib.request
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
ASSETS = ROOT / 'tools/assets/ingredients'
DEST = ROOT / 'tools/sdcard/ingredients'
NAMES = ('fancyegg', 'fancyapple', 'moomoomilk', 'soothingcacao')
URL = 'https://www.serebii.net/pokemonsleep/ingredients/{}.png'
HEADER = b'TPIN' + bytes((48, 48))


def make(download=False):
    ASSETS.mkdir(parents=True, exist_ok=True)
    DEST.mkdir(parents=True, exist_ok=True)
    for name in NAMES:
        source = ASSETS / f'{name}.png'
        if download:
            req = urllib.request.Request(URL.format(name), headers={'User-Agent': 'Mozilla/5.0'})
            data = urllib.request.urlopen(req, timeout=30).read()
            image = Image.open(io.BytesIO(data))
            image.verify()
            source.write_bytes(data)
        if not source.exists():
            raise FileNotFoundError(f'{source}: run with --download first')
        image = Image.open(source).convert('RGBA')
        if image.size != (150, 150):
            raise ValueError(f'Unexpected {name} size: {image.size}')
        # Nearest-neighbour preserves the original pixel art.
        image = image.resize((48, 48), Image.Resampling.NEAREST)
        payload = bytearray(HEADER)
        for r, g, b, a in image.getdata():
            color = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
            # 0 is transparent; ensure opaque RGB565 black is not lost.
            payload.extend(struct.pack('<H', (color or 1) if a >= 128 else 0))
        (DEST / f'{name}.rgb565').write_bytes(payload)
    print(f'Packed {len(NAMES)} ingredient images into {DEST}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--download', action='store_true')
    args = parser.parse_args()
    make(args.download)
