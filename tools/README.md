# Tools

Nothing here is part of the game. The tools make its assets and take pictures of it. What they put in `build/` can be made again.

## Models: `blender/`

These scripts model everything in these Blender files from scratch:

| Script | Blender file | Models |
|---|---|---|
| `trees.py` | `art/props/trees.blend` | the trees, young and old |
| `plants.py` | `art/props/plants.blend` | bushes, berries, grasses, bulrushes, pitcher plants |
| `rocks.py` | `art/props/rocks.blend` | the boulders |
| `campfire.py` | `art/props/campfire.blend` | the campfire: stones, logs and ash. The game adds the flames |
| `animals.py` | `art/props/animals.blend` | the hare, in parts that move |
| `quadrupeds.py` | `art/props/quadrupeds.blend` | deer, wolf, bear, puma, porcupine and the other four-legged animals, in parts that move |
| `birds.py` | `art/props/birds.blend` | crane, eagle, puffin, crow, goose and grouse, in parts that move |
| `basilica.py` | `art/props/basilica.blend` | the Basilica of St. John the Baptist |
| `cabot_tower.py` | `art/props/cabot_tower.blend` | Cabot Tower on Signal Hill |
| `the_rooms.py` | `art/props/the_rooms.blend` | The Rooms, the museum and archives |
| `confederation_building.py` | `art/props/confederation_building.blend` | the Confederation Building |
| `mary_browns_centre.py` | `art/props/mary_browns_centre.blend` | Mary Brown's Centre, the arena |

```sh
blender -b --factory-startup --python tools/blender/trees.py              # only pictures, in build/blender
blender -b --factory-startup --python tools/blender/trees.py -- export    # also writes the .blend and the .glb files
```

`export` overwrites the Blender file, so anything changed in it by hand is lost. Either keep to the script, or give it up for that file. `plants.py`, `rocks.py` and `campfire.py` read the helpers at the top of `trees.py`.

`trees.py -- seasons` also draws the trees in autumn and winter colours, as a first idea for the seasons.

`animals.py -- hop` also makes the pictures of a film of the hare hopping, and `-- check` only measures whether its feet sink or slide. That hop is for looking at the model; the game has its own rules, in `src/environment/Hare.cpp`.

The scripts of the buildings, from `basilica.py` on, share `buildings.py`: materials, walls and what is on them, the export and the pictures. The origin is where a building's height is taken from the ground: the front doors, or the middle of Cabot Tower. The walls go 5 to 10 m deeper, so they can stand on a slope.

The fences, the bridge and the vehicles have no script: their Blender files are the source.

## Critters from recipes: `critters/`

