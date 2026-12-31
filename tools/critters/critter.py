#!/usr/bin/env python3
"""Makes a four-legged critter from a recipe, and says what is wrong with it. GUIDE.md explains recipes.

    python3 tools/critters/critter.py badger.json              checks it, with pictures
    python3 tools/critters/critter.py badger.json --no-pictures

What it makes goes to build/critters/<name>: the model, its lines for animals.json and species.json, report.txt and
pictures.png. The exit code is 0 only if every check passed. Nothing in a recipe is run: it is only numbers and names.
"""
import fcntl, json, math, os, re, shlex, shutil, subprocess, sys, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
OUT = ROOT / "build" / "critters"
HEX = re.compile(r"#[0-9a-fA-F]{6}")
MOST_BYTES, FAR = 200_000, 6.0  # Of a recipe, and metres that anything may be from the origin

problems, advice = [], []
def wrong(where, text): problems.append(f"{where}: {text}")

# ---- What a recipe may hold ----

def number(at, v, low, high):
    if isinstance(v, bool) or not isinstance(v, (int, float)) or not math.isfinite(v): return wrong(at, f"has to be a number, not {json.dumps(v)}")
    if not low <= v <= high: return wrong(at, f"is {v:g}, and has to be from {low:g} to {high:g}")
    return True
def numbers(at, v, ranges, what):
    if not isinstance(v, list) or len(v) != len(ranges): return wrong(at, f"has to be {what}, not {json.dumps(v)[:80]}")
    return all([number(f"{at}[{i}]", x, *r) for i, (x, r) in enumerate(zip(v, ranges))])
PLACE = [(-FAR, FAR)] * 3
def place(at, v): return numbers(at, v, PLACE, "[x, y, z]")
def fields(at, v, needs, may=()):
    if not isinstance(v, dict): return wrong(at, "has to be an object with " + ", ".join(needs))
    good = True
    for k in needs:
        if k not in v: good = wrong(at, f'"{k}" is missing')
    for k in v:
        if k not in needs and k not in may: good = wrong(at, f'does not know "{k}". It may have: {", ".join([*needs, *may])}')
    return good
def choice(at, v, of):
    return True if isinstance(v, str) and v in of else wrong(at, f"is {json.dumps(v)[:60]}, and has to be one of: {', '.join(of)}")

def check_colour(at, v, colours):
    return choice(at, v, colours)
def check_paint(at, v, colours):
    if isinstance(v, str): return check_colour(at, v, colours)
    if isinstance(v, dict) and "coat" in v and "base" not in v: # A coat on its own will do
        v["base"] = {k: v.pop(k) for k in ("coat", "shift", "seed", "patches") if k in v}
    if not fields(at, v, ["base"], ["rules"]): return
    base = v["base"]
    if isinstance(base, str): check_colour(at + ".base", base, colours)
    elif fields(at + ".base", base, ["coat"], ["shift", "seed", "patches"]):
        if not isinstance(base["coat"], list) or len(base["coat"]) != 3: wrong(at + ".base.coat", "has to be three colours: [dark, middle, light]")
        else: [check_colour(f"{at}.base.coat[{i}]", c, colours) for i, c in enumerate(base["coat"])]
        for k, r in (("shift", (-1, 1)), ("seed", (0, 1000)), ("patches", (.5, 30))):
            if k in base: number(f"{at}.base.{k}", base[k], *r)
    rules = v.get("rules", [])
    if not isinstance(rules, list) or len(rules) > 12: return wrong(at + ".rules", "has to be a list of at most 12 rules")
    for i, r in enumerate(rules):
        a = f"{at}.rules[{i}]"
        if not fields(a, r, ["colour", "where"]): continue
        check_colour(a + ".colour", r["colour"], colours)
        w = r["where"]
        if not fields(a + ".where", w, [], ["up", "front", "side", "x", "y", "z", "spots", "stripes"]): continue
        if not w: wrong(a + ".where", "is empty")
        for k in ("up", "front", "side", "x", "y", "z"):
            if k in w and numbers(f"{a}.where.{k}", w[k], [(-FAR, FAR)] * 2, "[from, to]") and w[k][0] >= w[k][1]: wrong(f"{a}.where.{k}", "the first number has to be the smaller one")
        if "spots" in w and fields(a + ".where.spots", w["spots"], ["size"], ["over", "seed"]):
            number(a + ".where.spots.size", w["spots"]["size"], .01, 2)
            for k, l in (("over", (-1, 1)), ("seed", (0, 1000))):
                if k in w["spots"]: number(f"{a}.where.spots.{k}", w["spots"][k], *l)
        if "stripes" in w and fields(a + ".where.stripes", w["stripes"], ["along", "every"], ["share", "start", "wobble"]):
            s = w["stripes"]
            choice(a + ".where.stripes.along", s["along"], ["x", "y", "z"]); number(a + ".where.stripes.every", s["every"], .02, 3)
            for k, l in (("share", (.05, .95)), ("start", (-FAR, FAR)), ("wobble", (0, .5))):
                if k in s: number(f"{a}.where.stripes.{k}", s[k], *l)

