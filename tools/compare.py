#!/usr/bin/env python3
"""Compares two folders made by "make play NAME=same". They must be the same to the last pixel and digit.

    python3 tools/compare.py build/tests/tools/pictures/before build/tests/tools/pictures/after
"""

import sys
from pathlib import Path
from PIL import Image, ImageChops

before, after = map(Path, sys.argv[1:3])
names = {p.name for p in before.iterdir()} | {p.name for p in after.iterdir()}
different = 0
for name in sorted(names):
    a, b = before / name, after / name
    if not a.exists() or not b.exists():
        print(f"{name}: only in {a.parent if a.exists() else b.parent}")
    elif name.endswith(".png"):
        one, two = Image.open(a).convert("RGB"), Image.open(b).convert("RGB")
        if one.size != two.size:
            print(f"{name}: another size")
        elif (box := (change := ImageChops.difference(one, two)).getbbox()):
            worst = max(high for _, high in change.getextrema())
            count = sum(1 for p in change.getdata() if any(p))
            print(f"{name}: {count} pixels differ, by up to {worst}, within {box}")
        else:
            continue
    elif a.read_bytes() != b.read_bytes():
        one, two = a.read_text().splitlines(), b.read_text().splitlines()
        lines = [i for i, (x, y) in enumerate(zip(one, two)) if x != y]
        print(f"{name}: {len(lines)} lines differ, of {len(one)} and {len(two)}")
        for i in lines[:3]:
            print(f"    line {i + 1}: {one[i]}\n    {' ' * len(str(i + 1))}   now: {two[i]}")
    else:
        continue
    different += 1
print(f"{len(names)} files, {different} different")
sys.exit(different != 0 or len(names) == 0)
