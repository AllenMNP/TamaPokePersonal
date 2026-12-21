#!/usr/bin/env python3
"""Download Pokémon Sleep berry icons and pack 48x48 RGB565 SD files.

Source: https://www.serebii.net/pokemonsleep/ingredients.shtml
Requires Pillow. Run with --download once; subsequent runs can be offline.
Original PNGs are kept in tools/assets/berries for reproducibility.
"""
import argparse
import io
import struct
import urllib.request
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
ASSETS = ROOT / 'tools/assets/berries'
DEST = ROOT / 'tools/sdcard/berries'
NAMES = ('belue', 'bluk', 'cheri', 'chesto', 'durin', 'figy', 'grepa', 'leppa',
         'lum', 'mago', 'oran', 'pamtre', 'pecha', 'persim', 'rawst', 'sitrus',
         'wiki', 'yache', 'verybigmago')
URL = 'https://www.serebii.net/pokemonsleep/berries/{}berry.png'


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
            raise ValueError(f'Unexpected {name} dimensions: {image.size}')
        # Scale down by nearest neighbour so the original pixel art stays crisp.
        image = image.resize((48, 48), Image.Resampling.NEAREST)
        payload = bytearray(b'TPBR' + bytes((48, 48)))
        for r, g, b, a in image.getdata():
            color = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
            # 0 means transparent; nontransparent RGB565 black becomes 0x0001.
            payload.extend(struct.pack('<H', (color or 1) if a >= 128 else 0))
        (DEST / f'{name}.rgb565').write_bytes(payload)
    print(f'Packed {len(NAMES)} berry images into {DEST}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--download', action='store_true')
    args = parser.parse_args()
    make(args.download)
