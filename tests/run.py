#!/usr/bin/env python3
"""Builds and runs the tests. "make test" calls this, after building the game.

    make test                       all of them, in a few minutes
    make test ONLY="Diving Gates"   some of them

Rules tests need no window. Engine tests play the real game in a hidden window, muted, from the
start position in tests/open_world.txt. Everything they make goes to build/tests, with pictures in
build/tests/pictures.
"""

import os
import re
import shlex
import shutil
import subprocess
import sys
import threading
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "build" / "tests"
RUN = OUT / "run"
TIMEOUT = 240  # Seconds for each run

# Name, and the arguments of each run
RULES = {
    "Boulders": [[]],
    "WeatherRules": [[]],
    "CharacterMoves": [[]],
    "FigureMoves": [[str(ROOT / "bin")]],
    "WalkerGait": [[]],
    "HareHops": [[]],
    "QuadrupedWalk": [[str(ROOT / "bin")]],
    "BirdFlight": [[str(ROOT / "bin")]],
    "BuggyDrive": [[]],
    "WatercraftDrive": [[]],
    "BiplaneFlight": [[]],
    "PlantRules": [[str(ROOT / "bin" / "plants.json"), str(ROOT / "bin" / "cover.json")]],
    "PlantGrowing": [[]],
    "RoadTiles": [[]],
    "EdgesOfProps": [[]],
    "RibbonShape": [[]],
    "CampfireRules": [[str(ROOT / "bin")]],
    "FireflyRules": [[str(ROOT / "bin")]],
    "LocationRules": [[]],
    "RegionRules": [[str(ROOT)]],
    "CatalogueRules": [[]],
}
TESTED = {"FigureMoves": "Figure.cpp CharacterControl.cpp BallPhysics.cpp", "WeatherRules": "Weather.cpp", "WalkerGait": "Walker.cpp", "HareHops": "Hare.cpp Animal.cpp",
          "QuadrupedWalk": "Quadruped.cpp Animal.cpp", "BirdFlight": "Bird.cpp Animal.cpp", "BuggyDrive": "Buggy.cpp",
          "WatercraftDrive": "Watercraft.cpp", "BiplaneFlight": "Biplane.cpp",
          "PlantRules": "Plants.cpp Cover.cpp", "PlantGrowing": "PlantGrowth.cpp", "RoadTiles": "Roads.cpp",
          "RibbonShape": "RoadRibbon.cpp",
          "CampfireRules": "Campfire.cpp", "FireflyRules": "Fireflies.cpp",
          "LocationRules": "Locations.cpp WorldMap.cpp RegionFile.cpp RegionInfo.cpp TerrainManifest.cpp ../core/WorldCoordinates.cpp",
          "RegionRules": "RegionFile.cpp RegionInfo.cpp Landmarks.cpp LandmarkShelf.cpp TerrainManifest.cpp ../core/WorldCoordinates.cpp ../ui/LandPicture.cpp",
          "CatalogueRules": "Catalogue.cpp LandmarkLetter.cpp Landmarks.cpp LandmarkShelf.cpp RegionFile.cpp RegionInfo.cpp TerrainManifest.cpp ../core/WorldCoordinates.cpp"}  # The others are about BallPhysics.cpp
