#!/usr/bin/env python3
"""Takes one landmark out of a region, for the builder: what it is, where it is, and its footprint.

    python3 tools/region.py landmarks bin/StJohns.region                                  # which there are
    python3 tools/landmarks/describe.py bin/StJohns.region way/39248805 Basilica

Writes build/landmarks/<name>/landmark.json. So far only those with an outline can be built.
"""
import json, math, re, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent.parent; sys.path.insert(0, str(ROOT / "tools")); sys.dont_write_bytecode = True
from region import Region

MOST_CORNERS, FAR, MOST_TAGS, LONGEST = 600, 390, 40, 200  # Metres from the middle, as in landmark.py, and letters

class Unusable(Exception): pass

def tidy(text): return " ".join("".join(c if c.isprintable() else " " for c in str(text)).split())[:LONGEST]
def is_number(v, far): return isinstance(v, (int, float)) and not isinstance(v, bool) and math.isfinite(v) and abs(v) <= far

def listed(file):
    """All landmarks of a region, the most important first"""
    region = Region(file)
    if ("LMRK", 0, 0) not in region.parts: raise Unusable(f"{file} lists no landmarks. Make it again with Landfall 0.3 or newer")
    return json.loads(region.read("LMRK"))["landmarks"]

def describe(file, wanted, name=None):
    mark = next((m for m in listed(file) if wanted in (m.get("id"), m.get("name"), m.get("wikidata"))), None)
    if not mark: raise Unusable(f"{file} lists no {wanted}")
    return describe_one(mark, name)

def describe_one(mark, name=None):
    """What landmark.json holds. The region may come from anyone, so nothing in it is taken as it is"""
    title, outline, at, tags = tidy(mark["name"]), mark.get("outline"), mark.get("latLon"), mark.get("tags")
    if not outline: raise Unusable(f"Nobody has drawn the outline of {title}")
    if not isinstance(outline, list) or not 3 <= len(outline) <= MOST_CORNERS or not all(isinstance(p, list) and len(p) == 2 and all(is_number(v, 1e5) for v in p) for p in outline): raise Unusable(f"The outline of {title} makes no sense")
    if any(abs(v) > FAR for p in outline for v in p): raise Unusable(f"{title} is too large")
    if not (isinstance(at, list) and len(at) == 2 and is_number(at[0], 90) and is_number(at[1], 180) and is_number(mark.get("turned"), 360)): raise Unusable(f"Where {title} stands makes no sense")
    wikidata = mark.get("wikidata")
    return {"name": name or "".join(w[:1].upper() + w[1:] for w in re.findall(r"[A-Za-z0-9]+", title))[:40] or "Landmark", "title": title, "osm": mark["id"],
            "wikidata": wikidata if isinstance(wikidata, str) and re.fullmatch(r"Q\d{1,12}", wikidata) else None, "latitude": at[0], "longitude": at[1], "turned": mark["turned"],
            "tags": {tidy(k): tidy(v) for k, v in list(tags.items())[:MOST_TAGS]} if isinstance(tags, dict) else {}, "footprint": outline}

def main():
    if len(sys.argv) != 4: sys.exit(__doc__)
    try: about = describe(*sys.argv[1:])
    except Unusable as e: sys.exit(str(e))
    folder = ROOT / "build/landmarks" / about["name"]; folder.mkdir(parents=True, exist_ok=True)
    (folder / "landmark.json").write_text(json.dumps(about, indent=1, ensure_ascii=False))
    print(f"{about['title']}: {len(about['footprint'])} corners, turned {about['turned']:g} degrees, {about['tags']}")

if __name__ == "__main__": main()
