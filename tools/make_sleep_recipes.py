#!/usr/bin/env python3
"""Pack four Pokémon Sleep recipe images from Game8 as local 96x96 SD icons.

Source: https://game8.co/games/Pokemon-Sleep/archives/419049
Game artwork is third-party material: keep these generated assets local.
"""
import argparse
from pathlib import Path
import struct
import urllib.request
from PIL import Image

OUT = Path(__file__).resolve().parent / 'sdcard'
SOURCES = {
    'bean-ham': 'https://img.game8.co/3745169/fa528c6ced650821e42cb6c763689725.png/show',
    'apple-juice': 'https://img.game8.co/3740968/5c057a7d4168186c5d165cdb8795ad25.png/show',
    'apple-pie': 'https://img.game8.co/3743997/168ba55d562d1f4efdf8ade5ba0d37fc.png/show',
    'moomoo-caprese': 'https://img.game8.co/3745127/bf322a1bd17efa64df627f6674455463.png/show',
}
SIZE = 96
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--only', choices=SOURCES)
args = parser.parse_args()
for name, url in SOURCES.items():
    if args.only and args.only != name:
        continue
    req = urllib.request.Request(url, headers={
        'User-Agent': 'Mozilla/5.0', 'Referer': 'https://game8.co/'})
    with urllib.request.urlopen(req, timeout=30) as response:
        image = Image.open(response).convert('RGBA')
    if image.size != (300, 300):
        raise ValueError(f'Unexpected {name} source size: {image.size}')
    image = image.resize((SIZE, SIZE), Image.Resampling.LANCZOS)
    output = OUT / f'sleep-{name}.rgb565'
    with output.open('wb') as dest:
        dest.write(b'TPSR' + struct.pack('<HH', SIZE, SIZE))
        for r, g, b, a in image.getdata():
            color = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
            dest.write(struct.pack('<H', (color or 1) if a >= 128 else 0))
    print(f'Wrote {output}')
