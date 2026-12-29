#!/usr/bin/env python3
"""Send the four local Sleep Recipes preview icons to SD root over USB.

  .venv/bin/python tools/send_sleep_recipes.py --port /dev/cu.usbmodem2101
"""
import argparse
import glob
from pathlib import Path
import serial
import time
from send_scenes import await_reply

ROOT = Path(__file__).resolve().parent / 'sdcard'
NAMES = ('bean-ham', 'apple-juice', 'apple-pie', 'moomoo-caprese')
SIZE = 96

def files_to_send():
    paths = []
    for name in NAMES:
        path = ROOT / f'sleep-{name}.rgb565'
        if not path.is_file() or path.stat().st_size != 8 + SIZE * SIZE * 2:
            raise ValueError(f'Missing or wrong-sized Sleep recipe: {path}')
        with path.open('rb') as source:
            if source.read(8) != b'TPSR\x60\x00\x60\x00':
                raise ValueError(f'Invalid Sleep recipe header: {path}')
        paths.append(path)
    return paths

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port')
    args = parser.parse_args()
    paths = files_to_send()
    ports = glob.glob('/dev/cu.usbmodem*')
    if not args.port and len(ports) != 1:
        parser.error('Specify --port (automatic detection requires exactly one /dev/cu.usbmodem* port)')
    with serial.Serial(args.port or ports[0], 115200, timeout=1, write_timeout=10) as port:
        time.sleep(1.5)
        port.reset_input_buffer()
        for path in paths:
            print(f'-> {path.name}', flush=True)
            size = path.stat().st_size
            port.write(f'PUT {path.name} {size}\n'.encode())
            await_reply(port, b'OK')
            with path.open('rb') as source:
                while chunk := source.read(2048):
                    port.write(chunk)
                    await_reply(port, b'#')
            await_reply(port, b'DONE', 30)
            print('   done', flush=True)
    print(f'Transferred {len(paths)} Sleep recipe icons.')

if __name__ == '__main__':
    try:
        main()
    except (ValueError, OSError, RuntimeError, TimeoutError, serial.SerialException) as exc:
        raise SystemExit(f'Transfer failed: {exc}') from exc
