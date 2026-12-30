# TamaPoke

[![Flash in browser](https://img.shields.io/badge/flash-in%20browser-FF6B00?logo=googlechrome&logoColor=white)](https://shadowenemyx.github.io/TamaPoke/web/)
[![MakerWorld](https://img.shields.io/badge/MakerWorld-3D%20case-00AE42?logo=bambulab&logoColor=white)](https://makerworld.com/es/models/2937822-tamapoke-a-pokemon-pokeball-tamagotchi)
![Board](https://img.shields.io/badge/board-ESP32--S3%20round%20AMOLED-E7352C?logo=espressif&logoColor=white)
![Firmware](https://img.shields.io/badge/firmware-v1.36.2-4F93C4)
![Pokédex](https://img.shields.io/badge/Pok%C3%A9mon-386-E8503A)
![Languages](https://img.shields.io/badge/languages-6-FFCB05)

TamaPoke is a Pokémon-inspired virtual pet for the
**Waveshare ESP32-S3-Touch-AMOLED-1.75**. This is ShadowEnemyx's expanded fork.

> Use only the ShadowEnemyx installer linked here. The upstream project is
> credited as the original source, but its installer contains a different build.

## Install the current public version

### [Open the ShadowEnemyx web installer](https://shadowenemyx.github.io/TamaPoke/web/)

The hosted installer serves firmware `1.36.2` with all 386 Pokémon from
Generations 1–3. Use desktop **Chrome or Edge**:

1. Connect the Waveshare board by USB and install the firmware.
2. When updating, leave **Erase device unchecked** to preserve the save.
3. Reconnect the board in step 2 and load the sprites onto the microSD.

No ZIP, Arduino project or manual `.bin` download is required.

## Gen 3

Gen 3 is now public. The hosted installer uses the tested, debug-free `1.36.2`
firmware. The local `dev.html` page remains available only for development and
hardware diagnostics.

> [!WARNING]
> **A Gen‑3 installation always has two required steps.** Flashing firmware alone
> is incomplete. The sprite button must then copy both `sprites.pak` (#1–251)
> and `sprites-gen3-update.pak` (#252–386 plus the 386-entry thumbnail index) to
> the microSD. There is intentionally no single `sprites-gen3-full.pak` file.

## Highlights

- 386 Pokémon from Kanto, Johto and Hoenn, including Shiny variants
- region and starter selection on a new Gen‑3 save
- six UI languages: English, German, Spanish, French, Italian and Portuguese
- evolution with branching, day/night, bond and stat conditions
- evolution care gate: strictly three of four needs above 40
- persistent Pokédex/Box with raised and caught markers
- move-management card, training, five minigames and daily goals (wild-battle prompts paused in this local preview)
- expeditions with a small persistent item inventory, Hoenn tour sites and optional
  walking goals (250 / 500 / 1,000 steps) that earn one extra item
- profile, personality, medals, collector ranks and cosmetic frames
- RTC-based day/night and offline progression
- synthetic species chirps and sound effects; no game audio or ROM samples
- persistent step counter visible at top left and on the Steps/Trail card
- complete browser save backup/restore with an automatic safety backup
- Pokédex filters for region, raised, caught and Shiny Pokémon

### Walking rewards

Walking counts with the display on or off and also while USB is connected once
the cadence filter confirms real rhythmic steps. Single bumps are rejected.

- Daily rewards: **500 / 2,000 / 5,000** steps
- Lifetime trail ranks: **10,000 / 50,000 / 100,000 / 250,000** steps
- Walking slowly raises JOY and BOND within daily/hourly caps
- Daily and lifetime steps improve wild Shiny odds and catching slightly

## Basic controls

- Tap the Pokémon: pet it and play its synthetic chirp in the full sound mode.
- Swipe left from the right side: Pokémon Profile → Medals → Moves. Swipe up/down on Medals to scroll the eight badges (the badge set matches the Pokémon's generation). Swipe right to step back; tap BACK to return to the main screen. Tap the name on Profile to rename.
- Swipe right from the left side: drag the navigation list to see Inventory, Pokédex, Cook, Shop, Gather, Daycare and Contest. Contest first asks for a category (Cool, Beauty, Cute, Smart or Tough), then shows three judges with separate five-pip voltage meters temporarily starting at 3/5 for hardware testing, plus the partner's equipped move tiles from SD; tapping a filled tile opens a category/effect modal with a red X to close and judge choices 1, 2, 3. Choosing a judge starts a three-round preview. Performers go from lowest current score to highest (stable ties). Matching-category moves increase the chosen judge's Voltage by one; incompatible moves lower it by one. Only the performer filling the fifth pip gets +5 appeal (all judges equal for now), then that judge's Voltage resets immediately to 0 before the next performance. Solo visitors also get +3 attendance appeal, pairs +2 each, and all three at the same judge +0. The indexed TPM2 SD catalog supplies move-effect IDs for Diamond/Pearl Super Contest scoring in the local test build; activated non-basic move effects show a separate full-size Pokémon/move card; failed effects show no extra event and appeal is never counted twice. Each round reveals move/heart events followed by separate Voltage-change cards (including bot and multi-judge changes), an immediate +5 event when a judge's meter fills, then attendance-award events with NEXT; the log scrolls vertically and NEXT ROUND advances, and HOME ends the contest. Appeal totals reset on each Contest entry. Tapping outside the cards before a round starts returns to the menu. Pokédex opens the gallery; Shop previews a full-screen Mart scene with the partner's looping idle sprite and six distinct random ingredients from a 20-item Pokémon Sleep catalog in a picture-only 3×2 grid. Tapping a picture shows its full name in the purchase dialog. The offers refresh when you re-enter Shop. Tap one to choose a quantity and buy it for $1 each; purchases deduct coins and persist ingredient counts in Inventory. Each pet starts with $0; its balance appears beside Level and Age on the swipe Profile page and resets to $0 when a new pet begins. Ingredients stay in the trainer inventory. Earning coins is not implemented yet. The local-test firmware supports `SHOPCOINS n` over Serial to add up to 9,999 coins for hardware testing; this command is absent from public builds. Gather cycles between seven island previews (Grasslands, Beach, Canyon, City, Lake, Snow and Mountain) using left/right arrows. Beach offers Pamtre/Oran/Pecha; Canyon Chesto/Lum/Yache; City Grepa/Bluk/Belue; Lake Durin/Mago/Cheri; Snow Rawst/Persim/Wiki; Mountain Leppa/Figy/Sitrus. Grasslands draws three distinct random berries. The icons load from named RGB565 files on microSD. GATHER starts a roughly 20-second animation: walk in, hop, walk left and hop, walk right past center and hop, then walk out, then a single-panel 3×3 berry reward preview. One berry is guaranteed; each of eight additional rolls has an independent 50% chance for a random eligible berry, packed into the next free grid position. Gathered berries are saved in the vertically scrolling Berries inventory page; purchased ingredients appear only on the separate Ingredients page. Swipe left starting on the right side to view Ingredients, or right starting on the left side to return to Berries; dots show the current category. Cook offers 40 dishes across five swipeable, scrollable categories (Cool/Spicy, Tough/Sour, Beauty/Dry, Smart/Bitter, Cute/Sweet). See the local-only image transfer instructions in [tools/assets/README.md](tools/assets/README.md).
- Berry and Shop ingredient icons come from [Serebii's Pokémon Sleep ingredients page](https://www.serebii.net/pokemonsleep/ingredients.shtml). Generate the SD files with `uv run --no-project --with pillow python tools/make_berry_sd.py --download` and `uv run --no-project --with pillow python tools/make_shop_ingredients.py --download` (omit `--download` after the first run). To send only the 20 Shop icons without resending sprites or berries, run `uv run --no-project --with pyserial python tools/send_misc_sprites.py --port /dev/cu.usbmodem2101 --ingredients-only`. Use `--berries-only` for berries, or omit both flags to send sprites, berries and ingredients. The Shop reads the ingredient files from SD root when opened; missing files show `?`. Check image redistribution rights before publishing these assets.
- Tap the Pokéball button: Play/minigame menu. Pokédex/gallery is in the navigation menu.
- Swipe up: Profile, Personality, Daily, Box, Moves, Medals, Progress,
  Expedition and Steps/Trail cards.
- Swipe down: clock, language, sound, power saving and help.
- Hold the Pokémon for three seconds: release dialog.
- Short PWR press: display on/off. Long PWR press: full power-off.

Four needs decay over time: **FOOD, JOY, ENE and HYG**. Evolution requires the
species' level and at least three of those four values strictly above 40.
Evolution, farewell, release and runaway are always shown as decisions and do
not complete unseen in the background.

## Hardware

- Waveshare ESP32-S3-Touch-AMOLED-1.75 Standard or `-G`
- round 466×466 CO5300 AMOLED and CST9217 touch
- 16 MB flash with OPI PSRAM
- microSD, PCF85063 RTC, AXP2101 power management
- QMI8658 IMU and ES8311 audio codec

The `-B` model's supplied protective case does not fit the linked Pokéball case;
the separate `1.75C` is a different board.

## Developer builds

Public release `1.36.2` includes the Hoenn expedition sites and the optional
250/500/1,000-step tour goals. The local debug build is
`1.36.2-hoenn-walk-local`; see [local test notes](HOENN_WALK_LOCAL.md).

Board profile:

```bash
FQBN="esp32:esp32:esp32s3:CDCOnBoot=cdc,FlashSize=16M,PSRAM=opi,PartitionScheme=app3M_fat9M_16MB"
```

Validated toolchain: ESP32 Arduino core `3.3.10`, GFX Library for Arduino
`1.6.7`, SensorLib `0.4.1` and XPowersLib `0.3.3`.

Build and validate without replacing installer artifacts:

```bash
bash tools/build_web.sh --check         # current public Gen 3, 386 Pokémon
bash tools/build_web_local.sh --check   # Gen 3 debug build, 386 Pokémon
bash tools/build_web_gen2_legacy.sh --check # pinned historical Gen 2 check
```

Build the local artifacts, serve the folder and open the required page:

```bash
bash tools/build_web_local.sh           # or: bash tools/build_web_gen3.sh
python3 -m http.server 8000 --directory web
```

- `http://127.0.0.1:8000/` — current public Gen‑3 installer
- `http://127.0.0.1:8000/dev.html` — Gen‑3 hardware/debug installer
- `http://127.0.0.1:8000/release-gen3.html` — local release reference page

Never enable **Erase device** for an update whose save should be retained.

### Local cooking hardware test

Compile the current sketch into `build/` from the repository root before
uploading. The build uses the local debug profile; it does not change the web
installer or publish anything:

```bash
FQBN="esp32:esp32:esp32s3:CDCOnBoot=cdc,FlashSize=16M,PSRAM=opi,PartitionScheme=app3M_fat9M_16MB"
arduino-cli compile --fqbn "$FQBN" \
  --build-property compiler.cpp.extra_flags=-DTAMAPOKE_LOCAL_TEST \
  --build-path "$PWD/build" .
arduino-cli upload -p /dev/cu.usbmodem2101 \
  --fqbn "$FQBN" --input-dir "$PWD/build" .
```

Do **not** add `--erase-all`: the save lives in NVS. The upload only flashes
firmware; for cooking pictures, separately send the 40 local-only SD icons
using [the cooking asset workflow](tools/assets/README.md). Recipes function
without pictures if the SD images have not been sent. Keep the device connected
and the microSD inserted for the image transfer.

### Sprite pipeline

Sprites come from
[PMD SpriteCollab](https://github.com/PMDCollab/SpriteCollab) and are generated
and transferred with the repository tools:

```bash
python3 tools/pack_pmd.py
python3 tools/make_thumbs.py
python3 tools/pack_bundle.py
python3 tools/pack_bundle.py --gen3
python3 tools/send_sd.py
```

The safe complete Gen‑3 web flow sends the two sub-100-MB bundles sequentially.
The smaller Gen‑3-only button remains available only on the debug page for a
known-complete Gen‑2 card.

## Tests

```bash
cd tests && make clean && make test
cd ..
bash tools/build_web.sh --check
bash tools/build_web_local.sh --check
bash tools/build_web_gen2_legacy.sh --check
git diff --check
```

Hardware remains the final authority for display clipping, touch edges, IMU,
speaker volume, microSD transfer and save retention. Core Gen‑3 flashing,
sprites and step counting have already passed the owner's hardware smoke test;
the extended release checklist is tracked in `AI_HANDOFF.md`.

## Credits and license

This is a personal, non-commercial fan project and is not affiliated with or
endorsed by Nintendo, Game Freak or The Pokémon Company.

- Original project: [socquique/TamaPoke](https://github.com/socquique/TamaPoke)
- Expanded fork and installer: [ShadowEnemyx/TamaPoke](https://github.com/ShadowEnemyx/TamaPoke)
- Animated pixel art: [PMD SpriteCollab](https://github.com/PMDCollab/SpriteCollab), CC BY-NC 4.0
- 3D Pokéball case/remix: [MakerWorld](https://makerworld.com/es/models/2937822-tamapoke-a-pokemon-pokeball-tamagotchi), CC BY-NC-SA
- Source code: [MIT](LICENSE)

See [CREDITS.md](CREDITS.md) for complete attribution.
