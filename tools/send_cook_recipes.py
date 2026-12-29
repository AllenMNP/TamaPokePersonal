#!/usr/bin/env python3
"""Send 40 Bulbapedia Pokémon Sleep dish icons to the board's SD root.

  .venv/bin/python tools/send_cook_recipes.py --port /dev/cu.usbmodem2101
  .venv/bin/python tools/send_cook_recipes.py --port /dev/cu.usbmodem2101 --only inferno
Generate first with `python3 tools/make_cook_recipes.py --download`, then
`uv run --no-project --with pillow python tools/make_cook_recipes.py`.
"""
import argparse
import glob
from pathlib import Path
import serial
import time
from send_scenes import await_reply
from make_cook_recipes import FILES as DISH_SOURCES, SIZE

ROOT = Path(__file__).resolve().parent / 'sdcard'
# Use the packer's ordered manifest: every packed dish is transferred by default.
NAMES = tuple(DISH_SOURCES)

def files_to_send(only=None):
    paths = []
    for name in NAMES:
        if only and name != only:
            continue
        path = ROOT / f'cook-{name}.rgb565'
        if not path.is_file() or path.stat().st_size != 8 + SIZE * SIZE * 2:
            raise ValueError(f'Missing or wrong-sized Cook icon: {path}')
        with path.open('rb') as source:
            if source.read(8) != b'TPCR\x60\x00\x60\x00':
                raise ValueError(f'Invalid Cook icon header: {path}')
        paths.append(path)
    return paths

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port')
    parser.add_argument('--only', choices=NAMES)
    args = parser.parse_args()
    paths = files_to_send(args.only)
    print(f'Validated {len(paths)} Cook icons before opening USB.', flush=True)
    ports = glob.glob('/dev/cu.usbmodem*')
    if not args.port and len(ports) != 1:
        parser.error('Specify --port (automatic detection requires exactly one /dev/cu.usbmodem* port)')
    with serial.Serial(args.port or ports[0], 115200, timeout=1, write_timeout=10) as port:
        time.sleep(1.5)
        port.reset_input_buffer()
        for index, path in enumerate(paths, 1):
            print(f'-> {path.name} ({index}/{len(paths)})', flush=True)
            try:
                size = path.stat().st_size
                port.write(f'PUT {path.name} {size}\n'.encode())
                await_reply(port, b'OK')
                with path.open('rb') as source:
                    while chunk := source.read(2048):
                        port.write(chunk)
                        await_reply(port, b'#')
                await_reply(port, b'DONE', 30)
            except (OSError, RuntimeError, TimeoutError, serial.SerialException) as exc:
                raise RuntimeError(f'Failed at {path.name} ({index}/{len(paths)}); '
                                   f'retry with --only {path.stem[5:]}: {exc}') from exc
            print('   done', flush=True)
    print(f'Transferred {len(paths)} Cook icons.')

if __name__ == '__main__':
    try:
        main()
    except (ValueError, OSError, RuntimeError, TimeoutError, serial.SerialException) as exc:
        raise SystemExit(f'Transfer failed: {exc}') from exc
