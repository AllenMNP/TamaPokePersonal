#!/usr/bin/env python3
"""Generate a local Diamond/Pearl Contest dataset from PokéAPI for Dex #1-386.

The normalized JSON is data only; firmware does not fetch from the network.
Raw API replies are cached locally for reproducible retries. Machine (TM/HM)
entries are assigned temporary access level 100, but retain method 'machine'.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
import json
import os
from pathlib import Path
import re
import time
import threading
import urllib.error
import urllib.request

ROOT = Path(__file__).resolve().parent
CACHE = ROOT / "pokeapi_cache"  # ignored; source responses are regenerable
OUTPUT = ROOT / "sdcard" / "contest-moves-dp.json"
BASE = "https://pokeapi.co/api/v2"
VERSION_GROUP = "diamond-pearl"  # not brilliant-diamond-shining-pearl
DEX_COUNT = 386
METHODS = {"level-up", "machine", "egg", "tutor", "light-ball-egg"}
KEY_RE = re.compile(r"^[a-z-]+/[0-9]+$")


def fetch(key):
    """Only allow fixed PokéAPI paths; never cache a failed or partial reply."""
    if not KEY_RE.fullmatch(key) or key.split('/')[0] not in {"pokemon", "move", "super-contest-effect"}:
        raise ValueError(f"Invalid API path: {key}")
    path = CACHE / (key + ".json")
    if path.is_file():
        return json.loads(path.read_text(encoding="utf-8"))
    url = f"{BASE}/{key}/"
    for attempt in range(5):
        try:
            req = urllib.request.Request(url, headers={"User-Agent": "TamaPoke-personal-offline-data/1.0"})
            with urllib.request.urlopen(req, timeout=25) as response:
                data = json.load(response)
            if not isinstance(data, dict) or "id" not in data:
                raise ValueError(f"Unexpected response from {url}")
            path.parent.mkdir(parents=True, exist_ok=True)
            temporary = path.with_name(f"{path.name}.{threading.get_ident()}.new")
            temporary.write_text(json.dumps(data, ensure_ascii=False), encoding="utf-8")
            temporary.replace(path)
            return data
        except (urllib.error.HTTPError, urllib.error.URLError, TimeoutError):
            if attempt == 4:
                raise
            time.sleep(1.5 * (attempt + 1))
    raise RuntimeError(f"Could not fetch {url}")


def api_id(url, resource):
    match = re.fullmatch(rf"https://pokeapi\.co/api/v2/{re.escape(resource)}/([0-9]+)/?", url)
    if not match:
        raise ValueError(f"Unexpected {resource} URL: {url}")
    return int(match.group(1))


def pokemon_record(data, dex):
    if data["id"] != dex or not isinstance(data.get("moves"), list):
        raise ValueError(f"Unexpected Pokemon record for #{dex}")
    entries = set()
    for move in data["moves"]:
        mid = api_id(move["move"]["url"], "move")
        for detail in move["version_group_details"]:
            if detail["version_group"]["name"] != VERSION_GROUP:
                continue
            method = detail["move_learn_method"]["name"]
            if method not in METHODS:
                raise ValueError(f"Unrecognized learn method: {method} for #{dex}")
            original = detail["level_learned_at"]
            if not isinstance(original, int) or original < 0 or original > 100:
                raise ValueError(f"Invalid learn level for #{dex}: {original}")
            if method == "level-up" and original == 0:
                raise ValueError(f"Level-up move without a level: #{dex} move {mid}")
            # No fake level for egg/tutor/light-ball-egg. Preserve the method.
            level = 100 if method == "machine" else original if method == "level-up" else None
            entries.add((mid, method, level))
    if not entries:
        raise ValueError(f"No Diamond/Pearl learnset for #{dex}")
    sorted_entries = sorted(entries, key=lambda row: (row[0], row[1], row[2] or 0))
    return {"dex": dex, "name": data["name"], "learnset": [
        {"move_id": mid, "method": method, "level": level}
        for mid, method, level in sorted_entries
    ]}


def english(entries, text_key):
    for entry in entries:
        if entry["language"]["name"] == "en":
            return " ".join(entry[text_key].split())
    return None


def move_record(data, mid, get=fetch):
    if data["id"] != mid:
        raise ValueError(f"Unexpected move record for #{mid}")
    effect_link = data.get("super_contest_effect")
    contest_type = data.get("contest_type")
    super_contest = None
    if effect_link:
        effect_id = api_id(effect_link["url"], "super-contest-effect")
        detail = get(f"super-contest-effect/{effect_id}")
        if detail["id"] != effect_id or not isinstance(detail.get("appeal"), int):
            raise ValueError(f"Invalid Super Contest effect #{effect_id}")
        super_contest = {"effect_id": effect_id, "appeal": detail["appeal"],
                         "effect": english(detail.get("flavor_text_entries", []), "flavor_text")}
    return {"id": mid, "name": english(data.get("names", []), "name") or data["name"],
            "slug": data["name"], "type": data["type"]["name"],
            "contest_type": contest_type["name"] if contest_type else None,
            "super_contest": super_contest}


def parallel_records(keys, worker, concurrency):
    result = {}
    with ThreadPoolExecutor(max_workers=concurrency) as pool:
        futures = {pool.submit(worker, key): key for key in keys}
        for future in as_completed(futures):
            key = futures[future]
            result[key] = future.result()  # fail closed; do not write incomplete output
    return result


def generate(dex_numbers, get=fetch, concurrency=4):
    pokemon = parallel_records(dex_numbers, lambda dex: pokemon_record(get(f"pokemon/{dex}"), dex), concurrency)
    move_ids = sorted({entry["move_id"] for row in pokemon.values() for entry in row["learnset"]})
    moves = parallel_records(move_ids, lambda mid: move_record(get(f"move/{mid}"), mid, get), concurrency)
    return {"schema": 1, "source": BASE, "version_group": VERSION_GROUP,
            "machine_level_policy": 100,
            "pokemon": [pokemon[dex] for dex in sorted(pokemon)],
            "moves": [moves[mid] for mid in move_ids]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dex", type=int, nargs="+", metavar="N",
                        help="write a separate subset preview, never overwrite full dataset")
    parser.add_argument("--workers", type=int, default=4)
    args = parser.parse_args()
    if args.workers not in range(1, 9):
        parser.error("--workers must be 1..8")
    ids = sorted(set(args.dex)) if args.dex else list(range(1, DEX_COUNT + 1))
    if not ids or ids[0] < 1 or ids[-1] > DEX_COUNT:
        parser.error("Dex IDs must be 1..386")
    out = OUTPUT if not args.dex else OUTPUT.with_name("contest-moves-dp-preview.json")
    data = generate(ids, concurrency=args.workers)
    encoded = (json.dumps(data, ensure_ascii=True, separators=(",", ":")) + "\n").encode("utf-8")
    # The existing PUT protocol rejects files larger than 4 MiB.
    if len(encoded) > 4 * 1024 * 1024:
        raise ValueError(f"JSON is {len(encoded)} bytes; exceeds SD PUT protocol limit")
    out.parent.mkdir(parents=True, exist_ok=True)
    temp = out.with_suffix(".json.new")
    temp.write_bytes(encoded)
    os.replace(temp, out)
    print(f"Wrote {out}: {len(ids)} Pokemon, {len(data['moves'])} moves, {len(encoded)} bytes")


if __name__ == "__main__":
    main()
