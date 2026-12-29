#!/usr/bin/env python3
"""Pack 40 Pokemon Sleep dish images from Bulbapedia as local 96x96 SD icons.

Source: https://bulbapedia.bulbagarden.net/wiki/Cooking_(Sleep)
The original artwork belongs to its respective owners; do not redistribute.
"""
import argparse
import json
from pathlib import Path
import struct
import time
import urllib.error
import urllib.parse
import urllib.request


ROOT = Path(__file__).resolve().parent
OUT = ROOT / "sdcard"
CACHE = ROOT / "cook_cache"
# File titles from the Cooking (Sleep) table, in the same order as cook_recipes.h.
FILES = {
    "inferno": "Dishes Inferno Corn Keema Curry.png",
    "dizzy": "Dishes Dizzy Punch Spicy Curry.png",
    "pepper": "Dishes Slowpoke Tail Pepper Salad.png",
    "zingzap": "Dishes Zing Zap Spiced Cola.png",
    "curry-bun": "Dishes_Greengrass_Curry Bun.png",
    "superpower": "Dishes Superpower Extreme Salad.png",
    "ember": "Dishes Ember Ginger Tea.png",
    "bulldoze": "Dishes Bulldoze_Guacamole and Chips.png",
    "caprese": "Dishes Moomoo Caprese Salad.png",
    "apple-acid": "Dishes Apple Acid Yogurt-Dressed Salad.png",
    "vegetable": "Dishes Stalwart Vegetable Juice.png",
    "juice": "Dishes Fancy Apple Juice.png",
    "solar": "Dishes Solar Power Tomato Curry.png",
    "hidden": "Dishes Hidden Power Perk-Up Stew.png",
    "snoozy": "Dishes Snoozy Tomato Salad.png",
    "petal": "Dishes Petal Dance Chocolate Tart.png",
    "fury": "Dishes Fury Attack Corn Salad.png",
    "drought": "Dishes Drought Katsu Curry.png",
    "snowcloak": "Dishes Snow Cloak Caesar Salad.png",
    "soda": "Dishes Craft Soda Pop.png",
    "macarons": "Dishes Flower Gift Macarons.png",
    "seedbomb": "Dishes_Seed Bomb Naan and Curry.png",
    "scones": "Dishes Teatime Corn Scones.png",
    "grassknot": "Dishes Grass Knot Salad Wrap.png",
    "ninja": "Dishes Ninja Salad.png",
    "spore": "Dishes Spore Mushroom Curry.png",
    "bulkup": "Dishes Bulk Up Bean Curry.png",
    "neroli": "Dishes Neroli Restorative Tea.png",
    "tiramisu": "Dishes Mold Breaker Corn Tiramisu.png",
    "eclair": "Dishes Clodsire Éclair.png",
    "immunity": "Dishes Immunity Leek Salad.png",
    "coffee-jelly": "Dishes Early Bird Coffee Jelly.png",
    "chowder": "Dishes Soft Potato Chowder.png",
    "tofu": "Dishes Water Veil Tofu Salad.png",
    "sukiyaki": "Dishes Cut Sukiyaki Curry.png",
    "apple-curry": "Dishes Fancy Apple Curry.png",
    "rollcake": "Dishes_Slowpoke Tail Roll Cake.png",
    "waffles": "Dishes_Honey_Gather_Chocolate_Waffles.png",
    "pancakes": "Dishes_Scary_Face_Pancakes.png",
    "chocolate-cake": "Dishes Sweet Scent Chocolate Cake.png",
}
SIZE = 96
HEADERS = {"User-Agent": "TamaPoke-local-research/1.0"}


def fetch(url):
    for attempt in range(4):
        req = urllib.request.Request(url, headers=HEADERS)
        try:
            with urllib.request.urlopen(req, timeout=30) as response:
                return response.read()
        except (urllib.error.HTTPError, urllib.error.URLError):
            if attempt == 3:
                raise
            time.sleep(2 * (attempt + 1))


def image_urls(titles):
    url = "https://bulbapedia.bulbagarden.net/w/api.php?" + urllib.parse.urlencode({
        "action": "query", "titles": "|".join("File:" + title for title in titles),
        "prop": "imageinfo", "iiprop": "url", "format": "json",
    })
    pages = json.loads(fetch(url))["query"]["pages"].values()
    result = {p["title"].split(":", 1)[1].replace("_", " ").casefold():
              p.get("imageinfo", [{}])[0].get("url") for p in pages}
    return [result.get(title.replace("_", " ").casefold()) for title in titles]


def pack(image):
    from PIL import Image
    image = image.convert("RGBA")
    if not 64 <= image.width <= 2048 or not 64 <= image.height <= 2048:
        raise ValueError(f"Unexpected source dimensions: {image.size}")
    image.thumbnail((SIZE, SIZE), Image.Resampling.LANCZOS)
    canvas = Image.new("RGBA", (SIZE, SIZE))
    canvas.alpha_composite(image, ((SIZE - image.width) // 2, (SIZE - image.height) // 2))
    blob = bytearray(b"TPCR" + struct.pack("<HH", SIZE, SIZE))
    for r, g, b, a in canvas.getdata():
        rgb = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
        blob.extend(struct.pack("<H", (rgb or 1) if a >= 128 else 0))
    return blob


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--only", choices=FILES, help="regenerate only one dish")
    parser.add_argument("--download", action="store_true", help="download sources into the local cache")
    args = parser.parse_args()
    selected = {k: v for k, v in FILES.items() if not args.only or args.only == k}
    CACHE.mkdir(parents=True, exist_ok=True)
    if args.download:
        urls = image_urls(list(selected.values()))
        if any(not url for url in urls):
            missing = [name for name, url in zip(selected, urls) if not url]
            raise ValueError(f"Bulbapedia images missing: {missing}")
        for (key, _), url in zip(selected.items(), urls):
            target = CACHE / (key + ".png")
            if target.is_file():
                continue
            print(f"Fetching {key}", flush=True)
            data = fetch(url)
            # The pack phase validates the downloaded artwork and dimensions.
            target.write_bytes(data)
        return
    from PIL import Image
    missing = [key for key in selected if not (CACHE / (key + ".png")).is_file()]
    if missing:
        raise ValueError(f"Missing sources in {CACHE}: {missing}. Run --download first.")
    # Validate the full set before writing any output files.
    packed = {}
    for key in selected:
        packed[key] = pack(Image.open(CACHE / (key + ".png")))
        print(f"Packed {key} ({len(packed[key])} bytes)", flush=True)
    for key, data in packed.items():
        target = OUT / f"cook-{key}.rgb565"
        temporary = target.with_suffix(".rgb565.new")
        temporary.write_bytes(data)
        temporary.replace(target)
    print(f"Wrote {len(packed)} recipe icons to {OUT}")


if __name__ == "__main__":
    main()
