#!/usr/bin/env python3
"""Send PMD sprites, berry and Shop ingredient icons to microSD over USB.

  python3 tools/send_misc_sprites.py --port /dev/cu.usbmodem2101
  python3 tools/send_misc_sprites.py --port /dev/cu.usbmodem2101 --berries-only
  python3 tools/send_misc_sprites.py --port /dev/cu.usbmodem2101 --ingredients-only
  python3 tools/send_misc_sprites.py --port /dev/cu.usbmodem2101 --sprites-only
  python3 tools/send_misc_sprites.py --port /dev/cu.usbmodem2101 --sprites-only --start-dex 258

Default sends sprites (including WalkBack), berries, then ingredients.
The only flags skip other types.
Requires pyserial and firmware supporting PUT. Does not send backgrounds or
thumbnails. Restart the board after transfer to reload cached sprites.
"""
import argparse
import glob
import struct
from pathlib import Path
import time

import serial

from send_scenes import await_reply

SDCARD = Path(__file__).resolve().parent / "sdcard"
MONS = SDCARD / "mons"
BERRIES = SDCARD / "berries"
INGREDIENTS = SDCARD / "ingredients"
# Keep the default/--ingredients-only transfer in sync with the packer.
from make_shop_ingredients import NAMES as INGREDIENT_NAMES
BERRY_NAMES = ("belue", "bluk", "cheri", "chesto", "durin", "figy", "grepa",
               "leppa", "lum", "mago", "oran", "pamtre", "pecha", "persim",
               "rawst", "sitrus", "wiki", "yache", "verybigmago")
ICON_SIZE = 6 + 48 * 48 * 2
WALK_BACK_ID = 16  # Must match PMD_WALK_BACK in sdmon.h.


def validate_walk_back(path):
    """Validate the packed action and full TPK2 structure before any transfer."""
    blob = path.read_bytes()
    if not 7 <= len(blob) <= 3 * 1024 * 1024 or blob[:4] != b"TPK2":
        raise ValueError(f"Missing or invalid sprite: {path}")
    actions, palette_size = struct.unpack_from("<BH", blob, 4)
    pos = 7 + palette_size * 2
    if palette_size > 256 or pos > len(blob):
        raise ValueError(f"Invalid sprite palette: {path}")
    found = False
    for _ in range(actions):
        if pos + 4 > len(blob):
            raise ValueError(f"Truncated sprite actions: {path}")
        aid, width, height, frames = struct.unpack_from("<BBBB", blob, pos)
        pos += 4
        size = frames * (2 + width * height)
        if width == 0 or height == 0 or not 1 <= frames <= 24 or pos + size > len(blob):
            raise ValueError(f"Invalid sprite action: {path}")
        if aid == WALK_BACK_ID:
            pixels = blob[pos + frames * 2:pos + size]
            if found or all(pixel == 0xFF for pixel in pixels):
                raise ValueError(f"Invalid backward walk: {path}")
            found = True
        pos += size
    if not found or pos != len(blob):
        raise ValueError(f"Missing backward walk or trailing sprite data: {path}")


def sprite_files(start_dex=1):
    """Validate the entire requested suffix before opening the USB port."""
    if not 1 <= start_dex <= 386:
        raise ValueError("--start-dex must be between 1 and 386")
    files = []
    for dex in range(start_dex, 387):
        for prefix in ("p", "ps"):
            path = MONS / f"{prefix}{dex:03d}.bin"
            if not path.is_file():
                raise ValueError(f"Missing sprite: {path}")
            validate_walk_back(path)
            files.append(path)
    return files


def berry_files():
    """Validate each berry image before any serial transfer starts."""
    files = []
    for name in BERRY_NAMES:
        path = BERRIES / f"{name}.rgb565"
        if not path.is_file() or path.stat().st_size != ICON_SIZE:
            raise ValueError(f"Missing or wrong-size berry: {path}")
        with path.open("rb") as source:
            if source.read(6) != b"TPBR\x30\x30":
                raise ValueError(f"Invalid berry header: {path}")
        files.append(path)
    return files


def ingredient_files():
    """Validate all Shop ingredient icons before opening the USB port."""
    files = []
    for name in INGREDIENT_NAMES:
        path = INGREDIENTS / f"{name}.rgb565"
        if not path.is_file() or path.stat().st_size != ICON_SIZE:
            raise ValueError(f"Missing or wrong-size ingredient: {path}")
        with path.open("rb") as source:
            if source.read(6) != b"TPIN\x30\x30":
                raise ValueError(f"Invalid ingredient header: {path}")
        files.append(path)
    return files


def send_sprite(port, path):
    """PUT one validated image using the board's 2048-byte ACK protocol."""
    # Berry and ingredient icons live at SD root; PUT does not create directories.
    remote = f"mons/{path.name}" if path.parent == MONS else path.name
    size = path.stat().st_size
    print(f"-> {remote} ({size / 1024:.0f} KB)", flush=True)
    port.write(f"PUT {remote} {size}\n".encode())
    await_reply(port, b"OK")
    with path.open("rb") as source:
        while chunk := source.read(2048):
            port.write(chunk)
            await_reply(port, b"#")
    await_reply(port, b"DONE", 30)
    print("   done", flush=True)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", help="USB serial port (e.g. /dev/cu.usbmodem2101)")
    parser.add_argument("--start-dex", type=int, default=1, metavar="N",
                        help="resume at Pokédex number N (1–386); both variants are resent")
    only = parser.add_mutually_exclusive_group()
    only.add_argument("--berries-only", action="store_true",
                      help="send only the 19 berry icons")
    only.add_argument("--ingredients-only", action="store_true",
                      help="send only the 20 Shop ingredient icons")
    only.add_argument("--sprites-only", action="store_true",
                      help="send only Pokémon sprites, including backward walking")
    args = parser.parse_args(argv)
    if not 1 <= args.start_dex <= 386:
        parser.error("--start-dex must be between 1 and 386")
    files = (([] if args.berries_only or args.ingredients_only else sprite_files(args.start_dex)) +
             ([] if args.ingredients_only or args.sprites_only else berry_files()) +
             ([] if args.berries_only or args.sprites_only else ingredient_files()))
    ports = glob.glob("/dev/cu.usbmodem*")
    if not args.port and len(ports) != 1:
        parser.error("Specify --port (automatic detection requires exactly one /dev/cu.usbmodem* port)")
    port_name = args.port or ports[0]
    print(f"port: {port_name}")
    with serial.Serial(port_name, 115200, timeout=1, write_timeout=10) as port:
        time.sleep(1.5)
        port.reset_input_buffer()
        for index, path in enumerate(files, 1):
            try:
                send_sprite(port, path)
            except (OSError, RuntimeError, TimeoutError, serial.SerialException) as exc:
                if path.parent == BERRIES:
                    hint = "Retry with --berries-only"
                elif path.parent == INGREDIENTS:
                    hint = "Retry with --ingredients-only"
                else:
                    dex = int(path.stem[2:] if path.stem.startswith("ps") else path.stem[1:])
                    hint = f"Resume with --start-dex {dex}"
                remote = f"mons/{path.name}" if path.parent == MONS else path.name
                raise RuntimeError(f"Failed at {remote} "
                                   f"({index}/{len(files)}). {hint}: {exc}") from exc
    print(f"Transferred {len(files)} files. Restart the board to reload sprites.")


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, RuntimeError, TimeoutError, serial.SerialException) as exc:
        raise SystemExit(f"Transfer failed: {exc}") from exc
