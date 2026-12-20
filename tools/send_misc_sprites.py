#!/usr/bin/env python3
"""Send Gen 1–3 normal and shiny PMD sprite packs to /mons/ on microSD.

  python3 tools/send_misc_sprites.py --port /dev/cu.usbmodem2101
  python3 tools/send_misc_sprites.py --port /dev/cu.usbmodem2101 --start-dex 258

Requires pyserial and firmware supporting PUT. This does not send backgrounds
or thumbnails. Restart the board after transfer to reload the current species.
"""
import argparse
import glob
from pathlib import Path
import time

import serial

from send_scenes import await_reply

MONS = Path(__file__).resolve().parent / "sdcard" / "mons"


def sprite_files(start_dex=1):
    """Validate the entire requested suffix before opening the USB port."""
    if not 1 <= start_dex <= 386:
        raise ValueError("--start-dex must be between 1 and 386")
    files = []
    for dex in range(start_dex, 387):
        for prefix in ("p", "ps"):
            path = MONS / f"{prefix}{dex:03d}.bin"
            if not path.is_file() or not 7 <= path.stat().st_size <= 3 * 1024 * 1024:
                raise ValueError(f"Missing or wrong-size sprite: {path}")
            with path.open("rb") as source:
                if source.read(4) != b"TPK2":
                    raise ValueError(f"Invalid sprite header: {path}")
            files.append(path)
    return files


def send_sprite(port, path):
    """PUT one sprite using the board's 2048-byte ACK protocol."""
    remote = f"mons/{path.name}"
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
    args = parser.parse_args(argv)
    if not 1 <= args.start_dex <= 386:
        parser.error("--start-dex must be between 1 and 386")
    files = sprite_files(args.start_dex)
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
                dex = int(path.stem[2:] if path.stem.startswith("ps") else path.stem[1:])
                raise RuntimeError(f"Failed at mons/{path.name} ({index}/{len(files)}). "
                                   f"Fix the connection and resume with --start-dex {dex}: {exc}") from exc
    print(f"Transferred {len(files)} sprite packs. Restart the board to reload sprites.")


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, RuntimeError, TimeoutError, serial.SerialException) as exc:
        raise SystemExit(f"Transfer failed: {exc}") from exc
