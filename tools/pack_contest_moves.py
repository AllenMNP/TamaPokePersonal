#!/usr/bin/env python3
"""Pack the reviewed Diamond/Pearl JSON into an indexed SD file for the ESP32.

Layout: TPM2, u16 species count, u16 move count, 386 (u32 offset,u16 count)
records of (u16 move id,u8 level,u8 method), followed by a fixed-size move
catalog (u16 id, char name[20], u8 contest type, u8 appeal, u8 effect ID,
char effect[72]).
Level 255 means no level; methods 1=level-up,2=machine,3=egg,4=tutor,5=light-ball-egg.
"""
import json
from pathlib import Path
import struct

ROOT = Path(__file__).resolve().parent
SOURCE = ROOT / 'sdcard/contest-moves-dp.json'
TARGET = ROOT / 'sdcard/contest-moves-dp-v2.bin'
METHODS = {'level-up': 1, 'machine': 2, 'egg': 3, 'tutor': 4, 'light-ball-egg': 5}
TYPES = {'cool': 1, 'beauty': 2, 'cute': 3, 'smart': 4, 'tough': 5}
RECORD = struct.Struct('<HBB')
INDEX = struct.Struct('<IH')
MOVE = struct.Struct('<H20sBBB72s')


def ascii_field(text, size):
    raw = (text or '').encode('ascii', errors='replace')
    if len(raw) >= size:
        raise ValueError(f'Field too long ({size}): {text}')
    return raw


def pack(data):
    species = data['pokemon']
    moves = data['moves']
    if data['version_group'] != 'diamond-pearl' or data['machine_level_policy'] != 100 or \
       [p['dex'] for p in species] != list(range(1, 387)) or \
       sorted(m['id'] for m in moves) != [m['id'] for m in moves]:
        raise ValueError('Unexpected JSON schema, Dex order or move order')
    known = {m['id'] for m in moves}
    header = struct.pack('<4sHH', b'TPM2', len(species), len(moves))
    offset = len(header) + len(species) * INDEX.size
    index = bytearray()
    records = bytearray()
    for pokemon in species:
        entries = pokemon['learnset']
        if not entries or len(entries) > 65535:
            raise ValueError(f'Invalid learnset: {pokemon["dex"]}')
        index.extend(INDEX.pack(offset, len(entries)))
        for item in entries:
            mid = item['move_id']
            method = METHODS[item['method']]
            level = item['level'] if item['level'] is not None else 255
            if mid not in known or not 0 <= level <= 255 or (method == 2 and level != 100):
                raise ValueError(f'Invalid move: {pokemon["dex"]}: {item}')
            records.extend(RECORD.pack(mid, level, method))
        offset += len(entries) * RECORD.size
    catalog = bytearray()
    for move in moves:
        sc = move['super_contest']
        catalog.extend(MOVE.pack(move['id'], ascii_field(move['name'], 20),
                                 TYPES.get(move['contest_type'], 0),
                                 sc['appeal'] if sc else 0,
                                 sc['effect_id'] if sc else 0,
                                 ascii_field(sc['effect'] if sc else None, 72)))
    return header + index + records + catalog


def main():
    data = json.loads(SOURCE.read_text(encoding='utf-8'))
    payload = pack(data)
    temp = TARGET.with_suffix('.bin.new')
    temp.write_bytes(payload)
    temp.replace(TARGET)
    print(f'Wrote {TARGET}: {len(payload)} bytes')


if __name__ == '__main__':
    main()
