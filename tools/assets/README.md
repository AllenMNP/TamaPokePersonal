# TamaPoke assets — where the sprites come from

Sprites are NOT edited by hand or stored here: they are **downloaded from their
sources and packed** with the scripts in `tools/`. This folder only documents
the workflow (it used to hold an obsolete PNG-import proposal).

## The actual workflow

Two formats coexist on the microSD (`/mons/`), both derived from PMD SpriteCollab:

| Format | Script | Source | What it is |
|---|---|---|---|
| **TPK2** `pNNN.bin` / `psNNN.bin` | `pack_pmd.py` | [PMD SpriteCollab](https://github.com/PMDCollab/SpriteCollab) (CC BY-NC) | Multi-action animations (idle, walk, sleep, eat, hurt, attack, gestures) — used **everywhere**: main screen and **Pokédex / gallery** |
| **TPTH** `thumbs.bin` | `make_thumbs.py` | (derived from the TPK2 files) | 40×40 gallery thumbnails |

```bash
python3 tools/pack_pmd.py     # all included species + shiny -> tools/sdcard/mons/p[s]NNN.bin
python3 tools/make_thumbs.py  # -> tools/sdcard/mons/thumbs.bin
python3 tools/send_sd.py      # sends everything to the board's SD card over USB
```

For the Gen 3 installer there is no single `sprites-gen3-full.pak`: the complete
flow first sends `web/sprites.pak` (#1–251) and then
`web/sprites-gen3-update.pak` (#252–386 and the 386-entry thumbnail index). This
keeps every GitHub-hosted file below the 100 MB limit.

(`s` = shiny variant. `pack_pmd.py` also accepts individual Pokédex numbers,
e.g. `python3 tools/pack_pmd.py 7 25`.)

## Daycare scene

`tools/assets/daycare.webp` is the supplied source artwork. Run
`uv run --no-project --with pillow python tools/make_daycare_scene.py` to
regenerate `tools/sdcard/daycare.rgb565`, then send only that scene with
`python3 tools/send_scenes.py --port /dev/cu.usbmodem2101 --scene daycare`.
The default `send_scenes.py` transfer includes Daycare alongside the six
landscapes; Guess remains opt-in. Flash firmware with Daycare support separately.
Daycare picks four distinct non-legendary normal Pokémon from #1–386 each visit:
two loop side-facing Walk in place, one loops Sleep and one loops front-facing
Idle. The player's Pet approaches over six seconds before walking in place.
Those actions are already in the standard TPK2 sprite files; no additional
sprite transfer is needed.

## Rest standby background

`tools/assets/sleep.jpg` is the supplied square art. Regenerate the 466x466
`tools/sdcard/sleep.rgb565` with
`uv run --no-project --with pillow python tools/make_sleep_scene.py`, then send it
with `python3 tools/send_scenes.py --port /dev/cu.usbmodem2101 --scene sleep`.
The default scenes transfer includes Sleep alongside Daycare and the six
landscapes. The partner's animated Sleep sprite is drawn over the sleeper's
belly; the reference screenshot is only a placement guide.

## Shop ingredient icons

The 20 Pokémon Sleep ingredient source PNGs from [Serebii's ingredient
list](https://www.serebii.net/pokemonsleep/ingredients.shtml) are stored in
`tools/assets/ingredients/`. Their 48×48 TPIN RGB565 microSD files are stored
in `tools/sdcard/ingredients/`, including the original Egg, Apple, Milk and
Cacao. The first four inventory IDs remain unchanged; the other 16 extend the
catalog. Shop samples six distinct ingredients on each entry in a picture-only
3×2 grid; the purchase dialog shows the selected ingredient's name. The existing
four-ingredient cooking cost is unchanged for now.

```bash
uv run --no-project --with pillow python tools/make_shop_ingredients.py
.venv/bin/python tools/send_misc_sprites.py --port /dev/cu.usbmodem2101 --ingredients-only
```

The PNGs and packed images are kept in the local repository as requested; game
art still belongs to its respective owners. Check redistribution rights before
making this repository public. `arduino-cli upload` does not copy SD assets.

## Cook recipe icons (local preview)

Forty dish images come from [Bulbapedia's Pokémon Sleep cooking
list](https://bulbapedia.bulbagarden.net/wiki/Cooking_(Sleep)) and are packed as
96×96 transparent RGB565 SD icons. The five swipeable categories (eight dishes
each) are Cool/Spicy, Tough/Sour, Beauty/Dry, Smart/Bitter and Cute/Sweet.
All dishes currently use the same Milk + Apple + Egg + Cacao ingredient cost;
cooking grants +5 in the category's contest condition. The icons belong to
their respective rights holders: **keep the downloaded and packed images local;
do not publish or distribute them without permission**.

```bash
# Download source art once, then pack the icons (requires Pillow):
python3 tools/make_cook_recipes.py --download
uv run --no-project --with pillow python tools/make_cook_recipes.py
# After flashing the firmware, send all 40 icons to the microSD via USB:
.venv/bin/python tools/send_cook_recipes.py --port /dev/cu.usbmodem2101
```

The firmware reads `cook-<dish>.rgb565` from the microSD root, not from its
flash image. `arduino-cli upload` updates **firmware only**; without the SD
transfer, recipes still work but their pictures are blank. To update a single
icon, pass `--only <dish-key>` to both the packer and sender. These icons are
not part of the landscape `send_scenes.py` flow.

## Binary formats

Defined in the header of each packer and parsed in `sdmon.cpp`:

- **TPK1** (`SdMon`): `"TPK1"`, `u16 w,h,frames,frameMs`, `u16 palCount`,
  `u16 pal[]` (RGB565), `u8 data[frames*w*h]` (palette index, `0xFF`
  transparent).
- **TPK2** (`PmdMon`): `"TPK2"`, `u8 nActs`, `u16 palCount`, `u16 pal[]`, and per
  action `u8 id,w,h,nFrames` + `u16 ms[nFrames]` + `u8 data[w*h*nFrames]`.
- **TPTH** (`SdThumbs`): `"TPTH"`, `u16 count`, `u32 offset[count]`, and per
  thumbnail `u8 w,h,palCount` + `u16 pal[]` + `u8 data[w*h]`.

The firmware validates sizes on load, so a truncated `.bin` is rejected without
breaking anything.

## Download cache

`pack_pmd.py` caches the original SpriteCollab PNGs in `tools/pmd_cache/`
(git-ignored, regenerable). The final `.bin` files are versioned in
`tools/sdcard/mons/` as a backup.

> See [CREDITS.md](../../CREDITS.md) for the origin and terms of the sprites.
> They are third-party material: do not redistribute them commercially.
