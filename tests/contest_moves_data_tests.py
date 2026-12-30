"""Offline normalization and SD-transfer tests for the Diamond/Pearl dataset."""
import sys
import tempfile
import types
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
sys.modules.setdefault('serial', types.SimpleNamespace(SerialException=OSError))
import make_contest_moves as gen
import pack_contest_moves as packer
import send_contest_moves as send


class ContestMovesDataTests(unittest.TestCase):
    def test_pokemon_methods_and_level_policy(self):
        def entry(name, mid, method, level):
            return {'move': {'name': name, 'url': f'https://pokeapi.co/api/v2/move/{mid}/'},
                    'version_group_details': [
                        {'version_group': {'name': 'diamond-pearl'},
                         'move_learn_method': {'name': method}, 'level_learned_at': level},
                        {'version_group': {'name': 'platinum'},
                         'move_learn_method': {'name': 'level-up'}, 'level_learned_at': 50}]}
        data = {'id': 258, 'name': 'mudkip', 'moves': [
            entry('tackle', 33, 'level-up', 1), entry('surf', 57, 'machine', 0),
            entry('egg-move', 99, 'egg', 0), entry('tackle', 33, 'level-up', 1)]}
        row = gen.pokemon_record(data, 258)
        self.assertEqual(row['learnset'], [
            {'move_id': 33, 'method': 'level-up', 'level': 1},
            {'move_id': 57, 'method': 'machine', 'level': 100},
            {'move_id': 99, 'method': 'egg', 'level': None}])
        with self.assertRaisesRegex(ValueError, 'No Diamond/Pearl'):
            gen.pokemon_record({'id': 258, 'name': 'mudkip', 'moves': []}, 258)

    def test_effect_join_and_missing_effect(self):
        move = {'id': 98, 'name': 'quick-attack', 'type': {'name': 'normal'},
                'names': [{'name': 'Quick Attack', 'language': {'name': 'en'}}],
                'contest_type': {'name': 'cool'},
                'super_contest_effect': {'url': 'https://pokeapi.co/api/v2/super-contest-effect/1/'}}
        effect = {'id': 1, 'appeal': 2, 'flavor_text_entries': [
            {'flavor_text': 'Enables the user to perform first\nin the next turn.',
             'language': {'name': 'en'}}]}
        joined = gen.move_record(move, 98, lambda key: effect)
        self.assertEqual(joined['contest_type'], 'cool')
        self.assertEqual(joined['super_contest'], {
            'effect_id': 1, 'appeal': 2,
            'effect': 'Enables the user to perform first in the next turn.'})
        move['super_contest_effect'] = None
        self.assertIsNone(gen.move_record(move, 98)['super_contest'])

    def test_packed_effect_ids_match_json(self):
        import json
        source = Path(__file__).resolve().parents[1] / 'tools/sdcard/contest-moves-dp.json'
        binary = source.with_name('contest-moves-dp-v2.bin')
        payload = packer.pack(json.loads(source.read_text(encoding='utf-8')))
        self.assertEqual(payload, binary.read_bytes())
        self.assertEqual(payload[:4], b'TPM2')
        self.assertEqual(len(payload), binary.stat().st_size)

    def test_full_only_transfer_validation(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'contest-moves-dp.json'
            with self.assertRaisesRegex(ValueError, 'Missing or oversized'):
                send.validate(path)
            data = {'schema': 1, 'version_group': 'diamond-pearl', 'machine_level_policy': 100,
                    'pokemon': [{'dex': dex, 'learnset': [
                        {'move_id': 98, 'method': 'machine', 'level': 100}]}
                        for dex in range(1, 387)], 'moves': [{'id': 98}]}
            import json
            path.write_text(json.dumps(data))
            self.assertEqual(send.validate(path), path)
            data['pokemon'][0]['learnset'][0]['level'] = 0
            path.write_text(json.dumps(data))
            with self.assertRaisesRegex(ValueError, 'Machine moves'):
                send.validate(path)


if __name__ == '__main__':
    unittest.main()
