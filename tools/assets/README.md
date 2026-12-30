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

## Contest layout prototype (local test only)

Contest is drawn directly by the firmware; it requires **no SD image**. On
entry, choose Cool, Beauty, Cute, Smart or Tough; each new contest temporarily
begins with all three judge voltages at 3/5 for hardware testing. The screen shows judge cards J1/J2/J3 with
independent five-pip voltage meters instead of the older audience meter. The four move cards now show the current partner's equipped moves from the
Moves card, using the SD catalog for names, categories and Super Contest effect
text. Empty slots remain blank; a missing SD catalog shows placeholders rather
than made-up moves. Tapping an equipped move opens its category/effect modal
with a red X (cancel) and judge choices 1/2/3. Selecting a judge starts a round. The partner uses an equipped move; Mawile
and Metagross use their first four level-up moves regardless of level and
choose a judge randomly. Before each round, performers are ordered by their
current totals: lowest first, highest last; ties retain player, Mawile,
Metagross order. This applies to the log and the sequential Voltage changes.
A category-matching move raises its judge's Voltage by one (up to 5); an
incompatible category lowers it by one (down to 0), while adjacent categories
are neutral. Only the performer who fills the fifth pip receives a separate
+5-heart reward; the meter immediately resets to 0 before the next Pokémon
performs. The log shows a separate rise-to-5 card, then the +5 award card, then a
separate reset-to-0 card before the next Pokémon performs. Each Voltage increase, decrease or fifth-pip reset now appears as its own
full-size log card, including changes caused by bots or moves that affect
multiple judges. The
small Voltage annotation inside appeal cards and the small bonus legend above
the log have been removed.
This prototype treats all judges equally, with no +8 head-judge distinction.
The TPM2 move-effect IDs drive the 21 non-basic Diamond/Pearl effects. Effects
1/2/14 alter the next round's order; ties remain stable when no effect applies.
Effects 13/19 protect only the chosen judge from later performers in that
round (including other move effects); effect 7 allows repeating its move next
round. Effect 11 doubles the user's next move appeal, while effect 15 doubles
its round-three move appeal—neither doubles judge awards. Effect 23 grants +3
only for a unique lowest *round* score before its own +3; ties get nothing.
Effects 8/12/16/21 follow the agreed pip and performance-position formulas.
An effect card is shown **only when a non-basic move effect activates**. It is
headed with the Pokémon and move name on full-size lines, followed by the
full-size effect description in the normal ink color. Failed conditions
(including next-round effects used in the final round) produce no extra card.
The effect's appeal is already included in the move's gain, so revealing its
card does not award it again. These rules are still local-test gameplay and need hardware balance
checks.

A judge also gives +3 hearts to a solo visitor, +2 each to a pair, and +0 if
all three visit the same judge (the existing prototype attendance rule).
Each fifth-pip +5 event appears **immediately after** the performance that
fills that judge's meter, before a later Pokémon can use the same judge.
Attendance awards still appear after all three performances: solo awards first,
then pair awards. Award cards are shorter than appeal cards and fit one or two
recipient lines. A zero-bonus all-same round has no attendance-award event.
The vertical log shows one larger event per tap. NEXT reveals the next event;
the log can be scrolled when multiple events are visible. Each card shows the
move, +N heart and a separate Total: N heart line. After all three events,
NEXT ROUND advances; after three rounds a ranked results screen shows totals
and HOME returns to the main screen. Appeal totals
are session-only and reset when Contest is opened again; no save changes occur.
Taps elsewhere inside the move modal do nothing; outside the move cards before
starting a round returns to navigation. The descriptions now
match the sourced Diamond/Pearl Super Contest effects rather than the older
Emerald examples. The original supplied screenshot is retained in
`tools/assets/contest-preview.png` as a design reference only. The old
`contest-preview.rgb565` on the microSD is no longer read.

## Diamond/Pearl Contest move data (local SD data)

`tools/sdcard/contest-moves-dp.json` is generated from PokéAPI `pokemon/1`–
`pokemon/386`, each referenced `move`, and `super-contest-effect`. It stores 386
per-Pokémon Diamond/Pearl learnsets and a shared move table (English name, type,
Contest category, Super Contest appeal and English effect). Learnset entries
retain their original `method`: level-up uses its real level, `machine` (TM/HM)
uses **temporary level 100**, while egg, tutor and special egg methods have
`null` level. This is a prototype availability rule, not Diamond/Pearl's real
TM/HM acquisition level. Data is in normal JSON for review; no battle metadata
is copied.

```bash
python3 tools/make_contest_moves.py  # generate full data; caches API replies locally
python3 tools/pack_contest_moves.py  # generate indexed binary from the JSON
.venv/bin/python tools/send_contest_moves.py --port /dev/cu.usbmodem2101  # sends both files
# Optional isolated sample (does not overwrite the full dataset):
python3 tools/make_contest_moves.py --dex 258 303 376
```

The complete file is about 1 MB and below the firmware's 4 MB `PUT` limit.
The Moves card in the swipeable Profile pages reads the indexed ~127 KB
`contest-moves-dp-v2.bin` (TPM2) from SD; JSON is the human-readable source
and is also copied to SD, but firmware does not parse it directly. The previous
`contest-moves-dp.bin` (TPMV) remains untouched on SD for older test firmware.
The TPM2 catalog adds a numeric Super Contest effect ID to each move. The card
loads one partner's eligible level-up moves and level-100 TM/HM entries, never
the whole JSON into RAM. Four equipped IDs are stored in a separate NVS key and included
in version-5 USB backups. The scrollable list shows large level labels; the
2×2 equipped-move grid below spans the same width. Tapping an equipped move
without a pending selection shows its effect with BACK only. Selecting an
available move, then tapping an equipped slot, opens a separate replacement
confirmation. The Contest page uses the partner's equipped moves and their
sourced names, Contest categories, appeal values, effect IDs and descriptions
from the same catalog. Bot moves come from their Diamond/Pearl level-up lists.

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
