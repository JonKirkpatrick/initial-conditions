# Initial Conditions

A 3D open-world engine and game written in C++23. It renders real terrain streamed from elevation data, with a day/night sky, ocean, shadows and ambient occlusion, on SFML and OpenGL. The current scene is a camp on the coast near St. John's, Newfoundland.

This is a work in progress. The renderer targets OpenGL 4.1, the newest version macOS supports, so it runs on both Linux and macOS.

## What's in it

- **Entity-component system.** Structure-of-arrays storage with sparse-dense packing, generational handles, and deferred spawn/destroy queues. Components of one type sit in contiguous arrays for cache locality.
- **Terrain streaming.** `TerrainStreamer` keeps a window of tiles around the camera, loads them on a background thread, and uploads them to GL texture arrays through pixel buffer objects so the render loop doesn't stall.
- **Real elevation data.** The tiles show the St. John's area, from the Copernicus elevation model, with a bed for the sea, lakes and rivers.
- **Rendering.** About 40 GLSL shaders: terrain, ocean, SSAO, shadows, atmosphere, and clouds that drift with the wind. Materials and shaders are described in `bin/materials.json` and `bin/shaders/shader_locations.json`.
- **Astronomy.** The sky is driven by a date, time and place (set in `bin/open_world.txt`, along with how cloudy it is at first). The wind and the clouds then change by themselves every few minutes, and the waves and the surf with them. `Weather fixed` in the same file stops that, and the Weather tab of the F12 overlay can call up any kind.
- **UI and audio.** Dear ImGui overlays, a map like the screen in a car, and SFML audio. Surf is timed to the waves that break on the shore nearest to you; `tools/make_sea_sounds.py` makes its sounds, and recordings can take their place. A campfire crackles, from `tools/make_fire_sound.py`.

## Layout

```
src/
  core/         engine loop, assets, input actions, world coordinates
  ecs/          entity manager and component types
  environment/  terrain streaming, topography, astro/sky
  renderer/     camera, UBOs, instance buffers, shader locations, GL backend
  scenes/       menu, the main camp scene and its parts
  ui/           HUD and theme
  audio/        audio manager
  thirdparty/   Dear ImGui
bin/            runtime assets (shaders, textures, sounds, config)
tests/          checks that play the real game in a hidden window
art/            Blender files of the models
tools/          scripts that make models and sounds, and take pictures of the game
website/        Docusaurus documentation site
```

### The parts of the camp

`src/scenes/Scene_IC_Camp.cpp` loads a level, passes on the input, and says in which order everything moves and is drawn. The rest is up to these classes:

| Where | Class | What it does |
|---|---|---|
| `src/scenes` | `PlacedProps`, `Gates` | Placed props, fences and bridges, and the gates in them |
| `src/scenes` | `Ribbons` | The map's roads, with their bridges |
| | `Characters` | The characters: making them, their physics and eyes |
| | `Figures` | What kinds of characters there are, their bodies, and drawing them |
| | `Animals` | Hares, deer, bears, puffins and the others: making them, their eyes, and drawing them |
| | `Vehicles`, `Ride` | The vehicles, and a character's way in, through the world and out again |
| | `PlayedCharacter`, `OnFoot` | The player as a character, and in first person: walking, swimming, diving |
| | `FiresAndFireflies` | Campfires and fireflies: their light, their looks and their sound |
| | `CritterStudio` | The panel where the player describes a critter, and bringing it into the world |
| | `RegionFile`, `RegionInfo`, `Landmarks`, `TerrainManifest` | Outside the camp: a region in a single file, what it says about itself, its landmarks, and reading its tiles |
| | `Scene_Landmarks`, `LandmarkBuilder`, `LandmarkQueue` | Outside the camp: the map of a region with its landmarks, and having the agent make one, or many |
| | `MadeLandmarks`, `LandmarkShelf` | Standing those in the world, and the folder that they are in |
| | `Scene_Catalogue`, `SharedLibrary`, `Catalogue`, `ModelPreview` | Outside the camp: landmarks that players share, downloading them, the list of them, and looking at one model by itself |
| | `ShareForm`, `LandmarkLetter`, `Browser` | Outside the camp: proposing a landmark for that list, packing it into a link, and opening the player's browser |
| | `LocationBuilder`, `Scene_NewLocation` | Outside the camp: having Landfall make a new location, and the map to pick it on |
| `src/core` | `LandfallApp` | Outside the camp: finding Landfall on this computer, and downloading it |
| | `CharacterSelect`, `Overlay` | Choosing a character, and the F12 window |
| `src/ui` | `PhotoCamera` | Photos stamped with where they were taken |
| `src/environment` | `Land` | How high the ground, the bridges and the water are at a place, and what covers it |
| `src/renderer` | `TerrainPass`, `OceanPass` (with lakes and rivers), `SkyPass`, `EyePass`, `WildPlants` | Drawing one thing each |
| | `GBuffer`, `ShadowMaps`, `AmbientOcclusion`, `LightingPass` | Light and shadow |
| | `Glows` | Flames, sparks and fireflies |
| | `Minimap` | The map in the corner, and its lit frame |
| | `RegionMap`, `MapRoads` | Outside the camp: a whole region as a map, and the roads on both maps. `LandPicture`, in `src/ui`, paints the land |

## Building

Requirements: a C++23 compiler (g++ is what the Makefile uses), GNU Make, OpenMP, and these libraries:

