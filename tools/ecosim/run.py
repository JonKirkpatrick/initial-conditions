#!/usr/bin/env python3
"""Builds the ecosystem trial, checks it, and runs it for many seeds against its controls. See tools/README.md.

    python3 tools/ecosim/run.py check       energy, repeatability, and recipes that are wrong
    python3 tools/ecosim/run.py red         does something that eats red make its prey less red?
    python3 tools/ecosim/run.py long        who is left after a hundred years, and which laws matter for that
    python3 tools/ecosim/run.py gut         does a gut of five substances keep several kinds alive?
    python3 tools/ecosim/run.py hide        the same, where hiding does not pay
    python3 tools/ecosim/run.py berries     berries that need somebody to carry their seeds
    python3 tools/ecosim/run.py coats       berries that may change how much they need them, and a larger land. Over an hour
    python3 tools/ecosim/run.py tune '{"sun": [150, 200]}' 60 --shuffled
                                            tries laws on the tuning seeds, 1 to 4: here two, for 60 years, on the control for colour
    python3 tools/ecosim/run.py free        what happens when eating everything costs nothing

What it finds is in build/ecosim. records/ has a small table of each experiment, and EXPERIMENTS.md says what they mean.
"""
import copy, csv, itertools, json, os, random, statistics, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
OUT = HERE.parent.parent / "build" / "ecosim"
WORLD = json.loads((HERE / "world.json").read_text())
NO_GUT = WORLD | {"laws": WORLD["laws"] | {"gut": 0, "sun": 130, "alone": 60, "withers": 0}}  # The world of the first trials
BY_THEMSELVES = WORLD | {"laws": WORLD["laws"] | {"alone": 60, "withers": 0}}  # Berries that need nobody
NAMES = [c["name"] for c in WORLD["critters"]]

def build(name="ecosim", compiler="g++", flags=("-O3",)):
    OUT.mkdir(parents=True, exist_ok=True)
    made, sources = OUT / name, [HERE / "ecosim.cpp", HERE / "Rule.h"]
    if not made.exists() or any(s.stat().st_mtime > made.stat().st_mtime for s in sources):
        subprocess.run([compiler, "-std=c++23", *flags, "-Wall", "-Wextra", str(sources[0]), "-o", str(made)], check=True)
    return made

def run(label, seed, years, *flags, world=WORLD, program=None):
    """What it printed, and its history by kind and year"""
    file, out = OUT / f"{label}_{seed}.json", OUT / f"{label}_{seed}.csv"
    file.write_text(json.dumps(world))
    done = subprocess.run([program or build(), file, "--seed", str(seed), "--years", str(years), "--out", out, *flags], capture_output=True, text=True)
    if done.returncode: return done.stderr.strip(), {}
    (OUT / f"{label}_{seed}.txt").write_text(done.stdout)
    history = {}
    for row in csv.DictReader(out.open()): history.setdefault(row["line"], []).append({k: int(v) for k, v in row.items() if k != "line"})
    return done.stdout, history

