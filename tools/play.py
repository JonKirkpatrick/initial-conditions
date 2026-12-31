#!/usr/bin/env python3
"""Builds and runs one of the programs in tools/play, which play the real game in a hidden window.

    make play NAME=views                          pictures and speed at a few places
    make play NAME=photos ARGS="01 13" SIZE=4K    staged pictures; without ARGS, all of them
    make play NAME=character ARGS=Yaro            what one character looks like as it moves and drives, and what it costs
    make play NAME=same ARGS=before                 the same frames every time, for tools/compare.py

They use the real level, bin/open_world.txt, and the helpers of tests/engine/Harness.h. Pictures go
to build/tests/tools/pictures. The folder is inside build/tests because the tests link every object
file they find in build, except those in there.
"""

import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tests"))
sys.dont_write_bytecode = True
import run as tests

TIMEOUT = 1200  # Seconds
OUT = tests.OUT = ROOT / "build" / "tests" / "tools"
RUN = tests.RUN = OUT / "run"
SCENE = "Scene_IC_Camp"


def replace(text, old, new):
    if text.count(old) != 1:
        sys.exit(f"tools/play.py no longer fits {SCENE}.cpp: found {text.count(old)} of {old}")
    return text.replace(old, new)


def photo_scene():
    """The camp scene, with a camera that photos.cpp places and instruments it can leave out."""
    source = (ROOT / f"src/scenes/{SCENE}.cpp").read_text()
    source = replace(source, "    updateCamera(dt);\n", "    updateCamera(dt);\n    if (photoCamera) photoCamera();\n")
    source = replace(source, "    else          m_hud->render(", "    else if (!photoHidesHud) m_hud->render(")
    source = replace(source, "\n    drawFpsCounter();\n", "\n")
    path = OUT / f"{SCENE}.cpp"
    path.write_text("#include <functional>\nextern std::function<void()> photoCamera;\nextern bool photoHidesHud;\n"
                    + source)
    return path


def same_scene():
    """The camp scene, where every frame takes as long and nothing depends on the clock, the mouse or other threads."""
    source = (ROOT / f"src/scenes/{SCENE}.cpp").read_text()
    source = replace(source, "    float currentTime = m_game.getElapsedClock().getElapsedTime().asSeconds();\n",
                     "    float currentTime = m_lastFrameTime + 1.0f / 60.0f;\n")
    source = replace(source, "sf::Mouse::getPosition(m_game.window())", "sameMouse")
    source = replace(source, "sf::Mouse::isButtonPressed(sf::Mouse::Button::Left)", "false")
    source = replace(source, "    m_entityManager.update();\n}\n\nstd::string_view",
                     "    m_entityManager.update();\n    sameSettle(*this);\n}\n\nstd::string_view")
    source = replace(source, "\n    drawFpsCounter();\n", "\n")
    path = OUT / f"{SCENE}.cpp"
    path.write_text("#include <SFML/System/Vector2.hpp>\nclass Scene_IC_Camp;\nextern sf::Vector2i sameMouse;\n"
                    "void sameSettle(Scene_IC_Camp&);\n" + source)
    return path


SCENES = {"photos": photo_scene, "character": photo_scene, "same": same_scene}


def level(name):
    """The real level without the choice of a character, at a time with good light."""
    text = (ROOT / "bin" / "open_world.txt").read_text()
    leave_out = "Character|Animals|Walker|Buggy|Watercraft|Biplane" if name == "photos" else "Character"
    text = re.sub(rf"^(?:{leave_out}) .*\n?", "", text, flags=re.M)
    text = re.sub(r"^DateTimePlace .*", "DateTimePlace 2026 8 4 15", text, flags=re.M)
    more = "Fancies 1000\n" if name == "same" else ""
    return text.rstrip("\n") + "\nWeather fixed\n" + more


def main():
    programs = sorted(p.stem for p in (ROOT / "tools/play").glob("*.cpp"))
    if len(sys.argv) < 2 or sys.argv[1] not in programs:
        sys.exit(f'Usage: make play NAME=... ARGS="...". There are: {", ".join(programs)}')
    name, arguments = sys.argv[1], sys.argv[2:]

    OUT.mkdir(parents=True, exist_ok=True)
    tests.prepare_run_folder()
    (RUN / "open_world.txt").write_text(level(name))

    flags = [f for f in tests.CXX_FLAGS if not f.startswith("-O")] + ["-O1", "-w", "-fno-access-control",
             *tests.INCLUDES, "-Isrc/scenes", "-Itests/engine"]
    own = {"main.o", "GameEngine.o"}
    sources = [tests.hidden_engine(), ROOT / f"tools/play/{name}.cpp"]
    if name in SCENES:
        own.add(f"{SCENE}.o")
        sources.append(SCENES[name]())
    objects = [str(p) for p in (ROOT / "build").rglob("*.o")
               if ROOT / "build/tests" not in p.parents and p.name not in own]

    print("Building...", flush=True)
    made = [OUT / f"{source.stem}.o" for source in sources]
    with tests.ThreadPoolExecutor() as pool:
        if not all(list(pool.map(tests.build, [[*tests.CXX, *flags, "-c", s, "-o", o] for s, o in zip(sources, made)]))):
            sys.exit("It did not build")
    if not tests.build([*tests.CXX, *made, *objects, *tests.LDFLAGS, "-o", OUT / name]):
        sys.exit("It did not link")
    if name == "same":  # Every folder it is given is another run
        folders, parts = arguments or ["same"], ["foot", "orbs", "land", "sea", "sky"]
        for folder in folders:
            shutil.rmtree(OUT / "pictures" / folder, ignore_errors=True)
            (OUT / "pictures" / folder).mkdir(parents=True)
        env = dict(os.environ, OMP_NUM_THREADS="4", OMP_WAIT_POLICY="passive")
        def play(run):
            with open(OUT / f"same_{'_'.join(run)}.log", "w") as log:
                return subprocess.run([OUT / name, *run], cwd=RUN, env=env, stdout=log, stderr=log, timeout=TIMEOUT).returncode
        with tests.ThreadPoolExecutor(4) as pool:
            code = max(map(abs, pool.map(play, [(folder, part) for part in parts for folder in folders])))
        print("It failed, see build/tests/tools/same_*.log" if code else "It ran to the end")
    else:
        try:
            code = subprocess.run([OUT / name, *arguments], cwd=RUN, timeout=TIMEOUT).returncode
        except subprocess.TimeoutExpired:
            sys.exit(f"Stopped after {TIMEOUT} seconds")
    print(f"Pictures are in {(OUT / 'pictures').relative_to(ROOT)}")
    sys.exit(code)


if __name__ == "__main__":
    main()