- SFML 3 (graphics, window, system, audio)
- GLEW
- OpenGL
- zlib

Linux:

```sh
make        # builds bin/sfmlgame
make run    # builds and runs from bin/
make clean
```

macOS: the Makefile expects SFML 3, GLEW, GLM, nlohmann-json and libomp from Homebrew, under `/opt/homebrew/opt`. zlib comes with the system.

The game must run from `bin/`, since it loads `assets.txt` and other files relative to it. `make run` does this for you.

## Testing

```sh
make test                       # everything, in a few minutes
make test ONLY="Diving Gates"   # only some
```

This needs Python 3 and a display. The tests in `tests/rules` check single classes. Those in `tests/engine` play the real game, muted and in a hidden window, from the start position in `tests/open_world.txt`, so changing `bin/open_world.txt` does not affect them. Logs go to `build/tests`, and pictures of what they saw to `build/tests/pictures`.

A new engine test is a `.cpp` file in `tests/engine` that includes `Harness.h`, plus a line in `tests/run.py`.

## Controls

These are the controls the game comes with. To change them, open `Options` in the main menu, or press P while playing, which pauses the game. On a controller, Menu goes to the main menu. The Controls tab has the keys and buttons. The Feel tab sets how quickly the mouse and the stick turn, whether they turn the camera or the character, and can reverse up and down. If a key already does something else, the menu offers to swap the two.

Changes are saved to `bin/controls.json`, which Git ignores, so every computer has its own. If the game comes with other buttons later on, a saved file follows, except for what the player changed: that is what `LAYOUT` in `src/core/Bindings.cpp` is for. Without that file the game uses its defaults, which are in `src/core/Bindings.cpp`. Escape, F12 and the Menu button cannot be changed.

