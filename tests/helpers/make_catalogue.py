#!/usr/bin/env python3
"""Makes a small folder like initial-conditions-assets for the tests, from models of the game.

    make_catalogue.py bin/models folder
"""
import hashlib, json, sys, zipfile
from pathlib import Path
models, folder = Path(sys.argv[1]), Path(sys.argv[2])
WHAT = [  # id, page in Wikidata, title, another name, tags, model, version
    ("way-990000001", "Q990000001", "Testing Basilica", "Château d'Essai", ["church", "historic"], "basilica.glb", 1),
    ("way-990000002", "Q990000002", "Tower of Trials", "", ["tower"], "cabot_tower.glb", 2),
    ("way-990000003", None, "Rooms for Tests", "", ["culture"], "the_rooms.glb", 1),
    ("way-990000004", None, "Damaged House", "", ["home"], "campfire.glb", 1)]
PIXEL = bytes.fromhex("89504e470d0a1a0a0000000d4948445200000001000000010802000000907753de0000000c49444154789c63989a930700032401915f9a87a80000000049454e44ae426082")
listed = []; (folder / "dist").mkdir(parents=True, exist_ok=True)
with zipfile.ZipFile(folder / "dist/pictures.zip", "w", zipfile.ZIP_STORED) as pack:
    for name, page, title, also, tags, model, version in WHAT:
        place = folder / "landmarks" / name; place.mkdir(parents=True, exist_ok=True)
        about = {"id": name, "kind": "landmark", "version": version, "title": title, "also": [{"name": also}] if also else [], "description": "Made for the tests", "where": "St. John's, Newfoundland", "tags": tags,
                 "style": "Plain", "size": {"width": 30, "depth": 50, "height": 20}, "maker": "someone", "licence": "CC-BY-4.0", "place": {"osm": name.replace("-", "/"), "wikidata": page, "latitude": 47.5, "longitude": -52.7, "turned": 0}}
        held = {"asset.json": json.dumps(about).encode(), "recipe.json": b"{}", "credits.json": b"[]", "model.glb": (models / model).read_bytes(), "picture.png": PIXEL}
        for n, b in held.items(): (place / n).write_bytes(b)
        listed.append({**about, "path": f"landmarks/{name}", "files": {n: {"bytes": len(b), "sha256": hashlib.sha256(b).hexdigest()} for n, b in held.items()}})
        pack.writestr(f"{name}.jpg", PIXEL)  # The game looks at what is in it, not at the name
(folder / "landmarks/way-990000004/model.glb").write_bytes(b"glTF, but not as it was")
(folder / "dist/index.json").write_text(json.dumps({"format": 1, "commit": "0" * 40, "files_at": "https://raw.githubusercontent.com/someone/assets/0/", "assets": listed}))
