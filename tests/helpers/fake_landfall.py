#!/usr/bin/env python3
"""Stands in for Landfall in tests/engine/NewLocation.cpp: makes a small round island, without downloading anything.

It takes the same arguments, says the same about itself, and leaves a region file behind, packed as simply as the format allows. A region called Trouble fails, as when a service is busy.
"""

import json
import re
import struct
import sys
import time
import tomllib
import zlib
from array import array
from pathlib import Path

SIDE, TEXEL = 257, 4.0

if sys.argv[1] == "version":
    # A file beside it says which regions it claims to write
    beside = Path(sys.argv[0]).resolve().parent / "format"
    print("landfall 9.8.7")
    print("region format " + (beside.read_text().strip() if beside.exists() else "1"))
    sys.exit()

sys.stdout.reconfigure(line_buffering=True)
words = sys.argv[sys.argv.index("build") + 1:]
recipe = tomllib.loads(Path(words[0]).read_text(encoding="utf-8"))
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

middle = cols * 512.0, rows * 512.0
parts = {}
for row in range(rows):
    for col in range(cols):
        heights = array("f")
        for z in range(SIDE):
            for x in range(SIDE):
                away = ((col * 1024 + x * TEXEL - middle[0]) ** 2 + (row * 1024 + z * TEXEL - middle[1]) ** 2) ** 0.5
                heights.append(max(min((900.0 - away) * 0.06, 25.0), -16.0))
        parts[b"HGHT", row, col] = heights.tobytes()
north, west = recipe["frame"]["north"], recipe["frame"]["west"]
parts[b"INFO", 0, 0] = json.dumps({
    "id": "f" * 32, "title": recipe["title"], "author": "", "made": "2027-01-01", "outline": [north, west, north - rows * 0.0092, west + cols * 0.021], "credits": [],
    "land": {"name": name, "worldOriginLatLon": [north, west], "tileBoundsUpperLeft": {"row": 0, "col": 0},
             "tileBoundsLowerRight": {"row": rows - 1, "col": cols - 1}, "channels": ["height", "roads", "water", "cover"], "madeBy": "landfall"}}).encode()
parts[b"PICT", 0, 0] = struct.pack("<HH", 64, 64) + bytes([60, 120, 90]) * 64 * 64

body, lines = b"", b""
for (kind, row, col), data in sorted(parts.items()):
    packed = zlib.compress(data)
    lines += struct.pack("<4siiIQIIII", kind, row, col, 1, 80 + len(body), len(packed), len(data), zlib.crc32(packed), 0)
    body += packed
pointer = struct.pack("<QQIII", 1, 80 + len(body), len(parts), zlib.crc32(lines), 0)
(out / f"{name}.region").write_bytes(b"\x89RGN\r\n\x1a\n" + struct.pack("<II", 1, 0) + bytes(32) + pointer + struct.pack("<I", zlib.crc32(pointer)) + body + lines)
print(f"Written to {out / name}.region after 1 s")
