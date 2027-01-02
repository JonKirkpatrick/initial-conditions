# Roadmap

What comes next, roughly in order. Nothing here is a promise, and nothing on hold should be started without asking.

## Where it stands

The world is there: real land, weather, sky, sea, and plants and boulders that place themselves. One can choose from three characters, walk, swim, and use a walker, a buggy, a watercraft that dives, and a biplane, with keyboard and mouse or a controller, on Linux and macOS.

## Working on several things at once

The camp scene used to hold nearly everything. Now props, light, sky, characters, vehicles and more are classes of their own, listed in [README.md](README.md#the-parts-of-the-camp), so several things can be worked on at once, each on its own branch.

### What suits a cloud machine

Tried in December 2026, on 4 cores without a graphics card. The game builds there in about a minute, and all the tests in `tests/rules` pass. Those in `tests/engine` run with software rendering, and the pictures look right, but at only 1 or 2 frames per second.

- **In the cloud:** rules and simulation, refactoring, reviews and tools. Run all the tests on a computer with a graphics card before merging.
- **Not in the cloud:** shaders, speed, anything that must look smooth, and the whole set of engine tests. Making models with Blender there has not been tried.
- **Tests that fail there only because it is slow:** `ShadowSun`, `WildPlants flying`, and `Diving`, which runs out of time. `Gates`, `TileEdges`, `WildPlants growing` and `SeaSounds` pass. The others have not been tried.

Engine tests need a virtual screen there:

```sh
LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a -s "-screen 0 1920x1080x24" make test ONLY="Gates TileEdges"
```

## The game

These belong together, and are **on hold** until the props are far enough along:

- **Eco-simulation.** The animals live in the background on a hex grid, each species with its own behaviour, and the animals one meets act out what it decides. Grazers live off the land: grass, nuts and berries.
- **Seasons.** Leaves turn and fall, and berries come and go. `trees.py -- seasons` in `tools/blender` draws a first idea.
- **Droppings.** The player collects what animals leave behind, as money and as ammunition. Each species' has properties of its own.
- **An enemy, perhaps.** There is none for now, so the walker's guns have nothing to do yet.
- **Friends.** The characters that were not chosen appear in the world.

A trial of the first one, without graphics, is in `tools/ecosim`, also set aside. [Its notebook](tools/ecosim/EXPERIMENTS.md#where-this-stands) says what works, what has been tried and what to ask next.

## World and props

- More props: the current focus.
- Plants, animals and landmarks of their own for other locations. All of them have Newfoundland's for now.
- Everything in the game from the assets repository, one way: whole regions and levels, which can then be updated at any time. It waits for the game loop, which decides what a level holds. To settle then: what an update does to a saved game, and which version of the game it needs.
- More in the assets repository: buildings without a place of their own that can be put anywhere, then plants and animals by species, and which of them live in a region.
- Critters made by an agent: birds and other animals without four legs, props and plants made the same way, bringing kept ones into the main world, and agents other than Claude Code.
- Campfires that the player can light and put out, with shadows of props and plants, and mirrored in the water. One that always burns is by the start.
- Trees and props that fade when they come between the camera and the character.
- A sign with the name of the Eric Harvie Bridge, and proper ends for it. It stands nowhere at the moment.
- What covers the land south of St. John's, where OpenStreetMap has next to nothing.
- Cirrus clouds.

## Vehicles

They stay as they are until the game gives them a purpose. Ideas for then:

- Biplane: working dials, nose guns, engine sounds.
- Watercraft: an air gauge, and a limit to how long one can dive.
- Walker: better footsteps, and its own use of the controller's sticks.
- Buggy: refinements after more driving.
- Controls of its own for each vehicle, and rumble.

## Small things

- A hint to press E at gates and vehicles, and sounds for gates.
- Another look at how contact shadows treat distant hills.
- The land could be drawn after the sea is known to hide it, to save time.

## Known problems

- The player can sometimes get through a fence.
- Not checked yet on macOS: the self-planting land, the wind in the plants, and the boulders.
- Not tried yet: landing the biplane on a boulder.
