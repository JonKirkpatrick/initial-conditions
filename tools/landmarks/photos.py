#!/usr/bin/env python3
"""Finds photos of a landmark in Wikimedia Commons, for the agent to look at. The agent itself never goes online.

    python3 tools/landmarks/photos.py build/landmarks/Basilica/landmark.json

Looks in the category that Wikidata names, then for photos taken close by. Writes photos/01.jpg and so on next to the
landmark, and photos.json with where each was taken from, by whom, and under which licence. Photos of yours can go there too.
"""
import html, json, math, re, sys, time, urllib.error, urllib.parse, urllib.request
from pathlib import Path

AGENT = {"User-Agent": "InitialConditions-landmarks/0.1 (open-source game; reference photos)"}
MOST, WIDTH = 16, 960          # Photos, and pixels: one of the widths that Commons keeps ready
LONGEST_WAIT = 60              # Seconds, if it asks to come back later
INSIDE = re.compile(r"\b(interior|inside|altar|nave|organ|ceiling|pulpit|stained|window|plaque|grave|tomb|portrait|map|plan|logo|coat of arms|svg|drawing|painting|engraving|bell|pew|sanctuary|crypt|detail|statue|sculpture|sign)\b", re.I)

class Unavailable(Exception): pass

def fetch(url):
    for attempt in range(3):
        try: return urllib.request.urlopen(urllib.request.Request(url, headers=AGENT), timeout=30).read()
        except urllib.error.HTTPError as e:
            wait = int(e.headers.get("Retry-After") or 20)
            if e.code not in (429, 503) or attempt == 2 or wait > LONGEST_WAIT: raise Unavailable(f"{urllib.parse.urlsplit(url).hostname} answered {e.code}")
            time.sleep(wait + 1)
        except OSError as e: raise Unavailable(f"{urllib.parse.urlsplit(url).hostname}: {e}")
def ask(host, **what):
    time.sleep(1); return json.loads(fetch(f"https://{host}/w/api.php?" + urllib.parse.urlencode({**what, "format": "json", "formatversion": 2})))

def commons(**generator):
    """Files with their pictures, licences and where the camera stood"""
    pages = ask("commons.wikimedia.org", action="query", prop="imageinfo|coordinates", iiprop="url|size|mime|extmetadata", iiurlwidth=WIDTH, colimit="max", **generator).get("query", {}).get("pages", [])
    return [p for p in pages if p.get("imageinfo") and p["imageinfo"][0].get("mime") == "image/jpeg" and p["imageinfo"][0]["width"] >= 640]

def find(about):
    pages, source = [], []
    if about.get("wikidata"):
        claims = ask("www.wikidata.org", action="wbgetclaims", entity=about["wikidata"]).get("claims", {})
        value = lambda p: next((c["mainsnak"]["datavalue"]["value"] for c in claims.get(p, []) if "datavalue" in c["mainsnak"]), None)
        if picture := value("P18"): pages += commons(titles="File:" + picture); source.append("Wikidata's picture")
        if category := value("P373"): pages += commons(generator="categorymembers", gcmtitle="Category:" + category, gcmtype="file", gcmlimit=50); source.append("Category:" + category)
    if len({p["title"] for p in pages}) < 6:
        near = commons(generator="geosearch", ggscoord=f"{about['latitude']}|{about['longitude']}", ggsradius=200, ggslimit=50, ggsnamespace=6)
        words = {w for w in re.findall(r"\w{4,}", about["title"].lower())}
        near.sort(key=lambda p: -len(words & set(re.findall(r"\w{4,}", p["title"].lower()))))
        pages += near; source.append("photos taken within 200 m")
    seen, good = set(), []
    for p in pages:
        if p["title"] not in seen and not INSIDE.search(p["title"]): seen.add(p["title"]); good.append(p)
    return good[:1] + sorted(good[1:], key=lambda p: not p.get("coordinates"))[:MOST - 1], source  # Those that say where they were taken come first

def collect(path):
    """The photos for a landmark.json, and where they come from"""
    about = json.loads(path.read_text()); folder = path.parent / "photos"; folder.mkdir(exist_ok=True)
    pages, source = find(about)
    plain = lambda t: re.sub(r"\s+", " ", html.unescape(re.sub(r"<[^>]+>", "", t or ""))).strip()[:200]
    a, kept = math.radians(-about["turned"]), []
    for p in pages:
        info = p["imageinfo"][0]; more = {k: plain(str(v.get("value", ""))) for k, v in info.get("extmetadata", {}).items()}
        name = f"{len(kept) + 1:02}.jpg"
        try: (folder / name).write_bytes(fetch(info.get("thumburl") or info["url"])); time.sleep(.5)
        except Unavailable as e: print(f"{p['title']}: {e}", file=sys.stderr); continue
        entry = {"file": name, "title": p["title"].removeprefix("File:"), "about": more.get("ImageDescription", ""), "by": more.get("Artist", ""), "taken": more.get("DateTimeOriginal", "")[:10], "licence": more.get("LicenseShortName", ""), "page": info.get("descriptionurl", "")}
        if c := (p.get("coordinates") or [None])[0]:
            x, y = (c["lon"] - about["longitude"]) * 111_320 * math.cos(math.radians(about["latitude"])), (c["lat"] - about["latitude"]) * 110_950
            if math.hypot(x, y) < 1500: entry["from"] = [round(x * math.cos(a) - y * math.sin(a)), round(x * math.sin(a) + y * math.cos(a))]  # In the axes of the footprint
        kept.append(entry)
    (path.parent / "photos.json").write_text(json.dumps(kept, indent=1, ensure_ascii=False))
    return kept, source

def main():
    path = Path(sys.argv[1])
    try: kept, source = collect(path)
    except Unavailable as e: sys.exit(f"FAILED: {e}")
    print(f"{json.loads(path.read_text())['title']}: {len(kept)} photos, {sum('from' in k for k in kept)} say where they were taken. From {', '.join(source) or 'nowhere'}")

if __name__ == "__main__": main()