EVERY = ["note", "mirror", "near_only"]
def check_shape(at, s, colours):
    kinds = [k for k in ("ball", "loft", "tube", "spikes") if isinstance(s, dict) and k in s]
    if len(kinds) != 1: return wrong(at, "has to have exactly one of: ball, loft, tube, spikes")
    kind = kinds[0]
    small = (.002, 3)
    if kind == "ball":
        if not fields(at, s, ["ball", "size", "colour"], ["tilt", "taper", "rough", "detail", *EVERY]): return
        place(at + ".ball", s["ball"]); numbers(at + ".size", s["size"], [small] * 3, "[half width, half length, half height]"); check_paint(at + ".colour", s["colour"], colours)
        for k, l in (("tilt", (-180, 180)), ("taper", (-.5, .8)), ("rough", (0, .25))):
            if k in s: number(f"{at}.{k}", s[k], *l)
        if "detail" in s: choice(at + ".detail", s["detail"], ["low", "normal", "high"])
    elif kind == "spikes":
        if not fields(at, s, ["spikes", "size", "count", "length", "colour"], ["thick", "lowest", "back", *EVERY]): return
        place(at + ".spikes", s["spikes"]); numbers(at + ".size", s["size"], [small] * 3, "[half width, half length, half height] of the ball they stand on")
        number(at + ".count", s["count"], 3, 120); number(at + ".length", s["length"], .005, 1)
        if isinstance(s["count"], float): wrong(at + ".count", "has to be a whole number")
        for k, l in (("thick", (.001, .1)), ("lowest", (-1, .9)), ("back", (0, 1))):
            if k in s: number(f"{at}.{k}", s[k], *l)
        c = s["colour"]
        for x in (c if isinstance(c, list) and len(c) == 2 else [c]): check_colour(at + ".colour", x, colours)
    else:
        if not fields(at, s, [kind, "colour"], ["sides", *EVERY]): return
        width = 5 if kind == "loft" else 4
        if not isinstance(s[kind], list) or not 2 <= len(s[kind]) <= 12: return wrong(f"{at}.{kind}", "has to be a list of 2 to 12 rings")
        what = "[x, y, z, half width, half height]" if kind == "loft" else "[x, y, z, radius]"
        good = all([numbers(f"{at}.{kind}[{i}]", q, PLACE + [(.001, 3)] * (width - 3), what) for i, q in enumerate(s[kind])])
        if good:
            for i, (a, b) in enumerate(zip(s[kind], s[kind][1:])):
                if math.dist(a[:3], b[:3]) < .002: wrong(f"{at}.{kind}[{i + 1}]", "is at the same place as the ring before it")
        if "sides" in s and number(at + ".sides", s["sides"], 3, 12) and s["sides"] != int(s["sides"]): wrong(at + ".sides", "has to be a whole number")
        (check_paint if kind == "loft" else check_colour)(at + ".colour", s["colour"], colours)
    for k in ("mirror", "near_only"):
        if k in s and not isinstance(s[k], bool): wrong(f"{at}.{k}", "has to be true or false")
    if "note" in s and not (isinstance(s["note"], str) and len(s["note"]) < 80): wrong(at + ".note", "has to be a short text")
