#!/usr/bin/env python3
"""Whether the example passes landmark.py, and whether it notices what is spoiled in it.

    python3 tools/landmarks/test.py
"""
import copy, json, re, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
CHAPEL, ABOUT = (json.loads((HERE / "examples/Chapel" / n).read_text()) for n in ("recipe.json", "landmark.json"))
AT = {s["note"]: i for i, s in enumerate(CHAPEL["shapes"])}

def put(*path):
    """Puts the last of these where the others lead. The first is the note of a shape"""
    def change(r, about):
        r = r["shapes"][AT[path[0]]]
        for k in path[1:-2]: r = r[k]
        r[path[-2]] = path[-1]
    return change
def add(shape): return lambda r, about: r["shapes"].append(shape)
def about(**what): return lambda r, a: a.update(what)

CASES = { # What is done to the chapel, and what has to be in the answer
    "a material of its own": (put("nave", "wall", "#ff0000"), 'there is no material "#ff0000" in the library'),
    "a material that is nearly right": (put("nave", "wall", "StoneGray"), "Perhaps StoneGrey"),
    "code for a name": (lambda r, a: r.update(name="__import__('os')"), "name: has to be Chapel"),
    "an unknown word": (put("nave", "script", "x"), 'does not know "script"'),
    "text for a number": (put("tower", "z", ["0", 17]), "has to be a number"),
    "no number at all": (put("spire", "height", float("nan")), "has to be a number"),
    "a box inside out": (put("nave", "box", [6, -6, -15, 11]), "has to be less than"),
    "an outline that crosses itself": (put("vestry with many sides", "outline", [[6, -14], [10, -10], [10, -14], [6, -10]]), "crosses itself"),
    "a shape that floats": (put("statue", "statue", [-5, 14, 3]), "floats"),
    "two shapes that hold on to each other in the air": (lambda r, a: [r["shapes"].append({"box": b, "z": z, "wall": "StoneGrey"}) for b, z in (([20, 22, 0, 2], [5, 7]), ([21, 23, 0, 2], [6, 8]))], "floats"),
    "a window beyond its wall": (put("nave", "openings", 0, "at", 14), "does not fit on its wall"),
    "a window above its wall": (put("nave", "openings", 0, "z", 7), "does not fit on its wall"),
    "windows on top of each other": (put("tower", "openings", 2, "at", [-.3, .3]), "overlaps"),
    "a window inside another shape": (put("vestry with many sides", "openings", 0, "on", 4), "can't be seen"),
    "a side that isn't there": (put("vestry with many sides", "openings", 0, "on", 7), "has to be from 0 to 4"),
    "walls that flicker": (add({"box": [-4, 4, -10, 11], "z": [0, 7], "wall": "StonePale"}), "would flicker"),
    "too small": (lambda r, a: a.update(footprint=[[-12, -15], [12, -15], [12, 15], [-12, 15]]), "of the real footprint"),
    "too large": (add({"box": [5, 20, -12, 5], "z": [0, 6], "wall": "StonePale"}), "outside the real footprint"),
    "far too low": (lambda r, a: a["tags"].update(height="60 m"), "the map says 60 m"),
    "too many triangles": (put("nave", "openings", 0, {"on": ["+x", "-x"], "at": {"count": 24, "gap": 1.0}, "z": [.9, 2.2, 3.5, 4.8, 6.1], "size": [.5, .8], "shape": "round", "pane": "GlassDark", "frame": "StonePale", "frame_width": .1}), "triangles: there are"),
    "too many materials": (put("nave", "patches", ["BrickRed", "BrickRedDark", "BrickRedLight"]), "and may use 16"),
}

def check(recipe, landmark):
    with tempfile.TemporaryDirectory(prefix="landmark-") as folder:
        folder = Path(folder); place = folder / "Chapel"; place.mkdir(); (place / "landmark.json").write_text(json.dumps(landmark)); (folder / "r.json").write_text(json.dumps(recipe))
        run = subprocess.run([sys.executable, HERE / "landmark.py", folder / "r.json", place, "--no-pictures"], capture_output=True, text=True)
    return run.returncode, run.stdout + run.stderr

def main():
    jobs = [("the example", CHAPEL, ABOUT, None)]
    for name, (change, want) in CASES.items():
        r, a = copy.deepcopy((CHAPEL, ABOUT)); change(r, a); jobs.append((name, r, a, want))
    failed = 0
    with ThreadPoolExecutor(6) as pool:
        for (name, _, _, want), (code, text) in zip(jobs, pool.map(lambda j: check(*j[1:3]), jobs)):
            good = code == 0 if want is None else code == 1 and want in text and "Traceback" not in text
            failed += not good; print(f"{'PASS' if good else 'FAIL'}  {name}")
            if not good or "-v" in sys.argv: print("      " + text.strip().replace("\n", "\n      "))
    print(f"{failed} failed"); sys.exit(failed != 0)

if __name__ == "__main__": main()
