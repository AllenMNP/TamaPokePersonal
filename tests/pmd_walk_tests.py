"""Check that every normal and shiny TPK2 sprite includes straight-back walking."""
from pathlib import Path
import struct

MONS = Path(__file__).resolve().parents[1] / 'tools/sdcard/mons'
BACK_WALK_ID = 16  # Walk sheet row 5 (zero-based 4)


def check(path):
    blob = path.read_bytes()
    assert blob[:4] == b'TPK2', path
    count, palette_count = struct.unpack_from('<BH', blob, 4)
    offset = 7 + palette_count * 2
    found = False
    for _ in range(count):
        act, width, height, frames = struct.unpack_from('<BBBB', blob, offset)
        assert width > 0 and height > 0 and 0 < frames <= 24, path
        offset += 4 + frames * 2
        size = width * height * frames
        pixels = blob[offset:offset + size]
        assert len(pixels) == size, path
        if act == BACK_WALK_ID:
            assert not found and any(index != 0xFF for index in pixels), path
            found = True
        offset += size
    assert offset == len(blob) and found, path


if __name__ == '__main__':
    for variant in ('p', 'ps'):
        for dex in range(1, 387):
            path = MONS / f'{variant}{dex:03d}.bin'
            check(path)
    print('All 772 normal/shiny sprites contain backward walking.')
