# Roadmap

What comes next, roughly in order. Nothing here is a promise, and nothing on hold should be started without asking.

## Where it stands

The world is there: real land, weather, sky, sea, and plants and boulders that place themselves. One can choose from three characters, walk, swim, and use a walker, a buggy, a watercraft that dives, and a biplane, with keyboard and mouse or a controller, on Linux and macOS.

## Next: make room to work

1. **Try a cloud machine.** Build the game there, run the tests in `tests/rules`, then see whether those in `tests/engine` run with software rendering. SFML 3 has to be built first.
2. **Split up `src/scenes/Scene_IC_Camp.cpp`.** More than 5,000 lines hold vehicles, characters, drawing, the sky and more. Move them to classes of their own without changing what the game does. Nothing else should be in progress meanwhile.

After that, several things can be worked on at once, each on its own branch.

## The game

These belong together, and are **on hold** until the props are far enough along:

- **Eco-simulation.** The animals live in the background on a hex grid, each species with its own behaviour, and the animals one meets act out what it decides. Grazers live off the land: grass, nuts and berries.
- **Seasons.** Leaves turn and fall, and berries come and go. `trees.py -- seasons` in `tools/blender` draws a first idea.
- **Droppings.** The player collects what animals leave behind, as money and as ammunition. Each species' has properties of its own.
- **The wasps.** They spread a disease among the animals, and the walker's guns are for them.
- **Friends.** The characters that were not chosen appear in the world.

## World and props

- More props: the current focus.
- Campfires, which need a list of lights in the deferred shader.
- Trees and props that fade when they come between the camera and the character.
- A sign with the bridge's name, and proper ends for the bridges.
- Roads, kept clear of trees.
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
