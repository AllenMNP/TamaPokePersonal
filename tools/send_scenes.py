#!/usr/bin/env python3
"""Copy RGB565 landscape or Guess backgrounds to the board's microSD over USB.

From the repository root, with pyserial installed:
  python3 tools/send_scenes.py --port /dev/cu.usbmodem2101
  python3 tools/send_scenes.py --port /dev/cu.usbmodem2101 --scene beach
  python3 tools/send_scenes.py --port /dev/cu.usbmodem2101 --scene guess
  python3 tools/send_scenes.py --port /dev/cu.usbmodem2101 --scene daycare
  python3 tools/send_scenes.py --port /dev/cu.usbmodem2101 --scene sleep

Requires firmware with the PUT protocol and a mounted microSD card. Restart
once the transfer completes: the firmware caches the active background in PSRAM.
"""
import argparse
import glob
from pathlib import Path
import time

import serial

SCENES = {
    "meadow": b"MDAY", "beach": b"BDAY", "forest": b"FDAY",
    "volcano": b"VDAY", "mountain": b"CDAY", "snow": b"SDAY",
}
GUESS_MAGIC = b"GDAY"
DAYCARE_MAGIC = b"DCAY"
SLEEP_MAGIC = b"SLPY"
WIDTH = HEIGHT = 466
SIZE = 8 + WIDTH * HEIGHT * 2
SDCARD = Path(__file__).resolve().parent / "sdcard"


def files_to_send(scene=None):
    """Validate everything before opening the port; never send a partial set."""
    selected = [scene] if scene else [*SCENES, "daycare", "sleep"]
    files = []
    for biome in selected:
        path = SDCARD / ("guess-background.rgb565" if biome == "guess" else
                         "daycare.rgb565" if biome == "daycare" else
                         "sleep.rgb565" if biome == "sleep" else f"{biome}-day.rgb565")
        if not path.is_file() or path.stat().st_size != SIZE:
            raise ValueError(f"Missing or wrong-size scene: {path} (expected {SIZE} bytes)")
        with path.open("rb") as f:
            header = f.read(8)
        magic = (GUESS_MAGIC if biome == "guess" else
                 DAYCARE_MAGIC if biome == "daycare" else
                 SLEEP_MAGIC if biome == "sleep" else SCENES[biome])
        if header != magic + WIDTH.to_bytes(2, "little") + HEIGHT.to_bytes(2, "little"):
            raise ValueError(f"Invalid scene header: {path}")
        files.append(path)
    return files


def await_reply(port, expected, seconds=10):
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        line = port.readline().strip()
        if line == expected:
            return
        if line == b"ERR":
            raise RuntimeError(f"Board rejected transfer (expected {expected!r})")
        if line:
            print(f"  board: {line.decode(errors='replace')}")
    raise TimeoutError(f"Timed out waiting for {expected!r}")


def send_file(port, path):
    size = path.stat().st_size
    print(f"-> {path.name} ({size / 1024:.0f} KB)")
    port.write(f"PUT {path.name} {size}\n".encode())
    await_reply(port, b"OK", 10)
    with path.open("rb") as f:
        while chunk := f.read(2048):
            port.write(chunk)
            await_reply(port, b"#", 10)
    await_reply(port, b"DONE", 30)
    print("   done")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", help="USB serial port (for example /dev/cu.usbmodem2101)")
    parser.add_argument("--scene", choices=(*SCENES, "guess", "daycare", "sleep"), help="transfer one scene instead of all six landscapes, Daycare and Sleep")
    args = parser.parse_args(argv)
    files = files_to_send(args.scene)
    ports = glob.glob("/dev/cu.usbmodem*")
    if not args.port and len(ports) != 1:
        parser.error("Specify --port (automatic detection requires exactly one /dev/cu.usbmodem* port)")
    port_name = args.port or ports[0]
    print(f"port: {port_name}")
    # One application at a time can use the USB port. Close serial monitors first.
    with serial.Serial(port_name, 115200, timeout=1, write_timeout=10) as port:
        time.sleep(1.5)
        port.reset_input_buffer()
        for path in files:
            send_file(port, path)
    print("All scenes transferred. Restart the board to reload cached backgrounds.")


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, RuntimeError, TimeoutError, serial.SerialException) as exc:
        raise SystemExit(f"Transfer failed: {exc}") from exc
