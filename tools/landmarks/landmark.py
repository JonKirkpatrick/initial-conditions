#!/usr/bin/env python3
"""Makes a landmark from a recipe, and says what is wrong with it. GUIDE.md explains recipes.

    python3 tools/landmarks/landmark.py recipe.json build/landmarks/Basilica          checks it, with pictures
    python3 tools/landmarks/landmark.py recipe.json build/landmarks/Basilica --no-pictures

The folder holds landmark.json, and perhaps photos.json. The model, report.txt and pictures.png go there as well.
The exit code is 0 only if every check passed. Nothing in a recipe is run: it is only numbers and names.
"""
import difflib, fcntl, json, math, os, re, shutil, subprocess, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
LIBRARY = {m["name"]: m for m in json.loads((ROOT / "bin/building_materials.json").read_text())}
MOST_BYTES, MOST_SHAPES, MOST_MATERIALS, MOST_TRIANGLES, FAR = 200_000, 120, 16, 12_000, 400.0
SIDES = ("+x", "-x", "+y", "-y")

problems, advice, used = [], [], set()
def wrong(where, text): problems.append(f"{where}: {text}")

# ---- What a recipe may hold ----

def number(at, v, low=-FAR, high=FAR, whole=False):
    if isinstance(v, bool) or not isinstance(v, (int, float)) or not math.isfinite(v): return wrong(at, f"has to be a number, not {json.dumps(v)[:60]}")
    if not low <= v <= high: return wrong(at, f"is {v:g}, and has to be from {low:g} to {high:g}")
    if whole and v != int(v): return wrong(at, "has to be a whole number")
    return True
def numbers(at, v, what, count):
    if not isinstance(v, list) or len(v) != count: return wrong(at, f"has to be {what}, not {json.dumps(v)[:80]}")
    return all([number(f"{at}[{i}]", x) for i, x in enumerate(v)])
def span(at, v, pairs, what):
    """Pairs of numbers, the smaller one first"""
    if not numbers(at, v, what, 2 * pairs): return
    return all([v[2 * i] < v[2 * i + 1] or wrong(at, f"{v[2 * i]:g} has to be less than {v[2 * i + 1]:g}: it is {what}") for i in range(pairs)])
def points(at, v, least, most, count=2, what="[x, y]"):
    if not isinstance(v, list) or not least <= len(v) <= most: return wrong(at, f"has to be a list of {least} to {most} points {what}")
    return all([numbers(f"{at}[{i}]", p, what, count) for i, p in enumerate(v)])
def choice(at, v, of): return True if isinstance(v, str) and v in of else wrong(at, f"is {json.dumps(v)[:60]}, and has to be one of: {', '.join(of)}")
def material(at, v):
    if isinstance(v, str) and v in LIBRARY: used.add(v); return True
    near = difflib.get_close_matches(str(v), LIBRARY, 3, .4)
    return wrong(at, f"there is no material {json.dumps(v)[:60]} in the library" + (f". Perhaps {' or '.join(near)}?" if near else ""))