`New Game` lists the [locations](#locations) to start in. There it begins by choosing who you are: Yarō, Ojō or Tomosuke ("Tomo"). A and D or the mouse go from one to the other, and Space, Enter or a click picks one. The `Character choose` line in `bin/open_world.txt` asks for this; with a name from `bin/characters.json`, such as `Character Yaro`, the game starts as that one straight away.

You play as one of the characters, seen from behind. V switches to walking on foot in first person, and back.

| Key | As a character |
| --- | --- |
| Mouse | Turn the camera round the character, and sink or raise it. Leave it alone and it drifts back behind you while you are on your way, unless you come towards it |
| W / A / S / D | Run ahead, to the left, back or to the right, as the camera sees it. The character turns to where it goes |
| Left Shift | Run faster, or swim faster |
| Space | Jump. Hold it to jump higher. In the water, come up, and at the surface jump out |
| C | Crouch and creep along. In the water, dive. Let go to stay at that depth |
| Left mouse | Special move. Yarō rolls for as long as it is held. Down a hill he gets very quick, and can hardly steer. Ojō opens her wings for as long as it is held: she falls slowly and glides far. From the ground she takes a leap first. Tomosuke flips onto his springy cap and bounces up high: once for a tap, and higher every time while it is held |
| Right mouse | Look closer for as long as it is held |
| Middle mouse | Bring the camera back behind the character |
| Mouse wheel | Move the camera closer or further away |
| Tab | Play on as the next character |
| E | Open or close the gate in front of you, or climb into the walker, the buggy, the watercraft or the biplane |

With `Turn the camera` off in the options, the mouse turns the character instead, and the camera comes round behind it in its own time. A and D then step to the sides.

| Key | In the walker |
| --- | --- |
| Mouse | Look around. The walker turns to where you look, and the guns follow |
| W / S | Walk forward / backward |
| A / D | Step to the left / right |
| Left Shift | Run |
| Space | Jump |
| E | Open or close the gate in front of you. Without one, stop and climb out |
| V | Look from the cockpit or from behind |

| Key | In the buggy |
| --- | --- |
| Mouse | Look around without steering. Leave it alone and the view goes back to the way ahead |
| W | Throttle |
| S | Brake, and then reverse |
| A / D | Steer |
| Space | Handbrake, to swing the back round |
| E | Open or close the gate in front of you. Without one, stop and climb out |
| V | Look from the cockpit or from behind |

| Key | In the watercraft |
| --- | --- |
| Mouse | Look around without steering |
| W / S | Ahead / astern |
| A / D | Steer |
| C | Dive for as long as you hold it. The air lasts for 20 seconds |
| Space | Below the surface, blow the tanks: it shoots up and leaps out of the water |
| E | Stop and climb out, also into the water |
| V | Look from the cockpit or from behind |

| Key | In the biplane |
| --- | --- |
| Mouse | Fly to where you look. It leans into its turns by itself |
| W / S | More / less throttle, which stays where you put it. On the ground, W is enough to take off, and S brakes and then backs up |
| A / D | Roll in the air, steer on the ground |
| E | On the ground or on the water, stop and climb out |
| V | Look from the cockpit or from behind |

It lands on any fairly level ground: S to slow down, and then look down a little. Hitting something only makes it bounce. On the sea it floats and paddles slowly with W, but it has to reach a beach to take off again.

| Key | On foot |
| --- | --- |
| Mouse | Look around |
| W / S | Move forward / backward |
| A / D | Move left / right (hold Left Ctrl to turn instead) |
| Space | Jump, or kick up while swimming |
| C | Crouch, or dive while swimming. Below the surface you swim where you look |
| Left Shift | Sprint, or swim faster |
| E | Open or close the gate you are looking at |

| Key | Always |
| --- | --- |
| V | Switch between the character and walking on foot (not in a vehicle) |
| H | Headlamp: on, automatic or off. The frame of the map shows which |
| M | Large or small map |
| F | Toggle mouse look |
| F12 | Toggle the ImGui overlay |
| P | Pause, and open the options |
| Esc | To the main menu, and from there quit |

### Controller

An Xbox controller works as well, by Bluetooth, and on Linux by cable too. It can be switched on at any time, and the keyboard and mouse go on working beside it. Its buttons can be changed in the options as well.

| Control | As a character | In a vehicle |
| --- | --- | --- |
| Left stick | Go where you push, as the camera sees it. A gentle push goes slower | Steer. The walker goes where it points |
| Right stick | Turn the camera round the character, and sink or raise it | Look around. The walker turns there |
| Press left stick | Run until you stand still or press it again | |
| Press right stick | Bring the camera back behind the character | |
| A | Jump, or come up in the water | Jump, handbrake or leap |
| B | Crouch, or dive in the water | Dive |
| X, or RB | Special move | X: look from the cockpit or from behind |
| Y | Gates, and climbing in | Gates, and climbing out |
| Right trigger | Run or swim faster | Throttle, also with RB. The walker runs |
| Left trigger | Look closer | Brake, and then reverse, also with LB |
| LB | Play on as the next character | |
| Cross up / down | Move the camera closer or further away | The same |
| Cross left | Take a photo | The same |
| Cross right | Headlamp: on, automatic or off | The same |
| View | Large or small map | The same |
| Menu | To the menu, and from there to the options or back to the game | The same |

On foot in first person, the left stick walks and the right one looks around. Only the V key goes there and back.

A photo shows the screen as it is, stamped with the position of the player and the camera, and the direction the camera looks in as a vector of length 1. It goes to the folder `photos` beside the level, so usually `bin/photos`, and `photos.txt` there lists the same numbers. The options can give it a key as well.

With the controller, the biplane is flown by its stick:

| Controller | In the biplane |
| --- | --- |
| Left stick | Pull back to climb, push to dive, and to the sides to bank, which turns it. Held back it flies a loop. On the ground it steers |
| LB / RB | Rudder to the left / right |
| Right trigger / left trigger | More / less throttle, which stays where you put it. On the ground the left one brakes |
| Right stick | Look around. Let go, and the view drifts back |
| Press the right stick | Look behind, for as long as you hold it |
| Y | On the ground or on the water, stop and climb out |
| X | Look from the cockpit or from behind |

Let go of the stick and the wings slowly come level, unless it is upside down: there it stays until you roll it back. Moving the mouse goes back to flying where you look, and touching the controller takes over again.

`Left stick turns` in the options swaps turning and stepping to the sides. It only counts without a vehicle, and with `Turn the camera` off.

In the menu and while choosing a character, the left stick or the cross moves, and A picks.

On macOS the controller is read through Apple's GameController framework. One that it does not know is read through SFML instead, which leaves out the triggers. In vehicles other than the biplane, RB and LB do the same as the triggers, as long as they are not used for something else. On foot, pressing the left stick runs. If `bin/controls.json` was saved on a Mac before the triggers worked there, the rudder may have no button: `Reset the controls` in the options gives it LB and RB.

## The map

The map in the corner is flat, with what lies ahead at the top. `src/renderer/Minimap.cpp` draws it: the land in the colours of what covers it, from the `COVR` tiles, and the roads from their ribbons, by their width. `bin/minimap.json` holds its two sizes, its scale, and its colours by day and by night. Sizes are for a screen 1080 pixels high, and grow with it. The night's colours come when it is dark enough for the headlamp to switch itself on, whatever the headlamp is set to.

## Terrain tiles

All land is in [region files](docs/region-format.md), cut into tiles of 1024 m. [Landfall](https://github.com/JonKirkpatrick/landfall-app) makes them: `bin/StJohns.region` comes from `recipes/stjohns.toml` there. Heights are in metres above the real sea, which is at 0 m in the game too.

The `ROAD` tiles say how far it is to the edge of the nearest road, and whether that road is paved. `src/environment/Roads.h` reads them, `bin/shaders/common/roads.glsl` draws them, and plants keep off them. The roads one sees and drives on are ribbons, which the region lists: see [Roads](#roads). They hide what the tiles show, which is a metre narrower on each side. Plants go by both.

The `WATR` tiles hold the height of lakes and rivers, a little further than their banks, so that the shore is wherever the land comes through. `InlandPatches` draws them, with the same shader as the sea. Lakes lie flat, and rivers run down along their slope at up to 2.5 m/s and carry whatever floats in them. `Land::stillWaterAt` gives the height of whichever water there is at a place, so everything that swims, floats, drinks or keeps its feet dry should ask that, and not take the sea's.

The `COVR` tiles say what covers the land: woods, marshes, fields, towns and so on. `bin/cover.json` says what each does:

| Setting | Meaning |
|---|---|
| `woods` | Its most open and its densest places, on the scale that `plants.json` uses. |
| `trees`, `plants`, `rocks` | Share of those that would grow there otherwise. 1 if left out. |
| `wet` | `true` if plants that like hollows grow anywhere in it. |
| `tint` | What the colour of the grass is multiplied with. |
| `bare` | Share of gravel instead of grass. |

Where OpenStreetMap knows nothing, which is most of the land south of the town, the cover is `unknown`, and the seed alone decides where woods are.

### Locations

**New Game** lists the places a game can start in. St. John's comes with the game. **Add a Location** in the menu makes more: it shows a map of the world, where you draw a region, name it and build it. Landfall does the building in the background, and downloads what it needs. You can play meanwhile, but leaving the game stops it. On a controller the left stick moves the map, the triggers zoom, A puts a region in the middle, the cross changes its size, and X builds it.

[Landfall](https://github.com/JonKirkpatrick/landfall-app) is a program of its own, and gets its updates apart from the game. The game uses the first of these that writes the version of region files it knows:

1. `program` in `bin/landfall.json`. As it is, that is a `landfall-app` next to this repository, for those who work on both
2. The game's own copy, in `bin/landfall`, which Git ignores
3. On a Mac, Landfall among the applications
4. `landfall` in the `PATH`

If there is none, **Add a Location** offers to download the newest release from GitHub, for Linux on x86-64 and both kinds of Mac. The game checks what it got, tries it out, and only then puts it into `bin/landfall`. **Get the newest**, at the bottom of that page, replaces this copy; one that you installed yourself is yours to update. To remove it, delete the folder. Nothing is downloaded unless the player asks for it.

Every location is a single file in `bin/locations`, such as `Kenora.region`, with its land, its roads, its level and the credits for its data. To share one, pass on that file. To add one that somebody else has made, put it in that folder, and New Game lists it. [docs/region-format.md](docs/region-format.md) describes the format. Git ignores the folder. Besides the regions it holds:

| Where | What |
|---|---|
| `building/` | The region that Landfall is making, only until it is done |
| `cache/` | What Landfall downloaded. It can be deleted at any time |

**Delete a Location**, at the end of the list under New Game, deletes the file of a region for good, after asking. St. John's can't be deleted.

To change where one starts or which animals there are, take the level out, change it, and put it back. It is like `bin/open_world.txt`, but a region may not say everything, since it may come from anyone.

```sh
python3 tools/region.py show bin/locations/Kenora.region                  # what it is
python3 tools/region.py get-level bin/locations/Kenora.region kenora.txt
python3 tools/region.py set-level bin/locations/Kenora.region kenora.txt
python3 tools/region.py set-info bin/locations/Kenora.region author "A name"
```

Landfall writes the region file, and the game adds the level to it. A region that comes straight from `landfall build` can be put into the folder as well: the game then makes up a level each time one starts there. `bin/new_location.txt` is the pattern for new levels.

Tiles from before there were region files become one with `landfall convert`, see [Landfall](https://github.com/JonKirkpatrick/landfall-app). `bin/locations.json` lists the locations that come with the game. Theirs have a level of their own, such as `bin/open_world.txt`, which names the region under `Terrain`.

`src/environment/Locations.cpp` keeps the list and finds a place to start: gentle, dry ground off the roads and by the water, near the middle of the region. Every location has the plants and animals of Newfoundland for now, and no props.

### Landmarks

**Landmarks** in the menu shows a region on a map, with the well-known buildings, bridges and monuments that OpenStreetMap has there. Drag the map to move it and use the wheel to come closer. Click a landmark, on the map or in the list, to read about it. On a controller the left stick moves the map, the triggers zoom, the cross steps through the list, and B goes back.

Green ones have a model, red ones don't yet, and grey ones can't be made yet: bridges, very large buildings, and those of which the map has no outline.

**Make it**, or X on a controller, has your own Claude Code model the chosen one. Our program looks for photos in Wikimedia Commons, which learns which landmark it is, and shows them to the agent. The agent has no tools and can't go online: it answers with a recipe, and the game checks and builds that. It takes about five minutes, uses your Claude plan, and goes on while you play, until you leave the game. Besides Claude Code it needs Blender, Python 3 and Pillow, and says so if one is missing. It stands in the world the next time you start or resume a game there.

Those that are made are in `bin/landmarks`, which Git ignores, each in a folder named after its id in OpenStreetMap, such as `way-39248805`. An id stays the same when a region is made again, so its landmarks come back with it. **Put it away** takes one out of the world, and **Bring it back** returns it. **Make it again** keeps the one before. `photos.json` in each folder names the photographers. `bin/landmark_maker.json` has the settings: which agent and model, and how many rounds and minutes it may take. `photos_in` is for the tests.

**Make many**, Tab, or Y on a controller, turns the panel to a page for working through a whole region. **Look for photos** finds photos of every landmark that can be made and has the agent check them, which uses little of your plan. Then each one says what its photos show. Those with good photos, or with one good view, are ticked and turn purple on the map. Untick what you don't want: with the mouse, or with A on a controller. Point at the photos to see them larger. Choose how many to make, and the page says how long that takes and what it uses before anything starts. They are made one at a time, the most important first, while you play. If your plan's allowance runs out, it waits and goes on by itself. If you stop it or leave the game, what is made stays, and the next time it goes on from there. X does what the button does.

`tools/landmarks/batch.py` does the work, and can be used without the game, see [tools/README.md](tools/README.md#all-landmarks-of-a-region-batchpy).

`bin/landmarks.json` lists those that come with the game: the id, and the name of the model. The tools behind it are described in [tools/README.md](tools/README.md).

#### The catalogue

**Catalogue** in the menu shows the landmarks that players have shared. Search by name, place or style, pick a kind, or tick **Only in my locations**. Click one to read about it, and once more to see its model: drag to turn it, and use the wheel to come closer. **Get it** puts it among your landmarks, and it stands in every region that has that building the next time you start or resume a game there. On a controller the cross moves through the list, A shows the model, X gets it, the right stick turns it, and B goes back.

The map under **Landmarks** knows the catalogue too. What is shared is blue there, and **Get it** or X takes it without your agent. The page for making many leaves those out, and gets them all with one button. A landmark that your agent has made is not lost when you get one from the catalogue: **The one before** or **Bring it back** returns it.

To share one that your agent has made, select it under **Landmarks** and press **Share it with everyone**. Say what it is, pick its kinds, and agree to the licence, CC BY-SA 4.0. Your browser then opens a page of GitHub with everything filled in, and you press **Create** there. You need an account on GitHub, but the game never asks for it. About one in eight is too large for a link: the game copies it, and you paste it into that page. GitHub then builds and checks it, and answers on the same page. Once it is approved, everyone can get it. Only the recipe, the place and the credits of the photos are sent, and no addresses of photographers.

The game looks for the newest catalogue when you open either of these, and keeps it in `bin/catalogue`, which Git ignores and which can be deleted at any time. So it also works without the internet, with what was there before. Each file is compared with what the catalogue says of it. `bin/catalogue.json` says where it comes from: `share` is the page for proposing one, and `download` is the newest release of [initial-conditions-assets](https://github.com/JonKirkpatrick/initial-conditions-assets), which describes how to propose a landmark. `folder` is a copy of that repository on this computer, for those who work on it. If it is there, it is used instead. Run `python3 tools/assets.py index` in it after a change.

Landfall lists the landmarks since version 0.3.0. A region from before that has none until it is made again: delete it under New Game, then add it once more. What has been changed in its level is lost then, unless you take the level out first and put it back, see [Locations](#locations).

### Roads

Roads are meant to look like toys: thick, smooth ribbons with round edges, that run into each other without a kink. They are simpler than the real ones, and all follow the same rules. The region lists them: whether each is paved, and points as x, height, z, half the width, and how much it rises per metre to its right. Those that end in the same place meet there.

- `src/environment/RoadRibbon.cpp` gives them their shape, without any model, and says how high their top and their underside are at a place.
- `src/scenes/Ribbons.cpp` builds them in chunks of 512 m, once the land there has loaded, and holds their colours.
- A bridge is a road like any other. Wherever the ground falls away below a road, it gets a belly, legs and railings by itself.
- Where roads meet, the junction is a surface of its own, which blends the heights of all of them.

Never change one place by hand. The rules that decide which roads there are, how wide they are and where they run are in Landfall, in `network.py`, `ribbons.py` and `roads.py` under `src/landfall/terrain`. Change a rule, and build the region again. For St. John's, copy the new `StJohns.region` into `bin/`.

## Adding a prop

Props are modelled in Blender, with sources in `art/props/`, and exported as `.glb` files to `bin/models/`. The trees, plants, boulders, the campfire and the buildings of St. John's are made by scripts, described in [tools/README.md](tools/README.md): change those instead of the Blender files.

1. Model in metres, with the origin at ground level and the front facing +Y.
2. Colour faces with ordinary materials. Base Color, Roughness and Metallic are read; textures are not. Materials with the same name are shared between props, so keep their settings the same. All models together can have 512 materials; one that finds no room is left out, and the test `PropsAreThere` tells.
3. To make it solid, add a simple mesh such as a cylinder or box and name it `col_` something, like `col_trunk`. The game keeps the player outside its outline seen from above, over the height it covers, and never draws it. Use several for an L-shaped prop. A prop without one can be walked through.
   To make something that can be stood on, like the boulders in `art/props/rocks.blend`, name the simple mesh `hull_` something instead. It then keeps its true shape, slopes included, but must have no hollows: use several, or Mesh > Convex Hull.
4. Put the prop, with its `col_` or `hull_` shapes, in its own collection and add a glTF exporter to it (Collection properties > Exporters), with +Y Up and Apply Modifiers on and Compression off.
5. Add a line to `bin/assets.txt`: `Model <Name> models/<file>.glb`.
6. Place copies of it in `bin/props.json`, under the name used in `assets.txt`:

```json
{
    "BalsamFir": [
        { "x": 10415.0, "z": 9692.6, "yaw": 90, "scale": 1.2 }
    ]
}
```

`x` and `z` are world metres, and the height comes from the terrain. `yaw` (degrees, counter-clockwise from above, 0 facing north) and `scale` are optional. To find a position in game, press F12, then F, and point at the ground: the Debug tab shows it as "World pos". Starting a New Game rereads the file. "Draw Debug" in the same tab outlines the collision shapes.

## Campfires and fireflies

Every `Campfire` in `bin/props.json` burns. It lights the land, props, plants, characters and animals around it, crackles, and keeps everyone out. One burns 13 m north-west of the start. A larger `scale` gives a larger fire that reaches further.

`bin/campfire.json` says what they are like, in metres and seconds:

| Setting | Meaning |
| --- | --- |
| `light` | Its `colour` and `brightness`, how far it gets (`reach`), where half of it is left (`core`), its `height` above the ground, and the share of it that comes and goes (`flicker`) |
| `flames` | How many tongues (`count`), how high and wide they are, how far from the middle they start (`spread`), how long each lasts, and how far it `leans` for every metre per second of wind |
| `embers` | How many fly up, their `size`, how fast they `rise` and how long they last |
| `crackle` | How loud it is close by, 0 to 1 |

Fireflies come out around the player as the sun sets, and hide by day and in strong wind. They blink one by one, keep off the ground, and have no home on roads or water. They shine, but light nothing. `bin/fireflies.json` holds their settings:

| Setting | Meaning |
| --- | --- |
| `most`, `range` | How many there are around the player where every place suits them, and how far away the last ones are |
| `places` | The share of them that lives on each kind of cover, from 0 to 1, by the names in `cover.json`. None live on cover that is left out |
| `size`, `colour`, `brightness` | Of the glow around one |
| `flash`, `pause` | How long a blink lasts, and the shortest and longest time between two |
| `height`, `drifts` | Lowest and highest above the ground, and how far they get from their place |
| `wind` | The metres per second at which the first ones hide, and the last |

The rules are in `src/environment/Campfire.cpp` and `Fireflies.cpp`. `lighting.frag` takes up to eight fires, the nearest to the camera. By day their light is weaker, since the eye is used to more. In the light of the nearest one, characters, animals and vehicles throw soft, round shadows. Props and plants throw none, and the water does not mirror a fire.

`make play NAME=firelight` takes pictures of both by day, at dusk and at night, and measures what they cost.

## Placing vehicles

The trees are `BalsamFir`, `PineTree`, `HorseChestnut`, `OakTree`, `MapleTree`, `MountainAsh` and `BirchTree`, and `OldPine`, `OldHorseChestnut`, `OldOak` and `OldMaple`, which are fully grown and up to 22 m high. They are in `art/props/trees.blend`, each in a collection of its own. They are made of three objects, such as `OakTreeWood`, `OakTreeLeaves` and `OakTreeFruit`, and each kind has leaf colours of its own, such as `OakDark`, `OakMid` and `OakLight`, so that seasons can change them later. Only the trunks are solid.

The smaller plants are `BlueberryBush`, `PartridgeberryPatch`, `HollyBush`, `LongGrass`, `Bulrushes` and `PitcherPlant`, in `art/props/plants.blend`. Everything goes straight through them. Their objects are split likewise, into stems, leaves and fruit, except for those that do not have all three.

`bin/plants.json`, named by the `Plants` line of a level, says which of them bend in the wind, by the name of their model:

```json
"Bulrushes": { "bends": 0.028 }
```

`bends` is how far a plant leans, in radians for every metre of its height and every metre per second of wind. Gusts travel over the land with the wind of the weather, and plants without it stand still.

#### Letting the land plant itself

A level with a `PlantSeed` line grows plants by itself, over the whole map. The same number always grows the same plants, and another number grows others. What grows where is also in `bin/plants.json`:

```json
"MapleTree": {
    "grows": { "size": "tree", "perHectare": 30, "height": [5, 140], "slope": [0, 18],
               "woods": [0.4, 0.95], "patches": 190, "scale": [0.8, 1.1] }
}
```

| Setting | Meaning |
| --- | --- |
| `size` | `tree` is seen up to 3 km away, and its trunk is solid. `rock` is too, and everything else grows around it. `plant` only grows within 140 m of the camera. |
| `perHectare` | How many grow on 100 by 100 metres where everything suits them. At most about 240 trees and 2,500 plants of all kinds fit. |
| `height` | Lowest and highest place, in metres above the sea. |
| `slope` | Flattest and steepest ground, in degrees. |
| `woods` | 0 is open land and 1 is deep in the woods. Where the map knows what covers the land, `bin/cover.json` narrows it down. |
| `patches` | Metres across the patches it grows in. Without it, it is spread evenly. |
| `with` | Another kind that it shares its patches with, such as the young trees of the same kind. |
| `room` | Metres to the next tree that wants room, at most 12. For large trees. |
| `nearWater` | Metres it grows at most from the sea, a lake or a river. |
| `inHollows` | `true` if it only grows where the land around is higher. |
| `scale` | Smallest and largest size. More are small than large. |

The boulders that the ice left behind, `ErraticRound`, `ErraticSlab`, `ErraticBlock`, `ErraticTall` and `ErraticSplit`, are scattered in the same way. A character can jump onto those up to about 1.5 m high, and stand on any of them.

Nothing grows by itself on top of props, fences and bridges, or on roads and under their bridges, and trees leave the starting place free.

From a distance the game draws simpler versions of a model, if it has them: objects whose names start with `mid_` from 45 m, `far_` from 170 m, and `tiny_` from 750 m, and later for trees that are higher than 5.5 m. For smaller plants, `far_` starts at 28 m. They stand in the same place as the full model, and are hidden in Blender. Props that you place yourself are always drawn in full.

A `Walker` line in a level file, such as `Walker 7 -4 150` in `bin/open_world.txt`, stands a walker 7 m east and 4 m north of the start (the second number counts south), turned 150 degrees counter-clockwise from north. If there is no clear, level and dry ground, it goes to the nearest place that has it. A level can have several. A `Buggy` line does the same for a dune buggy, a `Biplane` line for an aeroplane, which needs some 40 m of open ground ahead of it to take off, and a `Watercraft` line for a boat, which goes to the nearest place where the water is 0.6 to 1.1 m deep. The sea has to be about 4 m deep further out to dive properly.

The game moves the parts of `art/vehicles/walker.blend`, `buggy.blend`, `watercraft.blend` and `biplane.blend` by name, so keep the names and origins of its objects: each part turns about its origin. Objects whose names start with `Glass` are drawn see-through.

## Building fences

Fences are listed in `bin/fences.json`. Give the points where a fence starts, turns and ends, and where its gates go; the game fills in the posts, corners and ends, and slants the pieces to follow the ground.

```json
"fences": [
    {
        "style": "Rural",
        "closed": true,
        "points": [[10346, 9688], [10386, 9684], [10392, 9702], [10384, 9721], [10346, 9721]],
        "gates": [{ "x": 10362, "z": 9721, "open": 80 }]
    }
]
```

- `points` are world X and Z in metres, the same as in `props.json`. The front of the fence is on the left when following them, so list them clockwise as seen from above to have the front face outwards.
- `closed` joins the last point to the first. Leave it out for a fence with two ends.
- `gates` go to the nearest place on the fence. `open` is in degrees and swings the gate towards the back; leave it out for a shut gate. The player can open and close it with E. An open gate tilts up if the ground rises under it. The gateway stays level, so put gates where the ground is fairly flat.
- `styles`, in the same file, names the models each kind of fence is made of and gives their sizes in metres. Straight pieces are stretched a little so that they fit exactly.

A level names its fence file with a `Fences` line, as in `bin/open_world.txt`.

## Building bridges

These are bridges modelled on the Eric Harvie Bridge in Calgary, to put wherever you like. They are listed in `bin/bridges.json`, which has none at the moment. Give the points on both banks where the bridge starts and ends; the game fills in the deck, railings, towers and cables, and puts the ends level with the ground there.

```json
"bridges": [
    { "from": [11562, 8684.5], "to": [11486, 8640.5], "rise": 3.2 }
]
```

- `from` and `to` are world X and Z in metres, at least 40 m apart. The way onto the land takes another 3 m past either end, so leave some fairly level ground there.
- `rise` is how far the middle is above the ends, in metres, up to a 16th of the length. Leave it out for 3 m. The deck is 1 m thick, and a boat needs some 3 m between it and the water.

Everything can cross on top and pass underneath, except that the biplane is wider than the deck. The cables are only for show: nothing bumps into them.

A level names its bridge file with a `Bridges` line. The pieces are in `art/props/bridge.blend`, and all run along X. The deck and its railings start at their origin and are 4 m long; the other pieces have it in the middle of the deck, or where the deck ends.

### The bridges of the roads

Those need no file of their own: they are part of [the roads](#roads).

## Animals

`Animals Deer 8` in a level puts eight deer around the start, in groups. They stand, graze and wander, watch whoever comes near, and run from anyone too close. There are hares, deer, bison, bears, wolves, moose, caribou, foxes, sandhill cranes, bald eagles and Atlantic puffins. Pumas, bobcats, coyotes, skunks, porcupines, elk, crows, Canada geese and ruffed grouse are ready too, but no level has them yet: they are for places beyond Newfoundland. The birds fly away instead, and land somewhere safe; eagles also circle overhead now and then. The F12 window can drop more ahead of you, in the Animals tab.

`bin/animals.json` says what each kind is like, in metres and seconds:

| Setting | Meaning |
| --- | --- |
| `eye` | Radius, how far each eye faces `outward` in radians, and the colour of the `lids`. The iris comes from `species.json` |
| `habits` | The distance at which it `notices` someone, runs (`scares`) and stops running (`safe`); how far it `roams`, and goes at a time (`nearest`, `furthest`); how often it `grazes`, 0 to 1. Those with a `highest` live no higher above the sea than that |
| `legs` | Speeds, and the time of a whole stride, walking and running; how it turns and `gains` speed; how much it `bounds`; and how far neck and head go down to graze. For a bird also how `upright` it stands, how it `bows` to reach the ground, and whether its head `bobs` or its body `waddles` |
| `flight` | Only for birds: `speed`, how fast it `climbs` and how high it `cruises`; the time and strength of a wing beat, and how often it `glides`; the seconds it `stays` on the ground and `soars` in `circles`; whether it `tucks` in its feet; and how its closed wings sit |
| `group`, `from`, `to` | How many keep together, and how far from the start they live |

What an animal wants is in `src/environment/Animal.cpp`. `Hare.cpp` hops, and `Quadruped.cpp` walks and gallops, and `Bird.cpp` walks and flies; all plant their feet in the world and bend the legs to suit. The models are made of parts that each turn about their own origin, with empties for the right `eye`, `toe` and `paw`. They come from `animals.py`, `quadrupeds.py` and `birds.py` in `tools/blender`. The parts whose names start with `mid_` are for the distance. Unlike for other models, each stands for the one part it is named after. `ModelHerd` draws all copies of a part at once, and `animalEye.frag` draws the eyes.

To add another four-legged animal or bird, model it in `quadrupeds.py` or `birds.py`, name the model in `bin/assets.txt`, and add it to `species.json` and `animals.json`.

## Making critters

**Make a Critter** in the menu leads to a meadow by a lake. Press Enter, describe a four-legged animal in your own words, and it walks up to you a minute or two later. Say what should be different ("longer legs"), undo that, or keep it. The ones you keep are in `bin/critters`, and are there again the next time.

This needs four things on your computer, and the panel says which are missing:

- [Claude Code](https://claude.com/claude-code), signed in to your own account. Each critter counts towards its usage. The game never sees your password or key.
- [Blender](https://www.blender.org). It works unseen, on the processor, so that the graphics card is left to the game.
- Python 3 with Pillow.
- A C++ compiler and `make`, which you have if you built the game. They make the program that checks how a critter walks.

How it works: `CritterStudio` starts `tools/critters/maker.py` in the background and reads its progress. The maker gives your words to the agent, along with a guide to the style of the game and two examples. The agent has no tools: it can't read files or run anything, only answer with a recipe, which is numbers and names. `critter.py` checks it, has Blender build it, and lets it walk, climb and flee by the same rules as the animals of the game. What is wrong goes back to the agent, and so do pictures, until it is right.

`bin/critter_maker.json` sets the `command` for the agent if it isn't found by itself, its `model` (empty for your usual one), how many `rounds` it gets, how many of those only to `polish` what works already, and after how many `minutes` it stops. The line `Critters ./critter_maker.json` in a level lets players make critters there. `Facing 203` turns the start, in degrees clockwise from north.

## Characters

Yarō, Tomosuke and Ojō are models with arms and legs. `bin/characters.json` lists them, in the order in which one switches between them:

| Setting | Meaning |
| --- | --- |
| `name`, `title`, `nickname` | The name for levels and code, and the names the game shows |
| `radius` | Of the ball that carries it, in metres |
| `model` | Its name in `bin/assets.txt` |
| `eye` | `radius` in metres, how far each looks `outward` in radians, the colour of the `lids`, and how it `shine`s when a light falls on it in the dark |
| `moves` | `speed` of its run, its `grip` when it starts and turns, its `slowing` after a roll, the speed of its `jump`, and how it rolls: `rollStart` is the least it sets off with, `rollSpeed` and `rollPush` are for level ground, `rollSteer` is how well it steers, and `rollDownhill` how much a hill pulls on top of its weight. One with a springy cap has these instead: `flipKick` gets it over onto the cap, `springKick` and `springMost` are the least and the most speed it springs up with, `springGain` is how much faster that is than it came down, and `springTime` how long the cap is pressed together. One with wings has `leapKick`, the speed it leaves the ground with to glide, `glideFall`, the speed it comes down at, `glideSpeed` over the ground, and `glideGrip`, how quickly it changes that |
| `body` | How it takes its steps: the length of a `stride`, how much that grows with speed, from which speed it `runs`, how far it leans, and how high it sits. `capHeight` and `capPressed` are the height of a cap, and the share of it that is left when it lands on that |

To the physics in `src/environment/BallPhysics.cpp` a character is a ball. `CharacterControl` moves the ball, and `src/environment/Figure.cpp` poses the body to suit: it runs, jumps, rolls, bounces, glides, swims or sits, and its feet stay where they are put. F12 has sliders for how the played one moves.

The model comes from `tools/blender/characters.py`. Each part turns about its own origin, as those of the animals do, and has a simpler `mid_` version for the distance. In a vehicle the hands hold what `grip` in its `Vehicle::Build` says.

## Eyes

Animals and characters blink, and their pupils widen as it gets dark. `EyeBehaviour` can also point their eyes at a place in the world and give them a mood: calm, scared, surprised, angry, sad, happy, suspicious or sleepy. An animal is scared when it flees, surprised when it notices someone, and sleepy at night. A character looks where it goes, and is scared when it falls a long way.

To change how a mood of the characters looks, press F12 and open the Eyes tab. Its sliders count for as long as the game runs; the lasting values, for animals too, are at the top of the `EyeBehaviour` constructor in `src/environment/EyeBehaviour.cpp`.

## Documentation

The docs are a Docusaurus site in `website/`, with API pages generated by Doxygen and a set of design notes. To build it locally:

```sh
doxygen Doxyfile
cd website && npm ci && npm run build
```

The site is deployed to GitHub Pages by `.github/workflows/deploy-docs.yml` on pushes to `main`.

## Credits

- [Dear ImGui](https://github.com/ocornut/imgui) (in `src/thirdparty/imgui`)
- Elevation data: produced using Copernicus WorldDEM-30 © DLR e.V. 2010-2014 and © Airbus Defence and Space GmbH 2014-2018 provided under COPERNICUS by the European Union and ESA; all rights reserved. The organisations in charge of the Copernicus programme by law or by delegation do not incur any liability for any use of the Copernicus WorldDEM-30.
- Lakes, rivers, roads and buildings: © [OpenStreetMap](https://www.openstreetmap.org/copyright) contributors. What the regions hold from it is available under the [Open Database License](https://opendatacommons.org/licenses/odbl/1-0/), and Landfall is how it was made
- The map of the world under Add a Location, `bin/world.json`: [Natural Earth](https://www.naturalearthdata.com), in the public domain
- Depth of the sea: NOAA National Centers for Environmental Information, whose mosaic includes the [GEBCO](https://www.gebco.net) grid

## License

No license has been chosen yet, so all rights are reserved by default. The map data in `bin/StJohns.region` stays under the terms of its sources, named above.