def many(jobs):
    """Half the cores, as the game itself does"""
    build()
    with ThreadPoolExecutor(max(1, os.cpu_count() // 2)) as pool: return list(pool.map(lambda j: run(*j[0], **j[1]), jobs))

def between(values, tries=10000):
    """The middle 95% of what the mean could be, by drawing again and again"""
    draw = random.Random(1)
    means = sorted(statistics.fmean(draw.choices(values, k=len(values))) for _ in range(tries))
    return means[tries * 25 // 1000], means[tries * 975 // 1000]

def keep(name, arms, seeds, done):
    """A small table for tools/ecosim/records, since build can be emptied: each kind in each world, every 25 years"""
    rows, columns = [], []
    for (label, seed), (_, history) in zip(((l, s) for l in arms for s in seeds), done):
        for line in (*NAMES, "berries"):
            for row in history.get(line, []):
                if row["year"] % 25 == 0: rows.append({"version": label, "seed": seed, "line": line, **row})
    for row in rows: columns += [c for c in row if c not in columns]
    used = [c for c in columns if c in ("version", "seed", "line", "year") or any(row[c] for row in rows)]
    with (HERE / "records" / f"{name}.csv").open("w", newline="") as f:
        table = csv.DictWriter(f, used, extrasaction="ignore", lineterminator="\n"); table.writeheader(); table.writerows(rows)

def tune(laws, years=60, *flags):
    """How many of each kind there are, at four times, for every combination of these laws. For tuning only: these seeds are never used to measure"""
    laws, years = json.loads(laws), int(years)
    tries = [dict(zip(laws, values)) for values in itertools.product(*laws.values())]
    done = many([((f"tune{i}", s, years, *flags), {"world": WORLD | {"laws": WORLD["laws"] | change}}) for i, change in enumerate(tries) for s in range(1, 5)])
    for k, (said, history) in enumerate(done):
        print(tries[k // 4], "seed", k % 4 + 1, {n: [history[n][years * q // 4]["count"] for q in range(1, 5)] for n in NAMES} if history else said)

def check():
    failed = 0
    def ck(what, good, more=""):
        nonlocal failed
        failed += not good; print(f"{'PASS' if good else 'FAIL'}  {what} {more}")
    strict = build("strict", flags=("-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"))
    build()
    plain = build("plain", flags=("-O0",))
    strays = copy.deepcopy(WORLD); strays["laws"] |= {"strays": 8, "gut": 1, "soil": 1, "seeds": 1, "coats": 1}
    with ThreadPoolExecutor(6) as pool:
        fast = [pool.submit(run, f"check{i}", s, 6, world=strays) for i, s in enumerate((1, 1, 2))]
        slow, careful = pool.submit(run, "check_plain", 1, 6, world=strays, program=plain), pool.submit(run, "check_strict", 1, 2, world=strays, program=strict)
        prints = [next((l for l in f.result()[0].splitlines() if l.startswith("fingerprint")), f.result()[0]) for f in [*fast, slow]]
        ck("the energy and the minerals come out exactly, every year", all(f.result()[1] for f in fast)) # It stops otherwise
        ck("the same seed gives the same history", prints[0] == prints[1])
        ck("and so does another way of compiling it", prints[0] == prints[3], prints[0])
        ck("another seed gives another", prints[0] != prints[2])
        ck("nothing is read or written out of place", bool(careful.result()[1]), careful.result()[0][:300] if not careful.result()[1] else "")
    def spoiled(change):
        w = copy.deepcopy(WORLD); change(w["critters"][0]); return run("spoiled", 1, 1, world=w)[0]
    for what, change, want in (
            ("an unknown trait", lambda c: c.update(eats={"trait": "tasty", "over": 10}), 'critters[0].eats: "tasty" can\'t be measured. These can: red'),
            ("no comparison", lambda c: c.update(fears={"trait": "red"}), "needs either over or under"),
            ("too much", lambda c: c.update(likes={"trait": "red", "over": 900}), "from 0 to 100"),
            ("one deep inside", lambda c: c.update(eats={"any": [{"not": {"now": "red", "over": 3}}]}), "eats.any[0].not"),
            ("too much gut", lambda c: c["gut"].update(fibre=50), "only room for 100"),
            ("no size", lambda c: c["body"].pop("size"), "needs size")):
        said = spoiled(change); ck(f"it says what is wrong: {what}", said.startswith("PROBLEM") and want in said, "" if want in said else said)
    old = run("check_old", 1, 12, world=NO_GUT)[0]
    ck("the world of the first trials still has its old history", "46d449ffc80acfb8" in old)
    with (HERE / "records" / "06_seeds_coats_and_land.csv").open() as f:
        kept = {r["line"]: int(r["count"]) for r in csv.DictReader(f) if r["version"] == "and coats and spreading change" and r["seed"] == "901" and r["year"] == "25"}
    now = run("check_record", 901, 25, world=WORLD | {"laws": WORLD["laws"] | {"seeds": 1, "coats": 1}})[1]
    ck("and so does one of the last, as in its record", bool(kept) and all(now[n][25]["count"] == count for n, count in kept.items()))
    print(f"{failed} failed"); return failed

def red(years=20, seeds=range(401, 433), least=50):
    """As with guppies in a pond: the hunters stay the same, in number and in kind, and only the prey evolves. The control sees just
    as much red, but the red of somebody else, so that being red oneself makes no difference."""
    world = copy.deepcopy(NO_GUT); world["critters"] = [c for c in world["critters"] if c["name"] != "Cornerjaw"]
    for c in world["critters"]:
        if c["name"] == "Emberling": c["kept"] = True
    done = many([((label, s, years, *flags), {"world": world}) for s in seeds for label, flags in (("seen", ()), ("shuffled", ("--shuffled",)))])
    pairs = [(a, b) for (_, a), (_, b) in zip(done[::2], done[1::2]) if a["Longfright"][-1]["count"] >= least and b["Longfright"][-1]["count"] >= least]
    print(f"{len(pairs)} of {len(seeds)} pairs of worlds have at least {least} Longfrights in both after {years} years")
    if len(pairs) < 2: return 1
    for n in ("Longfright", "berries", "grass"):
        ends = [(a[n][-1]["red"] / 10, b[n][-1]["red"] / 10) for a, b in pairs]; less = [y - x for x, y in ends]; low, high = between(less)
        print(f"  {n}: red {pairs[0][0][n][0]['red'] / 10:.0f}% at first; {statistics.fmean(x for x, _ in ends):.1f}% where it is seen, {statistics.fmean(y for _, y in ends):.1f}% in the control; {statistics.fmean(less):+.1f} less (95%: {low:+.1f} to {high:+.1f}), less in {sum(d > 0 for d in less)} of {len(less)}")
    for k, label in enumerate(("seen", "control")):
        print(f"  {label}: {statistics.fmean(sum(y['eaten'] for y in p[k]['Longfright']) for p in pairs) / years:.0f} Longfrights eaten a year, {statistics.fmean(p[k]['Longfright'][-1]['count'] for p in pairs):.0f} alive at the end, generation {statistics.fmean(p[k]['Longfright'][-1]['generation'] for p in pairs):.0f}")
    print("year,seen,control")
    for y in range(0, years + 1, 2): print(f"{y},{statistics.fmean(a['Longfright'][y]['red'] / 10 for a, _ in pairs):.1f},{statistics.fmean(b['Longfright'][y]['red'] / 10 for _, b in pairs):.1f}")

OLD = {"small": 0, "places": 0, "diets": 12}  # As in the first trial

def long(years=100, seeds=range(501, 521), least=30):
    """Who is left, with the laws as they are, with each of the three that were to keep the peace left out, and with diets that stay as they are"""
    arms = {"all three laws": {}, "small bodies cheap": {"small": 0}, "the same food everywhere": {"places": 0}, "diets change fast": {"diets": 12}, "none of the three": OLD, "diets never change": {"diets": FIXED}}
    worlds = [NO_GUT | {"laws": NO_GUT["laws"] | change} for change in arms.values()]
    done = many([((f"long{i}", s, years), {"world": w}) for i, w in enumerate(worlds) for s in seeds])
    for k, label in enumerate(arms):
        some = [h for _, h in done[k * len(seeds):][:len(seeds)]]
        for y in sorted({years // 4, years // 2, years}):
            left = [sum(h[n][y]["count"] >= least for n in NAMES) for h in some]
            print(f"{label}, year {y}: all three kinds in {left.count(3)} of {len(some)} worlds, two in {left.count(2)}, one in {left.count(1)}, none in {left.count(0)}")
        for n in NAMES:
            v = [h[n][-1] for h in some if h[n][-1]["count"] >= least]
            if v: print(f"    {n}: in {len(v)} worlds, {statistics.fmean(r['count'] for r in v):.0f} of them, size {statistics.fmean(r['size'] for r in v) / 10:.0f}%, eats {statistics.fmean(r['breadth'] for r in v) / 1000:.1f} kinds of things, generation {statistics.fmean(r['generation'] for r in v):.0f}")

def berries(years=100, seeds=range(801, 831), least=30):
    """Berries that need somebody to carry their seeds: does it pay to stay red, and does the red-eater last?"""
    arms = {"berries by themselves": ({"alone": 60, "withers": 0}, (), 1), "berries need their eaters": ({}, (), 2), "bushes wither, but spread alone": ({"alone": 60}, (), 1),
            "need them, diets fixed": ({"diets": FIXED}, (), 1), "need them, no gut": ({"gut": 0}, (), 1), "need them, own colour makes no difference": ({}, ("--shuffled",), 1)}
    done = many([((f"berries{i}", s, years * long, *flags), {"world": WORLD | {"laws": WORLD["laws"] | change}}) for i, (change, flags, long) in enumerate(arms.values()) for s in seeds])
    for k, (label, (_, _, long)) in enumerate(arms.items()):
        some = [h for _, h in done[k * len(seeds):][:len(seeds)]]
        print(f"{label}, of {len(some)} worlds:")
        for y in (25, 50, 100, 150, 200):
            if y > years * long: break
            alive = {n: sum(h[n][y]["count"] >= least for h in some) for n in NAMES}
            print(f"    year {y}: all three in {sum(all(h[n][y]['count'] >= least for n in NAMES) for h in some)}; " + ", ".join(f"{n} {v}" for n, v in alive.items())
                  + f"; {statistics.fmean(h['Emberling'][y]['count'] for h in some):.0f} Emberlings; berries {statistics.fmean(h['berries'][y]['red'] for h in some) / 10:.1f}% red, {statistics.fmean(h['berries'][y]['count'] for h in some):.0f} bushes, poison {statistics.fmean(h['berries'][y]['poison'] for h in some) / 10:.1f}")

def coats(years=200, seeds=range(901, 931), least=30):
    """Berries that may change how much they need their eaters, and a land four times as large"""
    arms = {"seeds carried until there is room": {}, "the same, larger land": {"land": 128}, "seeds come out with the meal": {"seeds": 1},
            "and coats and spreading change": {"seeds": 1, "coats": 1}, "and changing, larger land": {"seeds": 1, "coats": 1, "land": 128}}
    done = many([((f"coats{i}", s, years), {"world": WORLD | {"laws": WORLD["laws"] | change}}) for i, change in enumerate(arms.values()) for s in seeds])
    bad = [t for t, h in done if not h]
    if bad: print(bad[0]); return 1
    keep("06_seeds_coats_and_land", arms, seeds, done)
    for k, label in enumerate(arms):
        some = [h for _, h in done[k * len(seeds):][:len(seeds)]]
        print(f"{label}, of {len(some)} worlds:")
        for y in range(25, years + 1, 25):
            alive = {n: sum(h[n][y]["count"] >= least for h in some) for n in NAMES}; mean = lambda n, c: statistics.fmean(h[n][y][c] for h in some)
            here = [h["Emberling"][y] for h in some if h["Emberling"][y]["count"] >= least]; fat, few, many_ = (statistics.fmean(r[c] for r in here) if here else 0 for c in ("fatAtFrost", "fewest", "count"))
            print(f"    year {y}: all three in {sum(all(h[n][y]['count'] >= least for n in NAMES) for h in some)}; " + ", ".join(f"{n} {v}" for n, v in alive.items())
                  + f"; where they last {many_:.0f} Emberlings, at least {few:.0f} that year, {fat / 10:.0f}% fat at the first frost; berries {mean('berries', 'red') / 10:.1f}% red, coat {mean('berries', 'coat') / 10:.1f}, spreading {mean('berries', 'spreads') / 10:.1f}, {mean('berries', 'count'):.0f} bushes, new ones a year: carried {mean('berries', 'carried'):.0f}, alone {mean('berries', 'own'):.0f}")

def free(years=20, seeds=range(301, 309)):
    done = many([((label, s, years, *flags), {"world": NO_GUT}) for label, flags in (("costs", ()), ("free", ("--free",))) for s in seeds])
    for k, label in enumerate(("eating everything costs", "eating everything is free")):
        some = [h for _, h in done[k * len(seeds):][:len(seeds)]]
        for n in NAMES:
            for y in (0, years):
                v = [h[n][y]["breadth"] / 1000 for h in some if h[n][y]["count"]]
                print(f"  {label}: {n}, year {y}: eats {statistics.fmean(v):.1f} kinds of things ({len(v)} worlds)" if v else f"  {label}: {n}, year {y}: gone")

FIXED = 2_000_000_000

def overlap(a, b, years=10):
    """How much of what fed two kinds in the last years was the same, from 0 to 1"""
    shares = []
    for h in (a, b):
        ate = [sum(y[k] for y in h[-years:]) for k in h[0] if k.startswith("ate_")]; shares.append([x / max(sum(ate), 1) for x in ate])
    return sum(map(min, *shares))

def hide(years=100, seeds=range(701, 731), least=30):
    """The same worlds as in gut(), but how red a thing is makes no difference to whether it is eaten itself, so that hiding does not pay"""
    arms = {"no gut, diets change": {"gut": 0}, "gut, diets fixed": {"diets": FIXED}, "gut, diets change": {}}
    done = many([((f"hide{i}", s, years, "--shuffled"), {"world": BY_THEMSELVES | {"laws": BY_THEMSELVES["laws"] | change}}) for i, change in enumerate(arms.values()) for s in seeds])
    for k, label in enumerate(arms):
        some = [h for _, h in done[k * len(seeds):][:len(seeds)]]
        print(f"{label}: all three in " + ", ".join(f"{sum(all(h[n][y]['count'] >= least for n in NAMES) for h in some)} in year {y}" for y in (25, 50, years)) + f", of {len(some)}")

def gut(years=100, seeds=range(701, 731), least=30):
    """Does chemistry keep the peace? Diets are what the critters go for, the gut is what they get out of it"""
    arms = {"no gut, diets change": {"gut": 0}, "no gut, diets fixed": {"gut": 0, "diets": FIXED}, "1 gut, diets fixed": {"diets": FIXED}, "2 gut, diets change": {},
            "3 half the gut, half the food": {"gut": 2}, "4 room for everything": {"gut": 3}, "5 gut and soil": {"soil": 1}}
    worlds = [BY_THEMSELVES | {"laws": BY_THEMSELVES["laws"] | change} for change in arms.values()]
    done = many([((f"gut{i}", s, years), {"world": w}) for i, w in enumerate(worlds) for s in seeds])
    for k, label in enumerate(arms):
        texts, some = zip(*done[k * len(seeds):][:len(seeds)])
        left = {y: [sum(h[n][y]["count"] >= least for n in NAMES) for h in some] for y in (25, 50, years)}
        full = [h for h, l in zip(some, left[years]) if l == 3]
        most = [max(overlap(h[a], h[b]) for a, b in ((0, 1), (0, 2), (1, 2))) for h in ([h[n] for n in NAMES] for h in full)]
        print(f"{label}: all three in " + ", ".join(f"{l.count(3)} in year {y}" for y, l in left.items()) + f", of {len(some)}. At the end two in {left[years].count(2)}, one in {left[years].count(1)}, none in {left[years].count(0)}." + (f" The two most alike share {100 * statistics.fmean(most):.0f}% of their food, over half in {sum(m > .5 for m in most)} worlds" if most else ""))
        for n in NAMES:
            v = [h[n] for h in some if h[n][-1]["count"] >= least]
            if not v: continue
            mean = lambda key, y=-1: statistics.fmean(h[y][key] for h in v)
            ate = [sum(sum(y[c] for y in h[-10:]) for h in v) for c in v[0][0] if c.startswith("ate_")]
            print(f"    {n}: {len(v)} worlds, {mean('count'):.0f} of them, generation {mean('generation'):.0f}, size {mean('size') / 10:.0f}, poison {mean('poison') / 10:.0f}, gut (fibre sugar meat shell poison) " + " ".join(f"{mean(g) / 10:.0f}" for g in ("gutFibre", "gutSugar", "gutMeat", "gutShell", "gutPoison"))
                  + ", fed by (grass berries cubecaps carcasses critters) " + " ".join(f"{100 * a / max(sum(ate), 1):.0f}%" for a in ate))
        words = [t.splitlines()[1].split() for t in texts if t.startswith("strays")]
        print("    poison of red and other plants, red and other critters: " + ", ".join(f"{statistics.fmean(v):.0f}" if (v := [int(w[i]) for w in words if w[i] != "none"]) else "none" for i in (3, 6, 9, 12)))

if __name__ == "__main__":
    what = sys.argv[1] if len(sys.argv) > 1 else "check"
    sys.exit({"check": check, "red": red, "long": long, "free": free, "gut": gut, "hide": hide, "berries": berries, "coats": coats, "tune": tune}[what](*(sys.argv[2:] if what == "tune" else ())) or 0)
