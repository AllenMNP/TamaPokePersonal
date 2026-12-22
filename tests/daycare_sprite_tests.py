"""Check the existing Gen 1-3 normal sprites used by the Daycare scene."""
from pathlib import Path
import struct

MONS = Path(__file__).resolve().parents[1] / 'tools/sdcard/mons'
ACTIONS = (0, 1, 2, 3)  # front Idle, WalkL, WalkR, Sleep


def check(dex):
    path = MONS / f'p{dex:03d}.bin'
    blob = path.read_bytes()
    assert blob[:4] == b'TPK2', path
    count, palette_count = struct.unpack_from('<BH', blob, 4)
    pos = 7 + 2 * palette_count
    seen = set()
    for _ in range(count):
        aid, width, height, frames = struct.unpack_from('<BBBB', blob, pos)
        pos += 4
        durations = struct.unpack_from(f'<{frames}H', blob, pos)
        pos += 2 * frames
        size = width * height * frames
        pixels = blob[pos:pos + size]
        pos += size
        if aid in ACTIONS:
            assert aid not in seen and frames > 0 and all(durations), (path, aid)
            assert len(pixels) == size and any(px != 0xFF for px in pixels), (path, aid)
            seen.add(aid)
    assert pos == len(blob) and seen == set(ACTIONS), path


if __name__ == '__main__':
    for dex in range(1, 387):
        check(dex)
    print('All 386 normal sprites contain left/right Walk, Sleep and front Idle.')
