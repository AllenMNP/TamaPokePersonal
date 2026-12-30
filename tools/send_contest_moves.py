#!/usr/bin/env python3
"""Validate and send Diamond/Pearl JSON and its indexed TPM2 binary to microSD.

After generation: .venv/bin/python tools/send_contest_moves.py --port /dev/cu.usbmodem2101
The Moves card reads the binary. JSON is the human-readable source of truth.
"""
import argparse
import glob
import json
from pathlib import Path
import time
import serial
from send_scenes import await_reply

PATH = Path(__file__).resolve().parent / "sdcard/contest-moves-dp.json"
BINARY = PATH.with_name('contest-moves-dp-v2.bin')
MAX_BYTES = 4 * 1024 * 1024


def validate(path=PATH):
    if not path.is_file() or not 0 < path.stat().st_size <= MAX_BYTES:
        raise ValueError(f"Missing or oversized dataset (max {MAX_BYTES} bytes): {path}")
    data = json.loads(path.read_text(encoding="utf-8"))
    if data.get("schema") != 1 or data.get("version_group") != "diamond-pearl" or data.get("machine_level_policy") != 100:
        raise ValueError("Unexpected Contest dataset schema/version")
    pokemon = data.get("pokemon", [])
    moves = data.get("moves", [])
    if len(pokemon) != 386 or [p["dex"] for p in pokemon] != list(range(1, 387)):
        raise ValueError("Dataset must include exactly Dex #1-386 in order")
    ids = {move["id"] for move in moves}
    if len(ids) != len(moves):
        raise ValueError("Duplicate move IDs")
    for entry in pokemon:
        if not entry["learnset"]:
            raise ValueError(f"Empty learnset: #{entry['dex']}")
        for learn in entry["learnset"]:
            if learn["move_id"] not in ids:
                raise ValueError(f"Unknown move ID: {learn['move_id']}")
            if learn["method"] == "machine" and learn["level"] != 100:
                raise ValueError("Machine moves must have temporary level 100")
    if path == PATH:
        from pack_contest_moves import pack
        if not BINARY.is_file() or BINARY.stat().st_size > MAX_BYTES or \
           BINARY.read_bytes() != pack(data):
            raise ValueError('Missing or stale indexed TPM2 binary; run pack_contest_moves.py')
    return path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port")
    args = parser.parse_args()
    path = validate()  # fail before opening serial; never send a partial file
    ports = glob.glob('/dev/cu.usbmodem*')
    if not args.port and len(ports) != 1:
        parser.error('Specify --port (automatic detection requires exactly one port)')
    with serial.Serial(args.port or ports[0], 115200, timeout=1, write_timeout=10) as port:
        time.sleep(1.5)
        port.reset_input_buffer()
        for asset in (path, BINARY):
            port.write(f"PUT {asset.name} {asset.stat().st_size}\n".encode())
            await_reply(port, b"OK")
            with asset.open("rb") as source:
                while chunk := source.read(2048):
                    port.write(chunk)
                    await_reply(port, b"#")
            await_reply(port, b"DONE", 30)
            print(f"Transferred {asset.name} ({asset.stat().st_size} bytes)")


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, RuntimeError, TimeoutError, serial.SerialException) as exc:
        raise SystemExit(f"Transfer failed: {exc}") from exc
