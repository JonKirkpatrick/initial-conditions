#!/usr/bin/env python3
"""Whether batch.py works through a region as it should, with a stand-in for the agent. Needs Blender, as it builds two chapels.

    python3 tools/landmarks/test_batch.py
"""
import json, os, shutil, subprocess, sys, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent; ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE.parent))
from region import Region

failed = 0
def ck(name, good, text=""):
    global failed
    failed += not good; print(f"{'PASS' if good else 'FAIL'}  {name}" + ("" if good else "\n      " + str(text).strip().replace("\n", "\n      ")))

def chapel(number, name, **more):
    return {"id": f"way/{990000100 + number}", "name": name, "kind": "building", "at": [0, 0], "latLon": [47.5, -52.7], "turned": 30, "tags": {"building": "chapel"},
            "outline": [[-6, -15], [6, -15], [6, 11], [2.6, 11], [2.6, 15], [-2.6, 15], [-2.6, 11], [-6, 11]]} | more
field = [[-90, -90], [90, -90], [90, 90], [-90, 90]]
MARKS = [chapel(1, "First Chapel"), chapel(2, "A Bridge", kind="bridge"), chapel(3, "No Outline", outline=None), chapel(4, "A Park", kind="other", tags={"leisure": "park"}), chapel(5, "Fort Field", kind="monument", tags={}, outline=field),
         chapel(6, "Dark Chapel"), chapel(7, "Mumbling Chapel"), chapel(8, "Breaking <b>Chapel</b>"), chapel(9, "Last Chapel"), chapel(10, "Made Chapel"), {"id": "../../etc", "name": "Odd"}]

def main():
    from PIL import Image
    with tempfile.TemporaryDirectory(prefix="batch-") as folder:
        folder = Path(folder); region = folder / "Town's.region"; shelf, work, own = folder / "shelf", folder / "work", folder / "own"
        shutil.copy(ROOT / "bin/StJohns.region", region); Region(region).replace("LMRK", json.dumps({"landmarks": MARKS}).encode())
        (own / "photos").mkdir(parents=True); [Image.new("RGB", (640, 480), c).save(own / "photos" / f) for f, c in (("01.jpg", "red"), ("02.jpg", "green"))]
        (own / "photos.json").write_text(json.dumps([{"file": "01.jpg", "title": "One", "about": ""}, {"file": "02.jpg", "title": "Two", "about": ""}]))
        (folder / "settings.json").write_text(json.dumps({"command": str(ROOT / "tests/helpers/fake_batch_agent.py"), "photos_in": str(own), "minutes": 3}))
        (shelf / "way-990000110").mkdir(parents=True); (shelf / "way-990000110/model.glb").write_text("x")
        def run(*what, say=""):
            r = subprocess.run([sys.executable, HERE / "batch.py", what[0], region, *what[1:], "--settings", folder / "settings.json", "--shelf", shelf, "--work", work], input=say, capture_output=True, text=True, env=os.environ | {"FAKE_AGENT": str(folder)})
            return r.returncode, r.stdout + r.stderr
        calls = lambda: (folder / "calls").read_text().splitlines() if (folder / "calls").exists() else []
        known = lambda: json.loads(file.read_text()) if (file := work / "lists/Town's.json").exists() else {}
        state = lambda text, title: text.split(title)[1].split("\n")[0].strip(": ") if title in text else None

        code, text = run("show"); ck("what can't be made is found without the agent", code == 0 and state(text, "Can't be made") == "4" and state(text, "Made") == "1" and state(text, "Not checked yet") == "5" and not calls(), text)
        (folder / "empty").touch(); code, text = run("find"); ck("it stops when the allowance is used up", code == 1 and "session limit" in text and "Nothing is lost" in text and not any("verdict" in k for k in known().values()), text)
        (folder / "empty").unlink(); code, text = run("find"); ck("and goes on later", code == 0 and state(text, "Good photos") == "3" and state(text, "One good view") == "1" and state(text, "Photos missing or not good enough") == "1", text)
        before = len(calls()); run("find"); ck("nothing is checked twice", len(calls()) == before, calls())
        page = (work / "lists/Town's.html").read_text(); ck("names from strangers stay text on the page", "&lt;b&gt;" in page and "<b>Chapel</b>" not in page, page)
        code, text = run("skip", "Last Chapel"); ck("one can be left out", code == 0 and state(run("show")[1], "Left out by you") == "1", text)
        ck("a name that isn't there is said", run("skip", "Nowhere")[0] == 1)
        before = len(calls()); code, text = run("build", say="n\n"); ck("it asks before it spends anything", code == 0 and "Make them?" in text and len(calls()) == before, text)
        (folder / "empty").touch(); code, text = run("build", "--yes"); ck("building stops when the allowance is used up, and blames nobody", code == 1 and "Nothing is lost" in text and not any("failed" in k for k in known().values()), text); (folder / "empty").unlink()
        code, text = run("build", "--yes", "--only", "good"); ck("one that the agent can't do doesn't hold up the others", code == 0 and "Made 1 of 2" in text and "can't be read" in known()["way/990000108"]["failed"], text)
        place = shelf / "way-990000101"; ck("the shelf has all of it", all((place / n).exists() for n in ("model.glb", "recipe.json", "picture.png", "photos.json", "landmark.json")), text)
        ck("with the photo that was chosen", [p["chosen"] for p in json.loads((place / "photos.json").read_text())] == [False, True])
        spent = json.loads((work / "way-990000101/spent.json").read_text()); ck("what it used is counted", (spent["written"], spent["new"], spent["reread"], spent["dollars"], spent["passed"]) == (400, 200, 2000, .5, 1), spent)
        code, text = run("take", "Last Chapel"); ck("one left out can be taken after all", code == 0 and "good" in text, text)
        code, text = run("build", "--yes", "--most", "1"); ck("no more than asked for, the most important first", code == 0 and "Made 1 of 1" in text and (shelf / "way-990000107").exists() and not (shelf / "way-990000109").exists(), text)
        ck("one that failed isn't tried again by itself", state(run("show")[1], "Failed") == "1")
        run("take", "way/990000108"); ck("unless it is taken again", state(run("show")[1], "Good photos") == "2")
    print(f"{failed} failed"); sys.exit(failed != 0)

if __name__ == "__main__": main()
