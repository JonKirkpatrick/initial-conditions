# Tools

Nothing here is part of the game. The tools make its assets and take pictures of it. What they put in `build/` can be made again.

## Models: `blender/`

These scripts model everything in four of the Blender files from scratch:

| Script | Blender file | Models |
|---|---|---|
| `trees.py` | `art/props/trees.blend` | the trees, young and old |
| `plants.py` | `art/props/plants.blend` | bushes, berries, grasses, bulrushes, pitcher plants |
| `rocks.py` | `art/props/rocks.blend` | the boulders |
| `basilica.py` | `art/props/basilica.blend` | the Basilica of St. John the Baptist |

```sh
blender -b --factory-startup --python tools/blender/trees.py              # only pictures, in build/blender
blender -b --factory-startup --python tools/blender/trees.py -- export    # also writes the .blend and the .glb files
```

`export` overwrites the Blender file, so anything changed in it by hand is lost. Either keep to the script, or give it up for that file. `plants.py` and `rocks.py` read the helpers at the top of `trees.py`.

`trees.py -- seasons` also draws the trees in autumn and winter colours, as a first idea for the seasons.

`basilica.py` stands by itself. The front doors are at the origin's height, and the walls go 7 m deeper, so it can stand on a slope.

The fences, the bridge and the vehicles have no script: their Blender files are the source.

## Pictures and speed: `play/`

These programs play the real game in a hidden window, like the engine tests.

```sh
make play NAME=views                          # pictures at a few places, and how long a frame takes there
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