def crosses(p):
    """Whether an outline crosses itself"""
    n = len(p); turn = lambda a, b, c: (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
    return any(turn(a, b, c) * turn(a, b, d) < 0 and turn(c, d, a) * turn(c, d, b) < 0 for i in range(n) for j in range(i + 2, n) if (j + 1) % n != i
               for a, b, c, d in [(p[i], p[(i + 1) % n], p[j], p[(j + 1) % n])])

def outline(at, v, most=60):
    if points(at, v, 3, most) and crosses(v): wrong(at, "crosses itself")

def check_opening(at, o, sides):
    if not fields(at, o, OPENING_NEEDS, OPENING_MAY): return
    for s in o["on"] if isinstance(o["on"], list) and o["on"] else [o["on"]]:
        if isinstance(sides, int): number(at + ".on", s, 0, sides - 1, True)
        else: choice(at + ".on", s, sides)
    a = o["at"]
    if isinstance(a, dict):
        if fields(at + ".at", a, ["count", "gap"], ["middle"]): number(at + ".at.count", a["count"], 1, 60, True); number(at + ".at.gap", a["gap"], .2, 100); number(at + ".at.middle", a.get("middle", 0))
    else:
        for x in a if isinstance(a, list) and len(a) <= 60 else [a]: number(at + ".at", x)
    for z in o["z"] if isinstance(o["z"], list) and 1 <= len(o["z"]) <= 60 else [o["z"]]: number(at + ".z", z, -5)
    if numbers(at + ".size", o["size"], "[width, height]", 2) and min(o["size"]) < .15: wrong(at + ".size", "is less than 0.15 m, which nobody can see")
    for k in ("pane", "frame", "bar"):
        if k in o: material(f"{at}.{k}", o[k])
    if "shape" in o: choice(at + ".shape", o["shape"], ("flat", "round", "pointed", "circle"))
    if "frame_width" in o: number(at + ".frame_width", o["frame_width"], .05, 3)
    if "out" in o: number(at + ".out", o["out"], .03, 2)
    if "bars" in o and numbers(at + ".bars", o["bars"], "[upright ones, level ones]", 2): [number(at + ".bars", x, 0, 12, True) for x in o["bars"]]

OPENING_NEEDS, OPENING_MAY = ["on", "at", "z", "size", "pane"], ["shape", "frame", "frame_width", "out", "bars", "bar", "sill", "clock", "note"]
def fields(at, v, needs, may=()):
    if not isinstance(v, dict): return wrong(at, "has to be an object with " + ", ".join(needs))
    good = True
    for k in needs:
        if k not in v: good = wrong(at, f'"{k}" is missing')
    for k in v:
        if k not in needs and k not in may: good = wrong(at, f'does not know "{k}". It may have: {", ".join([*needs, *may])}')
    return good

def check_walls(at, s, sides):
    """What the walls of a shape may carry"""
    if "openings" in s:
        if not isinstance(s["openings"], list) or len(s["openings"]) > 30: wrong(at + ".openings", "has to be a list of at most 30")
        else: [check_opening(f"{at}.openings[{i}]", o, sides) for i, o in enumerate(s["openings"])]
    if "bands" in s:
        if not isinstance(s["bands"], list) or len(s["bands"]) > 20: return wrong(at + ".bands", "has to be a list of at most 20")
        for i, b in enumerate(s["bands"]):
            a = f"{at}.bands[{i}]"
            if fields(a, b, ["z", "height", "out", "material"]): number(a + ".z", b["z"], -5); number(a + ".height", b["height"], .05, 20); number(a + ".out", b["out"], .03, 4); material(a + ".material", b["material"])
    if "corners" in s and fields(at + ".corners", s["corners"], ["width", "material"], ["out"]):
        c = s["corners"]; number(at + ".corners.width", c["width"], .1, 10); number(at + ".corners.out", c.get("out", .12), .03, 1); material(at + ".corners.material", c["material"])
    if "patches" in s:
        if not isinstance(s["patches"], list) or not 1 <= len(s["patches"]) <= 3: wrong(at + ".patches", "has to be a list of 1 to 3 materials")
        else: [material(at + ".patches", m) for m in s["patches"]]

WALLS = ["top", "openings", "bands", "corners", "patches"]
KINDS = { # What each has to have and may have, besides the word itself
    "box": (["z", "wall"], WALLS), "outline": (["z", "wall"], WALLS), "profile": (["along", "between", "wall"], ["top", "openings"]),
    "roof": (["over", "z", "height", "material"], ["ridge", "high", "overhang", "gable"]), "round": (["rings", "wall"], ["sides", "top", "turn"]),
    "columns": (["count", "radius", "z", "wall"], ["sides", "trim"]), "steps": (["z", "down", "count", "wall"], ["top"]),
    "beam": (["thick", "wall"], []), "cross": (["height", "facing", "wall"], []), "statue": (["height", "facing", "wall"], [])}
def kind_of(s): return [k for k in KINDS if isinstance(s, dict) and k in s]

def check_shape(at, s):
    kinds = kind_of(s)
    if len(kinds) != 1: return wrong(at, f"has to have exactly one of: {', '.join(KINDS)}")
    kind = kinds[0]; needs, may = KINDS[kind]
    if not fields(at, s, [kind, *needs], [*may, "mirror", "also", "note"]): return
    for k in ("wall", "top", "material", "gable", "trim"):
        if k in s: material(f"{at}.{k}", s[k])
    heights = lambda: span(at + ".z", s["z"], 1, "[lower z, upper z]") and number(at + ".z", s["z"][0], -5)
    if kind == "box": span(at + ".box", s["box"], 2, "[x from, x to, y from, y to]"); heights(); check_walls(at, s, SIDES)
    elif kind == "outline":
        if s["outline"] != "footprint": outline(at + ".outline", s["outline"])
        heights(); check_walls(at, s, len(s["outline"]) if isinstance(s["outline"], list) else 60)
    elif kind == "profile":
        outline(at + ".profile", s["profile"]); choice(at + ".along", s["along"], ("x", "y")); span(at + ".between", s["between"], 1, "[from, to] across the way it runs")
        check_walls(at, s, ("+y", "-y") if s["along"] == "x" else ("+x", "-x"))
    elif kind == "roof":
        choice(at + ".roof", s["roof"], ("gable", "hip", "pyramid", "shed", "barrel")); span(at + ".over", s["over"], 2, "[x from, x to, y from, y to]"); number(at + ".z", s["z"], -5); number(at + ".height", s["height"], .1, 100)
        if "overhang" in s: number(at + ".overhang", s["overhang"], 0, 5)
        if s["roof"] in ("gable", "hip", "barrel"): choice(at + ".ridge", s.get("ridge"), ("x", "y"))
        if s["roof"] == "shed": choice(at + ".high", s.get("high"), SIDES)
    elif kind == "round":
        numbers(at + ".round", s["round"], "[x, y]", 2); number(at + ".sides", s.get("sides", 16), 3, 48, True); number(at + ".turn", s.get("turn", 0), -360, 360)
        if points(at + ".rings", s["rings"], 2, 24, what="[z, radius]"):
            for i, (z, r) in enumerate(s["rings"]): number(f"{at}.rings[{i}][0]", z, -5); number(f"{at}.rings[{i}][1]", r, 0, 200)
            if any(b[0] < a[0] for a, b in zip(s["rings"], s["rings"][1:])): wrong(at + ".rings", "have to go upwards")
            if any(a[1] == b[1] == 0 for a, b in zip(s["rings"], s["rings"][1:])): wrong(at + ".rings", "has two rings without any width, one after the other")
    elif kind == "columns":
        points(at + ".columns", s["columns"], 2, 2); number(at + ".count", s["count"], 1, 40, True); number(at + ".radius", s["radius"], .05, 6); heights(); number(at + ".sides", s.get("sides", 8), 3, 24, True)
    elif kind == "steps":
        span(at + ".steps", s["steps"], 2, "[x from, x to, y from, y to]"); heights(); choice(at + ".down", s["down"], SIDES); number(at + ".count", s["count"], 1, 40, True)
    elif kind == "beam":
        if points(at + ".beam", s["beam"], 2, 2, 3, "[x, y, z]") and math.dist(*s["beam"]) < .05: wrong(at + ".beam", "has no length")
        number(at + ".thick", s["thick"], .03, 10)
    else: numbers(f"{at}.{kind}", s[kind], "[x, y, z]", 3); number(at + ".height", s["height"], .3, 60); choice(at + ".facing", s["facing"], SIDES)
    if "mirror" in s and fields(at + ".mirror", s["mirror"], [], ["x", "y"]):
        if len(s["mirror"]) != 1: wrong(at + ".mirror", 'has to be {"x": ...} or {"y": ...}')
        for v in s["mirror"].values(): number(at + ".mirror", v)
    if "also" in s: points(at + ".also", s["also"], 1, 40, what="[how far along x, along y]")
    if "note" in s and not (isinstance(s["note"], str) and len(s["note"]) < 120): wrong(at + ".note", "has to be a short text")

def check_recipe(r, about):
    """Whether it can be built at all. Everything has a place in it, so that a mistake can be found"""
    if not fields("recipe", r, ["name", "front", "shapes"], ["note"]): return
    if r["name"] != about["name"]: wrong("name", f"has to be {about['name']}")
    choice("front", r["front"], SIDES)
    if not isinstance(r["shapes"], list) or not 1 <= len(r["shapes"]) <= MOST_SHAPES: return wrong("shapes", f"has to be a list of 1 to {MOST_SHAPES} shapes")
    for i, s in enumerate(r["shapes"]): check_shape(f"shapes[{i}]" + (f" ({s['note'][:40]})" if isinstance(s, dict) and isinstance(s.get("note"), str) else ""), s)
    if len(used) > MOST_MATERIALS: wrong("materials", f"it uses {len(used)}, and may use {MOST_MATERIALS}")

# ---- Building and measuring ----

def judge(r, m, about):
    def name(i): s = r["shapes"][i]; return f"shapes[{i}] ({s.get('note') or kind_of(s)[0]})"
    if m["triangles"] > MOST_TRIANGLES: wrong("triangles", f"there are {m['triangles']}, and may be {MOST_TRIANGLES}. Most are in {', '.join(f'{name(i)}: {n}' for i, n in m['heaviest'])}")
    if m["triangles"] < 250: wrong("triangles", f"there are only {m['triangles']}, which looks bare. Add windows, doors, bands and what makes it special")
    for l in m["loose"][:8]: wrong(name(l["shape"]), f"floats: it is {l['gap']:.2f} m away from everything else. Move it until it overlaps something, or reaches the ground at z = 0")
    for i, k, text in m["openings"][:12]: wrong(f"{name(i)}.openings[{k}]", text)
    for i, j, where in m["flicker"][:8]: wrong(name(i), f"has a face in the same plane as one of {name(j)}, near {where}, in another material. They would flicker: move one of them by at least 0.05 m")
    if m["covers"] < .80: wrong("footprint", f"its walls stand on only {m['covers']:.0%} of the real footprint. Much of what is missing is near {m['lacks']}")
    if m["spills"] > .20: wrong("footprint", f"walls that cover {m['spills']:.0%} of its size stand outside the real footprint, much of it near {m['outside']}. Steps and columns do not count")
    try: known = float(re.match(r"[\d.]+", about["tags"]["height"])[0])
    except (KeyError, TypeError, ValueError): known = None
    if known and not .8 * known <= m["height"] <= 1.25 * known: wrong("height", f"it is {m['height']:.1f} m high, and the map says {known:g} m")

def blender():
    """Where Blender is, or None"""
    return shutil.which("blender") or next((p for p in ("/Applications/Blender.app/Contents/MacOS/Blender",) if os.access(p, os.X_OK)), None)

def build(r, folder, pictures):
    (folder / "recipe.json").write_text(json.dumps(r, indent=1, ensure_ascii=False))
    for old in [*folder.glob("view_*.png"), folder / "pictures.png", folder / "model.glb", folder / "measured.json"]: old.unlink(missing_ok=True)
    command = [blender(), "-b", "-t", str(max((os.cpu_count() or 4) // 2, 1)), "--factory-startup", "--python", str(ROOT / "tools/landmarks/build.py"), "--", str(folder), *(["pictures"] if pictures else [])]
    with open(folder.parent / "blender.lock", "w") as lock, open(folder / "blender.log", "w") as log:
        if pictures: fcntl.flock(lock, fcntl.LOCK_EX)  # One at a time: they take half of the processor
        subprocess.run(command, stdout=log, stderr=log, timeout=300, preexec_fn=lambda: os.nice(10))  # The game comes first
    if not (folder / "measured.json").exists() or not (folder / "model.glb").exists():
        lines = [l for l in (folder / "blender.log").read_text(errors="replace").splitlines() if "Error" in l]
        return wrong("building", f"it could not be built: {lines[-1] if lines else 'see blender.log'}")
    return json.loads((folder / "measured.json").read_text())

def sheet(folder, views):
    from PIL import Image, ImageDraw
    W, H = 640, 480
    page = Image.new("RGB", (W * 3, H * math.ceil(len(views) / 3))); d = ImageDraw.Draw(page)
    for i, (file, text) in enumerate(views):
        x, y = i % 3 * W, i // 3 * H
        page.paste(Image.open(folder / file).convert("RGB"), (x, y)); d.rectangle((x, y, x + W, y + 16), fill="black"); d.text((x + 6, y + 2), text, fill="white")
    page.save(folder / "pictures.png")

def main():
    arguments = [a for a in sys.argv[1:] if not a.startswith("--")]
    if len(arguments) != 2: sys.exit(__doc__)
    folder = Path(arguments[1]).resolve(); about = json.loads((folder / "landmark.json").read_text()); text = Path(arguments[0]).read_bytes()
    if len(text) > MOST_BYTES: sys.exit("FAILED: the recipe is too long")
    try: r = json.loads(text)
    except (ValueError, RecursionError) as e: sys.exit(f"FAILED: this is not JSON: {e}")
    lines, m, pictures = [], None, "--no-pictures" not in sys.argv
    check_recipe(r, about)
    if not problems and (m := build(r, folder, pictures)):
        judge(r, m, about)
        lines.append(f"{about['title']}: {m['height']:.1f} m high, {m['triangles']} triangles, {len(used)} materials, {m['solids']} solid shapes, covers {m['covers']:.0%} of its footprint and {m['spills']:.0%} beside it")
        if pictures: sheet(folder, m["views"]); lines.append(f"Pictures: {folder / 'pictures.png'}")
    lines += [f"Hint     {a}" for a in advice] + [f"PROBLEM  {p}" for p in problems[:25]] + ([f"... and {len(problems) - 25} more"] if len(problems) > 25 else [])
    lines.append("ALL CHECKS PASSED" if not problems else f"FAILED: {len(problems)} to put right")
    print("\n".join(lines)); (folder / "report.txt").write_text("\n".join(lines) + "\n")
    sys.exit(bool(problems))

if __name__ == "__main__": main()
