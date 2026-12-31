#!/usr/bin/env python3
"""Stands in for uv and Landfall in tests/engine/NewLocation.cpp: makes a small round island, without downloading anything.

It takes the same arguments, and leaves the same files behind. A region called Trouble fails, as when a service is busy.
"""

import json
import re
import sys
import time
import tomllib
from array import array
from pathlib import Path

SIDE, TEXEL = 257, 4.0

words = sys.argv[sys.argv.index("build") + 1:]
recipe = tomllib.loads(Path(words[0]).read_text())
out = Path(words[words.index("--out") + 1])
name = recipe["name"]
rows, cols = (recipe["tiles"][k][1] + 1 for k in ("rows", "cols"))
assert re.fullmatch(r"[A-Za-z][A-Za-z0-9]{0,39}", name)

print(f"{name}: {cols} by {rows} tiles")
print("Asking OpenStreetMap for roads, water and buildings")
print("  5 MB of 20")
time.sleep(0.5)
if name == "Trouble":
    sys.exit("overpass-api.de: it is too busy. Try again in a few minutes")

tiles = out / name / "tiles" / name
tiles.mkdir(parents=True, exist_ok=True)
middle = cols * 512.0, rows * 512.0
for row in range(rows):
    for col in range(cols):
        heights = array("f")
        for z in range(SIDE):
            for x in range(SIDE):
                away = ((col * 1024 + x * TEXEL - middle[0]) ** 2 + (row * 1024 + z * TEXEL - middle[1]) ** 2) ** 0.5
                heights.append(max(min((900.0 - away) * 0.06, 25.0), -16.0))
        (tiles / f"tile_{row}_{col}.bin").write_bytes(heights.tobytes())
(out / name / f"{name.lower()}_manifest.json").write_text(json.dumps({
    "schemaVersion": 2, "name": name, "worldOriginLatLon": [recipe["frame"]["north"], recipe["frame"]["west"]],
    "tileBoundsUpperLeft": {"row": 0, "col": 0}, "tileBoundsLowerRight": {"row": rows - 1, "col": cols - 1},
    "tileDirectory": f"./tiles/{name}", "channels": ["height", "roads", "water", "cover"], "madeBy": "landfall"}))
print(f"Written to {out / name} after 1 s")