def check_shapes(at, v, colours):
    if not isinstance(v, list) or not 1 <= len(v) <= 24: return wrong(at, "has to be a list of 1 to 24 shapes")
    for i, s in enumerate(v): check_shape(f"{at}[{i}]", s, colours)

MOVES = {"walkSpeed": (.15, 3), "walkTime": (.25, 3), "runSpeed": (.8, 14), "runTime": (.2, 1.5), "turnSpeed": (.5, 4), "gains": (1, 14),
         "bounds": (0, 1.6), "neckDown": (.1, 2.4), "headDown": (0, 1.6), "neckUp": (0, .5)}
HABITS = {"notices": (3, 60), "scares": (1, 40), "safe": (4, 90), "roams": (5, 100), "nearest": (1, 20), "furthest": (2, 40), "grazes": (0.02, 1)}
BODY = ["Rump", "Chest", "Neck", "Head", "Tail"]

def check_recipe(r):
    """Whether it can be built at all. Everything has a place in it, so that a mistake can be found."""
    if not fields("recipe", r, ["name", "colours", "joints", "body", "ears", "eye", "legs", "moves", "habits"], ["note"]): return
    if not isinstance(r["name"], str) or not re.fullmatch(r"[A-Z][A-Za-z]{2,23}", r["name"]): wrong("name", "has to be one word of 3 to 24 letters with a capital first, such as MountainGoat")
    c = r["colours"]
    if not isinstance(c, dict) or not 2 <= len(c) <= 12: return wrong("colours", 'has to be 2 to 12 names, each with a colour such as "#8a5a2b"')
    for k, v in c.items():
        if not re.fullmatch(r"[A-Za-z][A-Za-z0-9]{0,23}", k): wrong("colours", f"{json.dumps(k)[:40]} can't be a name: use letters and digits")
        if not isinstance(v, str) or not HEX.fullmatch(v): wrong(f"colours.{k}", 'has to look like "#8a5a2b"')
    if fields("joints", r["joints"], BODY):
        for k in BODY:
            if place(f"joints.{k}", r["joints"][k]) and abs(r["joints"][k][0]) > 1e-6: wrong(f"joints.{k}", "has to be in the middle, with x = 0")
    if fields("body", r["body"], BODY):
        for k in BODY: check_shapes(f"body.{k}", r["body"][k], c)
    e = r["ears"]
    if fields("ears", e, ["joint"], ["leaf", "shapes"]):
        place("ears.joint", e["joint"])
        if ("leaf" in e) == ("shapes" in e): wrong("ears", 'needs either "leaf" or "shapes"')
        elif "shapes" in e: check_shapes("ears.shapes", e["shapes"], c)
        elif fields("ears.leaf", e["leaf"], ["length", "width", "lean", "outside", "inside"], ["tip", "cup", "pointed"]):
            l = e["leaf"]
            number("ears.leaf.length", l["length"], .01, 1); number("ears.leaf.width", l["width"], .005, .5); place("ears.leaf.lean", l["lean"])
            if l["lean"] == [0, 0, 0]: wrong("ears.leaf.lean", "is no direction")
            if "cup" in l: number("ears.leaf.cup", l["cup"], 0, 1)
            if "pointed" in l and not isinstance(l["pointed"], bool): wrong("ears.leaf.pointed", "has to be true or false")
            for k in ("outside", "inside", "tip"):
                if k in l: check_colour(f"ears.leaf.{k}", l[k], c)
    e = r["eye"]
    if fields("eye", e, ["at", "radius", "iris", "lid"], ["outward"]):
        place("eye.at", e["at"]); number("eye.radius", e["radius"], .01, .2); check_colour("eye.lid", e["lid"], c)
        if not isinstance(e["iris"], str) or not HEX.fullmatch(e["iris"]): wrong("eye.iris", 'has to look like "#c08a30"')
        if "outward" in e: number("eye.outward", e["outward"], .2, 1.2)
    if fields("legs", r["legs"], ["hind", "front", "feet"]):
        for which, names in (("hind", ["hip", "knee", "hock"]), ("front", ["shoulder", "elbow", "wrist"])):
            l, at = r["legs"][which], f"legs.{which}"
            if not fields(at, l, [*names, "toe", "muscle", "thick", "thin", "upper", "middle", "lower"]): continue
            for k in names: place(f"{at}.{k}", l[k])
            numbers(f"{at}.toe", l["toe"], PLACE[:2], "[x, y]"); numbers(f"{at}.muscle", l["muscle"], [(.01, 1)] * 3, "[half width, half length, half height]")
            number(f"{at}.thick", l["thick"], .005, .5); number(f"{at}.thin", l["thin"], .005, .5)
            for k in ("upper", "middle", "lower"): check_paint(f"{at}.{k}", l[k], c)
        f = r["legs"]["feet"]
        if fields("legs.feet", f, ["kind", "size", "colour"], ["length", "claws", "claw_length"]):
            choice("legs.feet.kind", f["kind"], ["paws", "hooves", "soles"]); number("legs.feet.size", f["size"], .008, .5); check_paint("legs.feet.colour", f["colour"], c)
            if "length" in f: number("legs.feet.length", f["length"], .02, 1.2)
            if "claws" in f: check_colour("legs.feet.claws", f["claws"], c)
            if "claw_length" in f: number("legs.feet.claw_length", f["claw_length"], .004, .3)
    if fields("moves", r["moves"], ["walkSpeed", "runSpeed"], [k for k in MOVES if k not in ("walkSpeed", "runSpeed")]):
        for k, v in r["moves"].items(): number(f"moves.{k}", v, *MOVES[k])
    if fields("habits", r["habits"], ["notices", "scares", "safe", "roams", "grazes"], ["nearest", "furthest", "group"]):
        for k, v in r["habits"].items(): number(f"habits.{k}", v, *HABITS.get(k, (1, 8)))
    if problems: return

    # What the numbers have to be to one another
    j, hind, front = r["joints"], r["legs"]["hind"], r["legs"]["front"]
    def order(text, *z):
        if not all(a > b for a, b in zip(z, z[1:])): wrong("joints" if "joints" in text else "legs", f"{text}. They are {', '.join(f'{x:g}' for x in z)}")
    order("the hip has to be higher than the knee, the knee higher than the hock and the hock higher than 0 (z)", hind["hip"][2], hind["knee"][2], hind["hock"][2], 0)
    order("the shoulder has to be higher than the elbow, the elbow higher than the wrist and the wrist higher than 0 (z)", front["shoulder"][2], front["elbow"][2], front["wrist"][2], 0)
    order("from front to back the joints have to be Head, Neck, Tail (y)", j["Head"][1], j["Neck"][1], j["Tail"][1])
    order("the knee has to be further ahead than the hip, since hind knees point forward (y)", hind["knee"][1], hind["hip"][1])
    order("the knee has to be further ahead than the hock (y)", hind["knee"][1], hind["hock"][1])
    order("the elbow has to be further back than the shoulder, since elbows point backward (y)", front["shoulder"][1], front["elbow"][1])
    order("the front toe has to be ahead of the hind toe (y)", front["toe"][1], hind["toe"][1])
    for which, leg, names in (("hind", hind, ("hip", "knee", "hock")), ("front", front, ("shoulder", "elbow", "wrist"))):
        for k in names:
            if leg[k][0] <= 0: wrong(f"legs.{which}.{k}", "is for the right leg, so x has to be more than 0. The left leg is its mirror image")
        if leg["thin"] > leg["thick"]: wrong(f"legs.{which}", "thin has to be no more than thick")
        a, b, e = (leg[k] for k in names)
        bones, straight = math.dist(a[1:], b[1:]) + math.dist(b[1:], e[1:]), math.dist(a[1:], e[1:])
        if straight > .985 * bones: wrong(f"legs.{which}", f"is almost straight: {names[0]} to {names[2]} is {straight:.3f} m and the bones are {bones:.3f} m, so it can't stretch to take a step. Bend the {names[1]} more")
    if r["ears"]["joint"][0] <= 0 or r["eye"]["at"][0] <= 0: wrong("ears, eye", "are for the right side, so x has to be more than 0")
    h = r["habits"]
    if not h["scares"] < h["notices"] < h["safe"]: wrong("habits", "scares has to be less than notices, and notices less than safe")
    if h.get("nearest", 1) >= h.get("furthest", 99): wrong("habits", "nearest has to be less than furthest")
    if r["moves"]["runSpeed"] < 1.5 * r["moves"]["walkSpeed"]: wrong("moves", "runSpeed has to be at least 1.5 times walkSpeed")
    if r["moves"]["runSpeed"] < 1.2: wrong("moves", "runSpeed has to be at least 1.2")