# The first argument of most is a name for its pictures, and the second the speed of the wind
ENGINE = {
    "Animals": [[]],
    "Fences": [["0"], ["1"]],
    "Gates": [[]],
    "ShadowSun": [[]],
    "TileEdges": [[]],
    "PropsAreThere": [[]],
    "PlantsInWind": [[]],
    "FiresAndFireflies": [[]],
    "WildPlants": [["growing"], ["flying"]],
    "OnBoulders": [["scattered"], ["jumping"], ["Buggy"], ["Walker"]],
    "Swimming": [["w3", "3"], ["w10", "10"]],
    "Splashes": [["w4", "4"]],
    "ShoreWaves": [["w3", "3"], ["w10", "10"]],
    "Lakes": [[]],
    "SeaSounds": [["w3", "3"]],
    "Diving": [["w3", "3"]],
    "WeatherChanges": [["w4", "4"]],
    "Character": [[]],
    "Figures": [[]],
    "Orbiting": [["land"], ["water"]],
    "CameraHills": [["near"], ["zoomed"], ["uphill"]],
    "ChooseCharacter": [[]],
    "WalkerRide": [[]],
    "BuggyRide": [[]],
    "WatercraftRide": [[]],
    "BiplaneRide": [[]],
    "Controller": [["menus"], ["moving"], ["driving"], ["flying"]],
    "Options": [["rules"], ["menu"], ["feel"]],
    "Overlay": [[]],
    "MakeCritter": [[str(ROOT)]],
    "Map": [[]],
    "NewGame": [[]],
    "NewLocation": [[str(ROOT)]],
    "LandmarkMap": [[]],
    "CatalogueScreen": [[str(ROOT)]],
    "MakeLandmark": [[str(ROOT)]],
    "MakeMany": [[str(ROOT)]],
    "BridgeCrossing": [["walk", "0"], ["walk", "1"], ["walk", "2"], ["walk", "3"], ["player"], ["balls"], ["drive"], ["under"]],
    "RoadCrossing": [["walk"], ["over"], ["under"], ["balls"]],
}
SANITIZED = ["Boulders", "CharacterMoves", "RegionRules", "CatalogueRules"]  # Also run with checks for bad memory use

CXX = shlex.split(os.environ.get("CXX", "g++"))
CXX_FLAGS = shlex.split(os.environ.get("CXX_FLAGS", ""))
INCLUDES = shlex.split(os.environ.get("INCLUDES", ""))
LDFLAGS = shlex.split(os.environ.get("LDFLAGS", ""))


def build(command):
    result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True)
    if result.returncode != 0:
        print(shlex.join(map(str, command)), result.stderr[:6000], sep="\n")
    return result.returncode == 0


def hidden_engine():
    """GameEngine.cpp with a hidden window, that leaves the mouse alone and calls frameHook()."""
    source = (ROOT / "src/core/GameEngine.cpp").read_text()
    changes = [
        (r'm_window\.create\(desktop, "Initial Conditions", sf::Style::None,\s*sf::State::Fullscreen, settings\);',
         "desktop.size = testWindow; m_window.create(desktop, \"Test\", sf::Style::None, sf::State::Windowed, settings);"
         " m_window.setVisible(false);"),
        (r"void GameEngine::recenterMouse\(\)\s*\{", "void GameEngine::recenterMouse()\n{ return;"),
        (r"m_window\.display\(\);", "frameHook(*this); m_window.display();"),
    ]
    for old, new in changes:
        source, count = re.subn(old, lambda _: new, source)
        if count != 1:
            sys.exit(f"tests/run.py no longer fits GameEngine.cpp: found {count} of {old}")
    path = OUT / "GameEngine.cpp"
    path.write_text("#include <SFML/System/Vector2.hpp>\nclass GameEngine;\nvoid frameHook(GameEngine&);\n"
                    "extern const sf::Vector2u testWindow;\n" + source)
    return path


def prepare_run_folder():
    """A folder like bin, but with the tests' own start position."""
    shutil.rmtree(RUN, ignore_errors=True)
    RUN.mkdir(parents=True)
    (OUT / "pictures").mkdir(exist_ok=True)
    for item in (ROOT / "bin").iterdir():
        if item.name not in ("open_world.txt", "bridges.json", "imgui.ini", "sfmlgame", "controls.json", "critters", "locations", "landmarks", "catalogue", "catalogue.json"):
            (RUN / item.name).symlink_to(item)
    shutil.copy(ROOT / "tests" / "open_world.txt", RUN)
    (RUN / "catalogue.json").write_text('{"download": "file:///nowhere", "share": "https://github.com/nobody/nothing/issues/new"}')  # The tests never go online
    shutil.copy(ROOT / "tests" / "bridges.json", RUN)  # Over water, wherever those of the game are


