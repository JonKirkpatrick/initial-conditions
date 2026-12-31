# Tools

Nothing here is part of the game. The tools make its assets and take pictures of it. What they put in `build/` can be made again.

## Models: `blender/`

These scripts model everything in ten of the Blender files from scratch:

| Script | Blender file | Models |
|---|---|---|
| `trees.py` | `art/props/trees.blend` | the trees, young and old |
| `plants.py` | `art/props/plants.blend` | bushes, berries, grasses, bulrushes, pitcher plants |
| `rocks.py` | `art/props/rocks.blend` | the boulders |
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

`export` overwrites the Blender file, so anything changed in it by hand is lost. Either keep to the script, or give it up for that file. `plants.py` and `rocks.py` read the helpers at the top of `trees.py`.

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

## Pictures and speed: `play/`

These programs play the real game in a hidden window, like the engine tests.

```sh
make play NAME=views                          # pictures at a few places, and how long a frame takes there
make play NAME=animals                        # every kind of animal, and what a crowd costs. ARGS=Deer for one kind
make play NAME=critter ARGS="'a grumpy badger' '+longer legs'"   # wishes in the critter scene, with the real agent
make play NAME=photos ARGS="01 13" SIZE=4K    # staged pictures, such as those in the portfolio
make play NAME=same ARGS=before               # the same frames every time, in a folder called before
```

`photos` takes the scenes in `play/shots.inc` whose names start with one of the `ARGS`, or all of them. `SIZE` is `4K` or `QHD`, or 1280×720 if left out. Vehicles stay where an earlier scene left them, so take scenes with vehicles one at a time.

`same` shows whether moving code around changed the game. It walks, swims, rides and flies through a script in which every frame takes 1/60 s, and writes down where everything is. Run it before and after, and compare. Not a pixel or digit may differ:

```sh
make play NAME=same ARGS=after
python3 tools/compare.py build/tests/tools/pictures/before build/tests/tools/pictures/after
```

It turns off multisampling, with which the graphics card draws even the same frame a little differently each time. Compare only runs from the same computer.

The pictures go to `build/tests/tools/pictures`. `contact_sheet.py` puts a folder of them on one sheet.

To add a program, put a `.cpp` file in `play/`.

## Others

- `cloud_setup.sh` installs what the build needs on an Ubuntu 24.04 machine, such as one in the cloud. It builds SFML 3 from source, and can be run again safely.
- `make_sea_sounds.py` makes the sounds of the sea.
- `height_to_sphere_normal.py` turns a height map into a normal map for an orb.