What the game uses in its critter scene, see [Making critters](../README.md#making-critters). An agent describes a four-legged animal in a recipe, which is only data, and these build and check it.

```sh
python3 tools/critters/critter.py tools/critters/examples/fox.json   # builds it in build/critters, checks it and takes pictures
python3 tools/critters/maker.py --wish "a grumpy badger"             # has Claude Code write the recipe, until it passes
python3 tools/critters/test.py                                       # whether they notice what goes wrong, without a real agent
```

`GUIDE.md` is what the agent gets to read. `trial/` has the recipes of a first trial, in which ten agents made one each. What the last agent was told and answered is in `build/critters/agent.log`.

## Landmarks from recipes: `landmarks/`

An agent models a real building from its footprint and photos. In the game, **Landmarks** in the menu does all of this with one button. By hand:

```sh
python3 tools/landmarks/describe.py bin/StJohns.region way/39248805 Basilica                  # its footprint, from a region that lists its landmarks
python3 tools/landmarks/photos.py build/landmarks/Basilica/landmark.json                      # photos from Wikimedia Commons, and where they were taken
python3 tools/landmarks/maker.py build/landmarks/Basilica                                     # has Claude Code write the recipe, until it passes
make play NAME=landmarks ARGS="Basilica"                                                      # pictures in the game, where it really stands
python3 tools/landmarks/maker.py --region bin/StJohns.region --landmark way/39248805 --keep bin/landmarks   # all of that in one, as the game does it. Stops when its input ends
python3 tools/landmarks/landmark.py recipe.json build/landmarks/Basilica                      # builds and checks any recipe
python3 tools/landmarks/test.py                                                               # whether the checks notice what goes wrong, without an agent
python3 tools/landmarks/test_batch.py                                                         # whether a whole region is worked through as it should, with a stand-in for the agent
```

### All landmarks of a region: `batch.py`

```sh
python3 tools/landmarks/batch.py find bin/StJohns.region                  # looks for photos of each, and has the agent check them
python3 tools/landmarks/batch.py skip bin/StJohns.region "The Glacier"    # leaves some out. take brings them back, or has failed ones tried again
python3 tools/landmarks/batch.py build bin/StJohns.region --most 5        # makes them one at a time, the most important first
```

In the game, **Make many** on the map of landmarks does the same. Both know what the other has done.

It works for any region that lists its landmarks, such as those in `bin/locations`. `find` first leaves out what can't be made: bridges, what has no outline, and places that aren't buildings. Then it downloads the photos, and the agent says whether they are good enough: `good` has two sides or more, `fair` one clear view, and `poor` isn't made. It ends with what the rest would use, and a page with all photos, `build/landmarks/lists/<region>.html`, where boxes can be unticked.

`build` says what it is about to use, and asks. Everything can be stopped with Ctrl+C and goes on from there the next time. It also stops when the plan's allowance is used up, or waits for more with `--wait`. What each one really used is in its `spent.json`, and once there are three of those, the estimates go by them. One landmark took about 230,000 tokens on 2027-01-01, 39,000 of them written, which is $1.25 at the prices of the API.

The agent has no tools and never goes online: `photos.py` fetches the photos, and the agent only sees them. `GUIDE.md` is what it gets to read, and `examples/Chapel` shows every kind of shape.

Every colour comes from `bin/building_materials.json`, and recipes can't add any. The materials aren't in `materials.json`, because each entry there takes up two layers of the terrain's textures. Models with the same material name share one place in the game's table, so the whole library takes 95 of 2048, however many landmarks there are.

`trial/` has the recipes of three landmarks, made on 2027-01-01, each by an agent of its own, in 3 to 5 minutes. `photos.json` names the photographers and licences; the photos themselves stay in `build/`.

## A trial ecosystem: `ecosim/`

Critters on a hex grid that live by rules such as "eats anything red that is smaller than me". Nothing of it is in the game. There is nothing to look at, only numbers.

```sh
python3 tools/ecosim/run.py check   # energy, repeatability, and rules that are wrong
python3 tools/ecosim/run.py red     # does something that eats red make its prey less red?
python3 tools/ecosim/run.py long    # who is left after a hundred years
python3 tools/ecosim/run.py free    # what happens when eating everything costs nothing
python3 tools/ecosim/run.py gut     # does a gut of five substances keep several kinds alive? About 15 minutes
python3 tools/ecosim/run.py hide    # the same, where hiding does not pay
python3 tools/ecosim/run.py berries # berries that need somebody to carry their seeds
python3 tools/ecosim/run.py coats   # berries that may change how much they need them, and a larger land. Over an hour
python3 tools/ecosim/run.py tune '{"sun": [150, 200]}' 60 --shuffled   # tries laws on the tuning seeds
```

- **Rules** (`Rule.h`) compare what can be measured: red, green, blue, bright, size, speed, warm, wet, loud, pointed, square and tall, and whether it is dark or cold or the critter is hungry. They are joined with all, any and not. A rule is data: it can be read, said in words, mutated and crossed, and always stays valid.
- **`world.json`** has the critters, each with a body and what it eats, fears and likes, and the laws of the world.
- **A gut** gets out of food what it is made for: fibre, sugar, meat, shell, and how much poison it can clear. It has room for 100 in all, and half the room for something gives a quarter of the food. What is no good fills the stomach until it has passed. What a critter goes for is its diet; what it gets out of it is its gut. `"gut": 0` in the laws leaves it out.
- **Seeds** of berries travel in whatever ate them, and grow where that critter finds room. `"withers"` is how old bushes get, and `"alone"` how rarely they spread without help.
- **Minerals** come back only with what dies and what is left, if `"soil"` is 1.
- **Nobody scores the critters.** Those that find food, get away and find a mate have young, with a mix of both parents and small changes.
- **Energy** comes only from the sun, or with newcomers, and leaves only as heat. The program stops if that doesn't come out exactly.
- **Everything is a whole number**, so one seed always gives the same history, whatever compiled it.

**What came out of it** and where to go on is in [ecosim/EXPERIMENTS.md](ecosim/EXPERIMENTS.md), a notebook of every experiment with its question, its result and its mistakes. `ecosim/records` has a small table for each. Add to both whenever there is a new experiment.

## Pictures and speed: `play/`

These programs play the real game in a hidden window, like the engine tests.

```sh
make play NAME=views                          # pictures at a few places, and how long a frame takes there
make play NAME=animals                        # every kind of animal, and what a crowd costs. ARGS=Deer for one kind
make play NAME=critter ARGS="'a grumpy badger' '+longer legs'"   # wishes in the critter scene, with the real agent
make play NAME=character ARGS=Yaro            # a character close by as it moves and drives, and what it costs. ARGS="Yaro drives" for one part
make play NAME=firelight                      # the campfire and the fireflies by day, dusk and night, and what they cost. ARGS=look or ARGS=speed for one part
make play NAME=photos ARGS="01 13" SIZE=4K    # staged pictures, such as those in the portfolio
make play NAME=same ARGS=before               # the same frames every time, in a folder called before
```

`photos` takes the scenes in `play/shots.inc` whose names start with one of the `ARGS`, or all of them. `SIZE` is `4K` or `QHD`, or 1280×720 if left out. Vehicles stay where an earlier scene left them, so take scenes with vehicles one at a time.

`film` films the shots in `play/film_shots.inc`, all of them or those named in `ARGS`, and `film.py` cuts them into the demo film:

```sh
make play NAME=film ARGS="fire boat" SIZE=small PREVIEW=4   # only four small pictures of each, to try things out
make play NAME=film                                         # the clips, in 1080p. SIZE=4K or QHD for larger ones
python3 tools/film.py                                       # build/tests/tools/clips/demo.mp4
```

It needs `ffmpeg`, and Pillow for the titles. Time in the game doesn't depend on how long a frame takes to draw, so it also works without a graphics card, with `LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a` in front: 1080p took about an hour on 4 cores with four shots at a time, and `play.py` films one after the other. The cuts follow the beat of the music, so new music needs new numbers at the top of `film.py`. The friends at the campfire are there only for the film: the game doesn't draw those nobody plays yet.

`same` shows whether moving code around changed the game. It walks, swims, rides and flies through a script in which every frame takes 1/60 s, and writes down where everything is. Run it before and after, and compare. Not a pixel or digit may differ:

```sh
make play NAME=same ARGS=after
python3 tools/compare.py build/tests/tools/pictures/before build/tests/tools/pictures/after
```

It turns off multisampling, with which the graphics card draws even the same frame a little differently each time. Compare only runs from the same computer.

The pictures go to `build/tests/tools/pictures`. `contact_sheet.py` puts a folder of them on one sheet.

To add a program, put a `.cpp` file in `play/`. `play/staging.inc` has what `photos` and `film` share.

## Others

- `region.py` looks into region files and changes their levels, see [Locations](../README.md#locations).
- `cloud_setup.sh` installs what the build needs on an Ubuntu 24.04 machine, such as one in the cloud. It builds SFML 3 from source, and can be run again safely.
- `make_sea_sounds.py` makes the sounds of the sea, and `make_fire_sound.py` the crackling of a campfire.
