#!/usr/bin/env python3
"""Takes one landmark out of a region, for the builder: what it is, where it is, and its footprint.

    python3 tools/region.py landmarks bin/StJohns.region                                  # which there are
    python3 tools/landmarks/describe.py bin/StJohns.region way/39248805 Basilica

Writes build/landmarks/<name>/landmark.json. So far only those with an outline can be built.
"""
import json, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent.parent; sys.path.insert(0, str(ROOT / "tools")); sys.dont_write_bytecode = True
from region import Region

def main():
    if len(sys.argv) != 4: sys.exit(__doc__)
    file, wanted, name = sys.argv[1:]
    region = Region(file)
    if ("LMRK", 0, 0) not in region.parts: sys.exit(f"{file} lists no landmarks. Make it again with Landfall 0.3 or newer")
    mark = next((m for m in json.loads(region.read("LMRK"))["landmarks"] if wanted in (m["id"], m["name"], m.get("wikidata"))), None)
    if not mark: sys.exit(f"{file} lists no {wanted}")
    if "outline" not in mark: sys.exit(f"Nobody has drawn the outline of {mark['name']}")
    about = {"name": name, "title": mark["name"], "osm": mark["id"], "wikidata": mark.get("wikidata"), "latitude": mark["latLon"][0], "longitude": mark["latLon"][1],
             "turned": mark["turned"], "tags": mark.get("tags", {}), "footprint": mark["outline"]}
    folder = ROOT / "build/landmarks" / name; folder.mkdir(parents=True, exist_ok=True)
    (folder / "landmark.json").write_text(json.dumps(about, indent=1, ensure_ascii=False))
    print(f"{about['title']}: {len(about['footprint'])} corners, turned {about['turned']:g} degrees, {about['tags']}")

if __name__ == "__main__": main()