def fill_in(r):
    """Whatever a recipe may leave out"""
    legs, m, h = r["legs"]["hind"]["hip"][2], r["moves"], r["habits"]
    for k, v in (("walkTime", .25 + .9 * legs), ("runTime", .25 + .25 * legs), ("turnSpeed", 3 - 1.1 * legs), ("gains", 1.2 * m["runSpeed"]), ("bounds", 1.1), ("headDown", .7), ("neckUp", .1)):
        m.setdefault(k, round(min(max(v, MOVES[k][0]), MOVES[k][1]), 3))
    h.setdefault("furthest", round(max(.35 * h["roams"], 3), 2)); h.setdefault("nearest", round(max(.3 * h["furthest"], 1), 2)); h.setdefault("group", 1)
    f = r["legs"]["feet"]
    f.setdefault("length", f["size"] * {"paws": 2.7, "soles": 3.4, "hooves": 2}[f["kind"]]); f.setdefault("claw_length", f["size"] * .8)
    r["eye"].setdefault("outward", .55)

# ---- Building and measuring ----

def judge(r, m):
    """What the measures say. Lengths in metres."""
    name, size = r["name"], m["height"]
    ck = lambda ok, where, text: ok or wrong(where, text)
    ck(m["bad"] == 0, "shapes", "some corners are nowhere: look for sizes of nearly 0")
    ck(.25 <= size <= 3.2, "size", f"it is {size:.2f} m high, and has to be from 0.25 to 3.2 m. The characters are about 1 m tall")
    for l in m["loose"][:8]:
        if "shape" not in l: wrong(f"part {l['part']}", f"does not touch {l['from']}: there are {l['gap']:.3f} m between them. Move them so that they overlap well")
        else:
            at = {"Ear": "ears.shapes"}.get(l["part"], f"body.{l['part']}" if l["part"] in BODY else f"legs, {l['part']}")
            wrong(f"{at}[{l['shape']}] ({l['what']})", f"floats {l['gap']:.3f} m away from the rest of it, around {l['middle']}. Move it until it overlaps something of {l['part']}")
    feet = {n: z for n, z in m["lowest"].items() if n[:4] in ("Foot", "Hand")}
    for n, z in feet.items():
        if n.endswith("R"): ck(-.02 * size - .005 <= z <= .02 * size + .005, f"part {n}", f"its lowest point is at {z:.3f} m, and has to stand on the ground, at 0")
    for n, z in m["lowest"].items():
        if n not in feet and not n.endswith("L"): ck(z > 0, f"part {n}", f"goes {-z:.3f} m into the ground")
    ck(m["belly"] > .10 * r["legs"]["hind"]["hip"][2], "body", f"the belly is only {m['belly']:.3f} m above the ground, so it would drag. Lift the body, or make it slimmer")
    ck(m["triangles"] <= 4000, "triangles", f"there are {m['triangles']}, and at most 4000 are allowed. Most are in {', '.join(f'{k} ({v})' for k, v in sorted(m['per_part'].items(), key=lambda x: -x[1])[:3])}. Use detail low or normal, or fewer spikes")
    ck(m["triangles"] >= 700, "triangles", f"there are only {m['triangles']}, which looks crude beside the others. They have 1300 to 3200")
    ck(m["simple"] <= 950, "triangles", f"the simpler version for the distance has {m['simple']}, and at most 950 are allowed. Give small shapes \"near_only\": true")
    e = r["eye"]
    ck(m["eye_shows"] >= .45, "eye", f"only {m['eye_shows']:.0%} of its outer half shows, the rest is inside the head. Move it outwards (more x or y), or make it larger")
    ck(m["eye_sees"] >= .80, "eye", f"it can't look out: only {m['eye_sees']:.0%} of the middle of its view is free. Move whatever covers it, or the eye")
    ck(m["eye_hidden_back"] >= .40, "eye", f"it sticks out like a ball on the head: only {m['eye_hidden_back']:.0%} of its back is inside. Move it inwards")
    share = 2 * e["radius"] / m["head_width"]
    ck(share >= .22, "eye", f"it is small for this head: {share:.2f} of its width. The others have 0.28 to 0.60, which gives them their charm")
    ck(share <= .70, "eye", f"it is too large for this head: {share:.2f} of its width. The others have 0.28 to 0.60")
    ck(m["grazes_at"] <= .20 * size + .02, "grazing", f"with its neck down its mouth is still {m['grazes_at']:.2f} m above the ground. It has to be within {.20 * size + .02:.2f} m. Make the neck longer or lower its joint, or the head longer. The neck turns down by {m['neckDown']:.2f} radians; moves.neckDown may go up to 2.4")
    ck(m["grazes_at"] >= -.05 * size - .02, "grazing", f"its head goes {-m['grazes_at']:.2f} m into the ground. Lower moves.neckDown, or leave it out")
    coats = {k: v for k, v in m["share"].items() if v > .04}
    ck(len(coats) >= 2, "colours", "it is almost all of one colour. Use a coat of three, or rules")
    ck(m["length"] <= 3.5 * size and m["width"] <= 1.4 * size, "size", f"it is {m['length']:.2f} m long and {m['width']:.2f} m wide for {size:.2f} m of height, which would not fit through the world")
    unused = [k for k in r["colours"] if k not in m["share"] and k != e["lid"]]
    if unused: advice.append(f"colours that are not used: {', '.join(unused)}")
    if e["lid"] in m["share"] and m["share"][e["lid"]] < .01: advice.append("the eyelid has a colour that is hardly on the animal: use that of its face")

