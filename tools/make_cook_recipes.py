#!/usr/bin/env python3
"""Download five Café ReMix offering images and pack 48x48 transparent RGB565 SD icons.

Source: https://pokemon-cafe-remix.fandom.com/wiki/Offerings
The image copyrights belong to their respective owners; use locally only.
"""
from pathlib import Path
import struct
import urllib.request
from PIL import Image

OUT = Path(__file__).resolve().parent / 'sdcard'
# File URLs obtained from the Fandom MediaWiki imageinfo API for these titles.
FILES = {
    'lilligant': 'https://static.wikia.nocookie.net/pokemon-cafe-mix/images/d/d7/Lilligant_Floral_Tea.png',
    'pachirisu': 'https://static.wikia.nocookie.net/pokemon-cafe-mix/images/1/17/Poppin%27_Pachirisu_Float.png',
    'brionne': 'https://static.wikia.nocookie.net/pokemon-cafe-mix/images/8/87/Bouncy_Brionne_Soda.png',
    'teddiursa': 'https://static.wikia.nocookie.net/pokemon-cafe-mix/images/4/48/Teddiursa_Iced_Coffee.png',
    'litwick': 'https://static.wikia.nocookie.net/pokemon-cafe-mix/images/a/a9/Hot_Litwick_Cocoa.png',
}
SIZE = 48
for name, url in FILES.items():
    req = urllib.request.Request(url, headers={
        'User-Agent': 'Mozilla/5.0', 'Referer': 'https://pokemon-cafe-remix.fandom.com/'})
    with urllib.request.urlopen(req, timeout=30) as response:
        image = Image.open(response).convert('RGBA')
    image.thumbnail((SIZE, SIZE), Image.Resampling.LANCZOS)
    canvas = Image.new('RGBA', (SIZE, SIZE))
    canvas.alpha_composite(image, ((SIZE - image.width) // 2, (SIZE - image.height) // 2))
    dest = OUT / f'cook-{name}.rgb565'
    # Zero denotes transparency; nonzero pixels are RGB565 for direct display.
    with dest.open('wb') as f:
        f.write(b'TPCR' + struct.pack('<HH', SIZE, SIZE))
        for r, g, b, a in canvas.getdata():
            rgb = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
            f.write(struct.pack('<H', (rgb or 1) if a >= 128 else 0))
    print(f'{name}: {dest} ({image.width}x{image.height})')
