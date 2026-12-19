#!/usr/bin/env python3
"""Envia los sprites empaquetados a la SD de la placa por USB.

  python3 tools/send_sd.py                  # envia tools/sdcard/mons/*.bin
  python3 tools/send_sd.py --port /dev/cu.usbmodem101
  python3 tools/send_sd.py --ls             # lista lo que hay en la SD
  python3 tools/send_sd.py --meadow --port /dev/cu.usbmodem101  # solo fondo Meadow
  python3 tools/send_sd.py --beach --port /dev/cu.usbmodem101   # solo fondo Beach
  python3 tools/send_sd.py --new-scenes --port /dev/cu.usbmodem101  # Forest/Volcano/Mountain/Snow
  python3 tools/send_sd.py --adjusted-scenes --port /dev/cu.usbmodem101  # Beach/Volcano/Mountain/Snow
  python3 tools/send_sd.py --revised-scenes --port /dev/cu.usbmodem101  # Forest/Volcano/Mountain
  python3 tools/send_sd.py --forest-volcano --port /dev/cu.usbmodem101  # just Forest/Volcano
  python3 tools/send_sd.py --meadow-snow --port /dev/cu.usbmodem101  # just Meadow/Snow
  python3 tools/send_sd.py --beach-snow --port /dev/cu.usbmodem101   # just Beach/Snow
  python3 tools/send_sd.py --snow --port /dev/cu.usbmodem101         # just Snow
  python3 tools/send_sd.py --beach-forest --port /dev/cu.usbmodem101 # just Beach/Forest
"""
import argparse
import glob
import os
import sys
import time
import serial

def find_port():
    ports = glob.glob('/dev/cu.usbmodem*')
    if not ports:
        sys.exit("no encuentro la placa (/dev/cu.usbmodem*)")
    return ports[0]

def wait_line(ser, expect, timeout=10):
    end = time.time() + timeout
    while time.time() < end:
        line = ser.readline().decode(errors='replace').strip()
        if not line:
            continue
        print(f"  placa: {line}")
        if line == expect:
            return True
        if line == 'ERR':
            return False
    return False

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--port')
    ap.add_argument('--ls', action='store_true')
    scene = ap.add_mutually_exclusive_group()
    scene.add_argument('--meadow', action='store_true', help='send only the Meadow daytime background')
    scene.add_argument('--beach', action='store_true', help='send only the Beach daytime background')
    scene.add_argument('--new-scenes', action='store_true', help='send Forest, Volcano, Mountain and Snow backgrounds')
    scene.add_argument('--adjusted-scenes', action='store_true', help='send updated Beach, Volcano, Mountain and Snow backgrounds')
    scene.add_argument('--revised-scenes', action='store_true', help='send updated Forest, Volcano and Mountain backgrounds')
    scene.add_argument('--forest-volcano', action='store_true', help='send only Forest and Volcano backgrounds')
    scene.add_argument('--meadow-snow', action='store_true', help='send only Meadow and Snow backgrounds')
    scene.add_argument('--beach-snow', action='store_true', help='send only Beach and Snow backgrounds')
    scene.add_argument('--snow', action='store_true', help='send only the Snow background')
    scene.add_argument('--beach-forest', action='store_true', help='send only Beach and Forest backgrounds')
    args = ap.parse_args()

    port = args.port or find_port()
    print(f"puerto {port}")
    ser = serial.Serial(port, 115200, timeout=1)
    time.sleep(1.5)
    ser.reset_input_buffer()

    if args.ls:
        ser.write(b'LS\n')
        wait_line(ser, 'DONE', 5)
        return

    if args.meadow or args.beach or args.new_scenes or args.adjusted_scenes or args.revised_scenes or args.forest_volcano or args.meadow_snow or args.beach_snow or args.snow or args.beach_forest:
        names = (['meadow-day.rgb565'] if args.meadow else
                 ['beach-day.rgb565'] if args.beach else
                 ['snow-day.rgb565'] if args.snow else
                 [f'{biome}-day.rgb565' for biome in
                  (('beach', 'forest') if args.beach_forest else
                   ('beach', 'snow') if args.beach_snow else
                   ('meadow', 'snow') if args.meadow_snow else
                   ('forest', 'volcano') if args.forest_volcano else
                   ('forest', 'volcano', 'mountain') if args.revised_scenes else
                   ('beach', 'volcano', 'mountain', 'snow') if args.adjusted_scenes else
                   ('forest', 'volcano', 'mountain', 'snow'))])
        files = [(os.path.join(os.path.dirname(__file__), 'sdcard', name), name) for name in names]
        for path, name in files:
            if not os.path.isfile(path):
                sys.exit(f"no hay {name}; genera los fondos primero")
    else:
        files = [(path, f"mons/{os.path.basename(path)}") for path in
                 sorted(glob.glob(os.path.join(os.path.dirname(__file__), 'sdcard', 'mons', '*.bin')))]
        if not files:
            sys.exit("no hay .bin; ejecuta antes tools/pack_pmd.py")

    failures = 0
    for path, name in files:
        size = os.path.getsize(path)
        print(f"-> {name} ({size/1024:.0f} KB)")
        ser.write(f"PUT {name} {size}\n".encode())
        if not wait_line(ser, 'OK', 5):
            print("   la placa no acepto el PUT, sigo con el siguiente")
            failures += 1
            continue
        t0 = time.time()
        ok = True
        with open(path, 'rb') as f:
            while chunk := f.read(2048):
                ser.write(chunk)
                # espera el ack '#' del bloque
                ack = ''
                while ack not in ('#', 'ERR'):
                    ack = ser.readline().decode(errors='replace').strip()
                    if ack == '':
                        ok = False
                        break
                if not ok or ack == 'ERR':
                    ok = False
                    break
        if ok and wait_line(ser, 'DONE', 30):
            kbs = size / 1024 / max(0.01, time.time() - t0)
            print(f"   ok ({kbs:.0f} KB/s)")
        else:
            print("   fallo la transferencia")
            failures += 1
    if failures:
        sys.exit(f"fallaron {failures} transferencias")
    print("listo")

if __name__ == '__main__':
    main()