WALK_HINTS = {
    "has every part": "the model lacks a part",
    "it gets there and stands": "it did not get to a place 12 m away. walkSpeed may be too low",
    "its feet do not slip or sink": "its feet slip or sink while it walks",
    "its legs reach its feet": "its legs come off its feet when it walks. Bend the knees or elbows more, or walk slower",
    "its body moves smoothly": "its body jerks when it walks. Its legs are too short for its stride: bend them more, or lower walkSpeed or walkTime",
    "on a slope it gets there on its feet": "its legs do not reach the ground on a slope. Bend the knees and elbows more, so that they can stretch",
    "standing, it is close to how it was modelled": "when it stands, its joints move away from where the recipe has them. Its legs are nearly straight, or toes are far from below the hips",
    "it watches someone who is some way off": "it does not watch someone who comes near. Look at habits: scares < notices",
    "it runs when they come close": "it does not run when someone comes near. runSpeed may be too low",
    "until it is safe": "after 14 seconds it has not got away. Raise runSpeed, or lower habits.safe",
    "its body does not jolt": "its body jolts when it runs. Lower runSpeed or bounds, or bend the legs more",
    "its feet keep up": "its feet do not keep up when it runs. Lower runSpeed or runTime, or bend the legs more",
    "chased about, it stays in one piece": "chased about, its legs come off. Lower runSpeed, or bend the legs more",
    "left alone, they walk about and graze": "left alone it does not walk about and graze as it should. Look at habits: roams, nearest, furthest, grazes",
    "they stay out of the sea": "it runs into the sea",
}

