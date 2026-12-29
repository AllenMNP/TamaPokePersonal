"""Offline checks for microSD sprite/icon transfer paths."""
import sys
import tempfile
import types
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
sys.modules.setdefault('serial', types.SimpleNamespace(SerialException=OSError))
import send_misc_sprites as misc


class FakePort:
    def __init__(self, *args, **kwargs):
        pass

    def __enter__(self):
        return self

    def __exit__(self, *args):
        pass

    def reset_input_buffer(self):
        pass

    def write(self, data):
        self.commands.append(data)


class MiscTransferTests(unittest.TestCase):
    def test_icons_validate_and_remain_root_files(self):
        self.assertEqual(len(misc.ingredient_files()), 20)
        self.assertEqual(len(misc.berry_files()), 19)
        for path in misc.ingredient_files():
            self.assertEqual(path.stat().st_size, misc.ICON_SIZE)
            self.assertEqual(path.read_bytes()[:6], b'TPIN\x30\x30')
        with tempfile.TemporaryDirectory() as tmp:
            with patch.object(misc, 'INGREDIENTS', Path(tmp)):
                with self.assertRaisesRegex(ValueError, 'Missing or wrong-size ingredient'):
                    misc.ingredient_files()
                for name in misc.INGREDIENT_NAMES:
                    (Path(tmp) / (name + '.rgb565')).write_bytes(b'x' * misc.ICON_SIZE)
                with self.assertRaisesRegex(ValueError, 'Invalid ingredient header'):
                    misc.ingredient_files()

    def test_ingredient_put_uses_sd_root(self):
        port = FakePort()
        port.commands = []
        with patch.object(misc, 'await_reply'):
            misc.send_sprite(port, misc.ingredient_files()[0])
        self.assertEqual(port.commands[0], f'PUT fancyegg.rgb565 {misc.ICON_SIZE}\n'.encode())
        self.assertEqual(sum(map(len, port.commands[1:])), misc.ICON_SIZE)

    def test_sprites_require_backward_walk(self):
        path = misc.MONS / 'p258.bin'
        misc.validate_walk_back(path)
        with tempfile.TemporaryDirectory() as tmp:
            invalid = Path(tmp) / 'p258.bin'
            data = bytearray(path.read_bytes())
            data[4] -= 1  # drop the final WalkBack action from the action count
            invalid.write_bytes(data)
            with self.assertRaisesRegex(ValueError, 'Missing backward walk'):
                misc.validate_walk_back(invalid)
        self.assertEqual(len(misc.sprite_files()), 772)

    def test_only_flags_and_default_selection(self):
        def collect(*args):
            sent = []
            with patch.object(misc.serial, 'Serial', FakePort, create=True), \
                 patch.object(misc, 'send_sprite', side_effect=lambda _port, path: sent.append(path)), \
                 patch.object(misc.time, 'sleep'):
                misc.main(['--port', 'unused', *args])
            return sent

        self.assertEqual(collect('--ingredients-only'), misc.ingredient_files())
        self.assertEqual(collect('--berries-only'), misc.berry_files())
        with patch.object(misc, 'sprite_files', return_value=[misc.MONS / 'p258.bin']):
            self.assertEqual(collect('--sprites-only'), [misc.MONS / 'p258.bin'])
            self.assertEqual(collect(), [misc.MONS / 'p258.bin'] +
                             misc.berry_files() + misc.ingredient_files())


if __name__ == '__main__':
    unittest.main()
