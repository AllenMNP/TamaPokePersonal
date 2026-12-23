#!/usr/bin/env python3
"""Send the five Cook recipe icons to the board's SD root over USB.

  python3 tools/send_cook_recipes.py --port /dev/cu.usbmodem2101
Requires pyserial and firmware supporting PUT. Regenerate with
`uv run --no-project --with pillow python tools/make_cook_recipes.py`.
"""
import argparse
import glob
from pathlib import Path
import serial
import time
from send_scenes import await_reply

ROOT = Path(__file__).resolve().parent / 'sdcard'
NAMES = ('lilligant', 'pachirisu', 'brionne', 'teddiursa', 'litwick')
SIZE = 48

def files_to_send():
    files = []
    for name in NAMES:
        path = ROOT / f'cook-{name}.rgb565'
        if not path.is_file() or path.stat().st_size != 8 + SIZE * SIZE * 2:
            raise ValueError(f'Missing or wrong-sized Cook icon: {path}')
        if path.read_bytes()[:8] != b'TPCR\x30\x00\x30\x00':
            raise ValueError(f'Invalid Cook icon header: {path}')
        files.append(path)
    return files

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port')
    args = parser.parse_args()
    files = files_to_send()
    ports = glob.glob('/dev/cu.usbmodem*')
    if not args.port and len(ports) != 1:
        parser.error('Specify --port (automatic detection requires exactly one /dev/cu.usbmodem* port)')
    with serial.Serial(args.port or ports[0], 115200, timeout=1, write_timeout=10) as port:
        time.sleep(1.5)
        port.reset_input_buffer()
        for path in files:
            print(f'-> {path.name}', flush=True)
            size = path.stat().st_size
            port.write(f'PUT {path.name} {size}\n'.encode())
            await_reply(port, b'OK')
            with path.open('rb') as image:
                while chunk := image.read(2048):
                    port.write(chunk)
                    await_reply(port, b'#')
            await_reply(port, b'DONE', 30)
            print('   done', flush=True)
    print(f'Transferred {len(files)} Cook icons to microSD.')

if __name__ == '__main__':
    try:
        main()
    except (ValueError, OSError, RuntimeError, TimeoutError, serial.SerialException) as exc:
        raise SystemExit(f'Transfer failed: {exc}') from exc