def walker():
    """tests/rules/QuadrupedWalk.cpp as it is: the same checks that the animals of the game have to pass"""
    program = OUT / "QuadrupedWalk"
    sources = [ROOT / "tests/rules/QuadrupedWalk.cpp", ROOT / "src/environment/Quadruped.cpp", ROOT / "src/environment/Animal.cpp"]
    if program.exists() and all(program.stat().st_mtime > s.stat().st_mtime for s in [*sources, ROOT / "src/environment/Quadruped.h", ROOT / "src/environment/Animal.h"]): return program
    wants = subprocess.run(["make", "-n", "test", "ONLY=QuadrupedWalk"], cwd=ROOT, capture_output=True, text=True).stdout
    env = dict(w.split("=", 1) for line in wants.splitlines() if "tests/run.py" in line for w in shlex.split(line) if re.match(r"(CXX|CXX_FLAGS|INCLUDES|LDFLAGS)=", w))
    flags = [f for f in env["CXX_FLAGS"].split() if not f.startswith("-O")]
    made = program.with_suffix(".new")
    subprocess.run([*shlex.split(env["CXX"]), "-O2", *flags, "-w", "-fno-access-control", *env["INCLUDES"].split(), *map(str, sources), *shlex.split(env["LDFLAGS"]), "-o", str(made)], cwd=ROOT, check=True)
    os.replace(made, program)
    return program

