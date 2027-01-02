# Working on Initial Conditions

A C++23 open-world game on OpenGL 4.1 and SFML 3, for Linux and macOS. [README.md](README.md) explains how the parts work and how to add props, fences, bridges and plants. [ROADMAP.md](ROADMAP.md) says what comes next and what is on hold. This file holds what those two don't: the rules, and the choices that are already made.

This repository is public. Keep personal details out of it.

## Build and test

```sh
make -j8                        # builds bin/sfmlgame
make run                        # plays it, from bin/
make test                       # everything: about 8 minutes, so run it in the background
make test ONLY="Diving Gates"   # only some; the names are in tests/run.py
make play NAME=views            # pictures and frame times at a few places, see tools/README.md
```

- While working, run the tests that cover the change. Run them all before proposing a commit.
- `tests/rules` checks single classes without a window. `tests/engine` plays the real game in a hidden window, so it needs a display and OpenGL 4.1.
- The engine tests start from `tests/open_world.txt`, not `bin/open_world.txt`.
- Leave no `.o` files in `build/` outside `build/tests`: the tests link every one they find.
- `make clean` deletes all of `build/`. Keep nothing there that can't be made again.
- Look at pictures of anything visible before calling it done. Logs and pictures of the tests are in `build/tests`.
- For anything that may cost speed, measure before and after. The game should hold 60 frames per second at 2560×1440 on an RTX 2070 SUPER, and run smoothly on a MacBook Air.

### On a cloud machine

`tools/cloud_setup.sh` installs what the build needs on Ubuntu 24.04, if it isn't there yet. Rules, simulation, refactoring and reviews suit the cloud; shaders, speed and the whole set of engine tests don't. [ROADMAP.md](ROADMAP.md) has the details: how to run engine tests without a screen, and which ones fail there only because it is slow. Before merging work from the cloud, run all tests on a computer with a graphics card.

## Rules

- **Commits:** commit and push only when asked, each time. Stage files by name, never `git add -A`. The subject is a short sentence in the imperative, such as "Let the land plant itself".
- **OpenGL 4.1 and GLSL 4.10 at most**, the newest macOS has: no compute shaders, no shader storage buffers.
- **Line endings:** these files use CRLF, so keep it: `Makefile`, `bin/assets.txt`, `src/core/main.cpp`, `src/core/Action.hpp`, and the `.cpp` and `.h` of `Assets`, `GameEngine`, `Scene` and `Scene_Menu`.
- **Never commit `bin/controls.json`** or change it: it holds the player's own controls on that computer.
- **Start position:** the one in `bin/open_world.txt`, on the shore by the vehicles, is deliberate. Don't commit another one used for testing.
- **Models:** `animals.blend`, `quadrupeds.blend`, `birds.blend`, `characters.blend`, `trees.blend`, `plants.blend`, `rocks.blend`, `basilica.blend`, `cabot_tower.blend`, `the_rooms.blend`, `confederation_building.blend`, `mary_browns_centre.blend` and `campfire.blend` are made by the scripts in `tools/blender`. Change the script, not the file. Delete `.blend1` backups.
- **Landmarks:** never commit or clear `bin/landmarks/`: it holds those that the agent has made, or that come from the catalogue.
- **Threads:** the game limits OpenMP to half the cores on purpose. Using all of them made frames wait.

## Facts to know

- Metres; Y is up, −Z is north and forward, +X is east. The sea is at 0 m.
- `New Game` lists locations: `bin/locations.json` has those of the game, and `bin/locations/`, which Git ignores, those that the player has made or been given, each a single `.region` file. Never commit or clear that folder: it is the player's own. [docs/region-format.md](docs/region-format.md) describes the format: `src/landfall/terrain/regionfile.py` in Landfall writes it. Change all three together, and raise its version if older games can't read the new one.
- The land of St. John's is 21×21 tiles of 1024 m around St. John's, Newfoundland. Landfall, in `../landfall-app`, a repository of its own, makes the tiles, with a bed for the sea, lakes and rivers. It stays a separate program on purpose, so that it can be updated without the game: the game finds it or downloads its newest release, and only relies on what its README promises. Lakes and rivers lie higher than the sea: ask `Land::stillWaterAt`, not the sea level.
- The camp scene, `src/scenes/Scene_IC_Camp.cpp`, loads a level, passes on the input, and says in which order everything moves and is drawn. The parts are classes of their own, listed in [README.md](README.md#the-parts-of-the-camp). Change those, and the scene only for a new line in a level or a frame. Put new things in classes of their own.
- Two branches can work at the same time if they change different parts. Don't let them change the same one.
- Rules of movement, flight, planting and so on are in `src/environment`, apart from drawing, so they can be tested without a window. Keep it that way.
- Settings that need trying out live in JSON files in `bin/`, not in the code.

## Settled choices

Ask before changing any of these.

### The game
- The three playable characters are **Tomosuke** ("Tomo", the mushroom), **Yarō** (with the mohawk) and **Ojō** (the beetle). The game shows only these names, spelled with the ō.
- Players only play: they never make or share anything. All tools are for whoever works on the game, and only there with `bin/workshop.json`. What players get comes one way, from `initial-conditions-assets`.
- Nothing may assume that there is only one of them in the world: the others may appear as friends, or as other players.
- Cranes and eagles live among the animals. The game has no enemy for now.
- Characters are about 1 m tall.
- Plants and trees should give the impression of the real ones; they needn't be accurate. Trees come in all ages, with a few giants, and nothing should look planted in rows.
- The bridge is modelled on the Eric Harvie Bridge in Calgary. Keep it recognisable: four leaning concrete legs, a round blue handrail, blue cable drums.
- Boulders can be stood on wherever they look like it.
- Roads look like toys: thick, smooth ribbons with raised edges, and junctions without a kink. Consistency matters more than fidelity to the street plan. They come from Landfall's rules alone: change a rule, never one place by hand. Tiles are never final, and get better with each release.

### Controls
- As a character the player turns the camera, with the mouse or the right stick, and WASD or the left stick go that way as the camera sees it. `Turn the camera` in the options brings back the older way, where the player turns the character.
- In first person on foot and in the walker the mouse sets the heading, W and S walk, A and D strafe.
- The buggy and the watercraft steer with A and D, and the mouse only looks around.
- The biplane flies to where the mouse looks. Its throttle stays where it is put.
- On a controller, as a character: A jumps or comes up, B crouches or dives, X or RB is the special move, Y uses things and climbs in, RT or pressing the left stick runs, LT looks closer. In the biplane the left stick is pitch and roll, the bumpers are the rudder, the triggers move the throttle, the right stick looks around, and pressing it looks behind.
- Whichever device was touched last is in charge.

### Camera and light
- Without a vehicle the third-person camera goes round where the player puts it. Left alone, it drifts back gently behind the character while that is on its way.
- Behind a vehicle it is an independent cameraman: it lags behind and comes round slowly, keeping the character and the land ahead in the picture. Never tie it to the mouse or the heading there. The player only influences it, always smoothly.
- It keeps the same view while the character bounces as while it rolls. By default it stays 20 m back.
- The headlamp belongs to the character and points where the body really faces. It is wide rather than bright.
