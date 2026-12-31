#!/usr/bin/env python3
"""Whether the examples pass critter.py, and whether it notices what is spoiled in them. Says each problem it was given.
Then the same for maker.py, with tests/helpers/fake_claude.py in place of the agent.

    python3 tools/critters/test.py
"""
import copy, json, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
FOX = json.loads((HERE / "examples/fox.json").read_text())

def put(*path):
    """Puts the last of these where the others lead"""
    def change(r):
        for k in path[:-2]: r = r[k]
        if path[-1] is None: del r[path[-2]]
        else: r[path[-2]] = path[-1]
    return change
def lift(which, by):
    def change(r):
        for s in r["body"][which]:
            for q in ([s["ball"]] if "ball" in s else s.get("loft") or s["tube"]): q[2] += by
    return change
def all_colours(r): r["colours"] = {k: "#777777" for k in r["colours"]}; r["body"] = json.loads(json.dumps(r["body"]).replace('"dark"', '"mid"').replace('"light"', '"mid"').replace('"pale"', '"mid"')); r["legs"] = json.loads(json.dumps(r["legs"]).replace('"sock"', '"mid"').replace('"dark"', '"mid"').replace('"light"', '"mid"')); r["ears"]["leaf"].update(outside="mid", inside="mid", tip="mid")

CASES = { # What is done to the fox, and what has to be in the answer
    "a missing part": (put("body", "Tail", None), 'body: "Tail" is missing'),
    "an unknown word": (put("legs", "tentacles", 8), 'does not know "tentacles"'),
    "code for a name": (put("name", "__import__('os')"), "name: has to be one word"),
    "a path for a name": (put("name", "../../Fox"), "name: has to be one word"),
    "a colour that isn't there": (put("eye", "lid", "purple"), "eye.lid"),
    "text for a number": (put("body", "Rump", 0, "ball", ["0", 1, 1]), "has to be a number"),
    "far too large": (put("body", "Rump", 0, "size", [90, 1, 1]), "from 0.002 to 3"),
    "a knee that bends back": (put("legs", "hind", "knee", [.076, -.40, .29]), "hind knees point forward"),
    "a straight leg": (put("legs", "front", "elbow", [.07, .1499, .2625]), "almost straight"),
    "a head that floats": (lift("Head", .25), "does not touch Neck"),
    "a nose that floats": (put("body", "Head", 2, "ball", [0, .80, .638]), "floats"),
    "a tail that floats": (lift("Tail", .5), "does not touch Rump"),
    "a belly on the ground": (put("body", "Chest", 1, "size", [.092, .19, .45]), "belly"),
    "hidden eyes": (put("eye", "at", [.02, .43, .668]), "inside the head"),
    "eyes on stalks": (put("eye", "at", [.16, .50, .72]), "sticks out"),
    "tiny eyes": (put("eye", "radius", .012), "small for this head"),
    "too many triangles": (lambda r: [s.update(detail="high") for k in ("Rump", "Chest", "Head") for s in r["body"][k] if "ball" in s] + [r["body"]["Rump"].extend([r["body"]["Rump"][0]] * 5)], "at most 4000"),
    "one colour": (all_colours, "almost all of one colour"),
    "running slower than walking": (put("moves", "runSpeed", 1.0), "runSpeed has to be at least"),
    "no way to get away": (lambda r: (put("habits", "safe", 90)(r), put("moves", "runSpeed", 2)(r)), "it has not got away"),
    "scared before it notices": (put("habits", "scares", 28), "scares has to be less"),
}

def check(name, recipe):
    with tempfile.NamedTemporaryFile("w", suffix=".json") as f:
        json.dump(recipe, f); f.flush()
        run = subprocess.run([sys.executable, HERE / "critter.py", f.name, "--no-pictures"], capture_output=True, text=True)
    return run.returncode, run.stdout + run.stderr

def makers():
    """Each wish, and how it has to end"""
    fake, failed = HERE.parent.parent / "tests/helpers/fake_claude.py", 0
    with tempfile.TemporaryDirectory() as folder:
        def settings(name, **more): p = Path(folder) / name; p.write_text(json.dumps({"command": str(fake), "minutes": 2, **more})); return str(p)
        fine = settings("fine.json")
        for wish, use, want in (("a small fox", fine, "done"), ("a name that is taken", fine, "done"), ("give up", fine, "failed"), ("wait for ever", settings("short.json", minutes=.03), "failed"),
                                ("a small fox", settings("none.json", command="/no/such/agent"), "missing")):
            run = subprocess.run([sys.executable, HERE / "maker.py", "--wish", wish, "--taken", "Deer,Fox", "--settings", use], capture_output=True, text=True, timeout=120)
            said = [json.loads(l) for l in run.stdout.splitlines()]; names = {s["name"] for s in said if s["is"] == "ready"}
            good = said[-1]["is"] == want and names == ({"Testling"} if want == "done" else set()) and not run.stderr
            failed += not good; print(f"{'PASS' if good else 'FAIL'}  the maker: {wish}, {want}")
            if not good: print("      " + run.stdout + run.stderr)
    return failed

def main():
    jobs = [(e.stem, json.loads(e.read_text()), None) for e in sorted((HERE / "examples").glob("*.json"))]
    for i, (name, (change, want)) in enumerate(CASES.items()):
        r = copy.deepcopy(FOX); r["name"] = "Spoiled" + chr(65 + i); change(r); jobs.append((name, r, want))
    failed = 0
    with ThreadPoolExecutor(6) as pool:
        for (name, _, want), (code, text) in zip(jobs, pool.map(lambda j: check(*j[:2]), jobs)):
            good = code == 0 if want is None else code == 1 and want in text and "Traceback" not in text
            failed += not good
            print(f"{'PASS' if good else 'FAIL'}  {name}")
            if not good or "-v" in sys.argv: print("      " + text.strip().replace("\n", "\n      "))
    failed += makers()
    print(f"{failed} failed"); sys.exit(failed != 0)

if __name__ == "__main__": main()