def walk(folder, entry):
    with tempfile.TemporaryDirectory(dir=folder) as run:
        run = Path(run); (run / "models").mkdir()
        (run / "animals.json").write_text(json.dumps([entry]))
        file = entry["name"][0].lower() + entry["name"][1:] + ".glb"
        (run / "models" / file).symlink_to(folder / f"{entry['name'].lower()}.glb")
        try: text = subprocess.run([walker(), str(run)], capture_output=True, text=True, timeout=120).stdout
        except subprocess.TimeoutExpired: return wrong("walking", "took too long to work out")
    (folder / "walk.log").write_text(text)
    passed, before, said = 0, "", set()
    for line in text.splitlines():
        if line.startswith("PASS"): passed += 1
        elif line.startswith("FAIL"):
            what = line[4:].strip()
            if what.startswith("there are thirteen") or what in said: continue # There is only this one here
            said.add(what); hint = next((v for k, v in WALK_HINTS.items() if what.endswith(k)), what)
            wrong("walking", f"{hint}. Measured: {before.strip()}")
        else: before = line
    if passed < 20 and not said: wrong("walking", "the checks did not run to the end")
    return passed

def blender():
    """Where Blender is, or None"""
    return shutil.which("blender") or next((p for p in ("/Applications/Blender.app/Contents/MacOS/Blender",) if os.access(p, os.X_OK)), None)