def run(name, program, arguments, threads):
    env = dict(os.environ, OMP_NUM_THREADS=str(threads), OMP_WAIT_POLICY="passive")
    label = " ".join([name] + [a for a in arguments if "/" not in a])
    log = OUT / (label.replace(" ", "_") + ".log")
    began = time.time()
    with open(log, "w") as file:
        try:
            code = subprocess.run([program, *arguments], cwd=RUN, env=env, stdout=file, stderr=subprocess.STDOUT,
                                  timeout=TIMEOUT).returncode
        except subprocess.TimeoutExpired:
            code = "timeout"
    lines = log.read_text(errors="replace").splitlines()
    passed = sum(line.startswith("PASS") for line in lines)
    failed = [line for line in lines if line.startswith("FAIL")]
    good = code == 0 and not failed and passed > 0
    with PRINTING:
        print(f"{'ok    ' if good else 'FAILED'}  {label}: {passed} passed, {len(failed)} failed, {time.time() - began:.0f} s",
              *([f"        {line}" for line in failed] + ([] if good else [f"        exit {code}, see {log}"])),
              sep="\n", flush=True)
    return good, passed


PRINTING = threading.Lock()


def main():
    only = sys.argv[1:]
    unknown = set(only) - set(RULES) - set(ENGINE)
    if unknown:
        sys.exit(f"No such test: {', '.join(sorted(unknown))}. There are: {', '.join([*RULES, *ENGINE])}")
    rules = [n for n in RULES if not only or n in only]
    engine = [n for n in ENGINE if not only or n in only]

    OUT.mkdir(parents=True, exist_ok=True)
    prepare_run_folder()
    cores = os.cpu_count() or 4

    # Tests may look inside any class, so they are built with -fno-access-control
    flags = [f for f in CXX_FLAGS if not f.startswith("-O")] + ["-w", "-fno-access-control", *INCLUDES]
    objects = [str(p) for p in (ROOT / "build").rglob("*.o")
               if OUT not in p.parents and p.name not in ("main.o", "GameEngine.o")]
    jobs = []
    for name in rules:
        source = [f"tests/rules/{name}.cpp"]
        source += ["src/environment/" + f for f in TESTED.get(name, "BallPhysics.cpp").split()]
        jobs.append([*CXX, "-O2", *flags, *source, *LDFLAGS, "-o", OUT / name])
        if name in SANITIZED:
            jobs.append([*CXX, "-O1", *flags, "-fsanitize=address,undefined", *source, *LDFLAGS, "-o",
                         OUT / f"{name}Sanitized"])
    if engine:
        jobs.append([*CXX, "-O1", *flags, "-c", hidden_engine(), "-o", OUT / "GameEngine.o"])
        jobs += [[*CXX, "-O1", *flags, "-c", f"tests/engine/{n}.cpp", "-o", OUT / f"{n}.o"] for n in engine]

    print("Building...", flush=True)
    with ThreadPoolExecutor(max(cores // 2, 1)) as pool:
        if not all(list(pool.map(build, jobs))):
            sys.exit("The tests did not build")
        links = [[*CXX, OUT / "GameEngine.o", OUT / f"{n}.o", *objects, *LDFLAGS, "-o", OUT / n] for n in engine]
        if not all(list(pool.map(build, links))):
            sys.exit("The tests did not link")

    # Every run gets a few threads, and only as many run at once as there are cores for. A few games
    # at a time is also about what a graphics card takes
    lanes = min(max(cores // 4, 1), 4)
    results = []
    with ThreadPoolExecutor(max(cores // 3, 1)) as pool:
        waiting = [pool.submit(run, n, OUT / n, a, 2) for n in rules for a in RULES[n]]
        waiting += [pool.submit(run, f"{n}Sanitized", OUT / f"{n}Sanitized", a, 2)
                    for n in rules if n in SANITIZED for a in RULES[n]]
        results += [w.result() for w in waiting]
    with ThreadPoolExecutor(lanes) as pool:
        waiting = [pool.submit(run, n, OUT / n, a, max(cores // (lanes + 1), 1)) for n in engine for a in ENGINE[n]]
        results += [w.result() for w in waiting]

    failures = sum(not good for good, _ in results)
    print(f"\n{sum(passed for _, passed in results)} checks passed. "
          + ("All is well." if not failures else f"{failures} of {len(results)} runs failed."))
    sys.exit(failures != 0)


if __name__ == "__main__":
    main()