def build(r, folder, pictures):
    (folder / "recipe.json").write_text(json.dumps(r, indent=1))
    for old in [*folder.glob("*.png"), *folder.glob("*.glb"), folder / "measured.json"]: old.unlink(missing_ok=True)
    command = [blender(), "-b", "-t", str(max((os.cpu_count() or 4) // 2, 1)), "--factory-startup", "--python", str(ROOT / "tools/critters/build.py"), "--", str(folder / "recipe.json"), str(folder), *(["pictures"] if pictures else [])]
    with open(OUT / "blender.lock", "w") as lock:
        if pictures: fcntl.flock(lock, fcntl.LOCK_EX) # One at a time: they take half of the processor
        with open(folder / "blender.log", "w") as log:
            subprocess.run(command, stdout=log, stderr=log, timeout=300, preexec_fn=lambda: os.nice(10)) # The game comes first
    if not (folder / "measured.json").exists() or not (folder / f"{r['name'].lower()}.glb").exists():
        lines = [l for l in (folder / "blender.log").read_text(errors="replace").splitlines() if "Error" in l]
        return wrong("building", f"it could not be built: {lines[-1] if lines else 'see blender.log'}")
    return json.loads((folder / "measured.json").read_text())

def sheet(folder):
    from PIL import Image, ImageDraw
    views = [("view_front", "from the front"), ("view_side", "from the side"), ("view_back", "from behind"), ("view_face", "its face, straight from the front"), ("view_grazing", "grazing"), ("view_far", "the simple version for far away, without eyes")]
    page = Image.new("RGB", (1560, 840)); d = ImageDraw.Draw(page)
    for i, (n, text) in enumerate(views):
        if (folder / f"{n}.png").exists(): page.paste(Image.open(folder / f"{n}.png").convert("RGB"), (i % 3 * 520, i // 3 * 420))
        d.text((i % 3 * 520 + 10, i // 3 * 420 + 8), text, fill="white")
    page.save(folder / "pictures.png")

def main():
    arguments = [a for a in sys.argv[1:] if not a.startswith("--")]
    if len(arguments) != 1: sys.exit(__doc__)
    path = Path(arguments[0]); text = path.read_bytes()
    if len(text) > MOST_BYTES: sys.exit("FAILED: the recipe is too long")
    try: r = json.loads(text)
    except (ValueError, RecursionError) as e: sys.exit(f"FAILED: this is not JSON: {e}")
    lines, m = [], None
    OUT.mkdir(parents=True, exist_ok=True)
    check_recipe(r)
    if problems and "--no-pictures" not in sys.argv: advice.append("no new pictures: it was not built, and any pictures there are older")
    if not problems:
        fill_in(r)
        folder = OUT / r["name"]; folder.mkdir(parents=True, exist_ok=True)
        m = build(r, folder, "--no-pictures" not in sys.argv)
        if m:
            judge(r, m)
            rgb = lambda c: [round(int(c[i:i + 2], 16) / 255, 3) for i in (1, 3, 5)]
            e, g = r["eye"], r["moves"]
            entry = {"name": r["name"], "model": r["name"], "moves": "walks", "eye": {"radius": e["radius"], "outward": e["outward"], "lids": rgb(r["colours"][e["lid"]])},
                     "habits": {k: v for k, v in r["habits"].items() if k != "group"},
                     "legs": {**g, "neckDown": round(m["neckDown"], 2), "radius": round(max(.5 * m["width"] + .05, .24 * m["length"]), 2), "height": round(m["top"], 2), **({"flatFeet": True} if r["legs"]["feet"]["kind"] == "soles" else {})},
                     "group": int(r["habits"]["group"]), "from": round(14 + 26 * m["height"]), "to": round(60 + 60 * m["height"])}
            i = rgb(e["iris"])
            look = {"name": r["name"], "eye": {"iris": {"r": i[0], "g": i[1], "b": i[2], "radius": .5}, "sclera": {"r": .941, "g": .929, "b": .902, "w": 0.0}, "tapetum": {"r": .55, "g": .95, "b": .45, "presence": 1.0}}}
            (folder / "animal.json").write_text(json.dumps(entry, indent=2)); (folder / "species.json").write_text(json.dumps(look, indent=2))
            passed = walk(folder, entry)
            if "--no-pictures" not in sys.argv: sheet(folder)
            lines += [f"{r['name']}: {m['top']:.2f} m high, {m['length']:.2f} m long without its tail, {m['triangles']} triangles ({m['simple']} from afar), eye {2 * e['radius'] / m['head_width']:.2f} of the width of its head",
                      f"Walking: {passed} checks passed"]
            if "--no-pictures" not in sys.argv: lines.append(f"Pictures: {folder / 'pictures.png'}")
    lines += [f"Hint     {a}" for a in advice]
    lines += [f"PROBLEM  {p}" for p in problems[:25]] + ([f"... and {len(problems) - 25} more"] if len(problems) > 25 else [])
    lines.append("ALL CHECKS PASSED" if not problems else f"FAILED: {len(problems)} to put right")
    print("\n".join(lines))
    if m: (folder / "report.txt").write_text("\n".join(lines) + "\n")
    with open(OUT / "attempts.log", "a") as log: log.write(f"{path.stem}\t{'passed' if not problems else len(problems)}\t{' | '.join(problems)[:600]}\n")
    sys.exit(bool(problems))

if __name__ == "__main__":
    main()
