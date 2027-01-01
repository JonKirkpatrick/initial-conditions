# How to make a landmark

You describe a real building in a recipe: one JSON file with simple shapes, what is on their walls, and materials from a fixed library. The game builds the model. A recipe holds no code.

## Style

- Someone who knows the building should recognise it at a glance, from its outline alone. First get the large masses right: how many, how wide, how high compared to one another, which roofs. Then the two or three things that make it special. Then windows and doors.
- Clean, low-poly and a bit like a fine toy, but with real proportions and sizes. Count the windows and columns in the photos, and get those numbers right.
- Model the building itself, without cars, trees, fences, gates that stand apart, and people. Steps to its doors belong to it. So do statues and crosses on it.
- Where no photo shows a side, give it plain windows like those of the sides that can be seen. Don't leave it bare.
- Walls of stone or brick look better with `patches`, a few blocks in neighbouring shades. Smooth walls have none.
- If photos show it at different times, model it as it is in the newest ones.

## Space

Metres. `z` is up and the ground is at `z = 0`. `x` and `y` are those of the footprint that you are given: its middle is at 0, 0, and the walls mostly run along `x` and `y`. So the model already stands and faces right if its shapes fit the footprint. The photos may say where the camera stood, in the same `x` and `y`. Use that to find out which side is which: **a photo taken from x = 60, y = 0 shows the `+x` side**. Seen from outside, on the `+x` side `y` grows to the right, on `-x` to the left, on `+y` `x` grows to the left, and on `-y` to the right.

Work out heights from the photos: compare with known widths of the footprint, with doors (about 2.2 m, those of churches 3 to 5 m) and storeys (3 to 4.5 m). What starts at `z = 0` is carried on into the ground by itself.

## The recipe

`name` (as given), `front` (the side of the main entrance: `+x`, `-x`, `+y` or `-y`), `shapes` (up to 120), perhaps `note`.

Every shape may have a `note` that says what it is, and:

- `"mirror": { "x": 3 }` adds its mirror image on the other side of the line x = 3. `{ "y": ... }` likewise. Good for twin towers and wings.
- `"also": [[dx, dy], ...]` adds copies, moved by so much. Good for buttresses, dormers, chimneys.

Shapes may overlap, and should, rather than just touch. But two faces of different materials must not lie in the same plane: they flicker. Let one stand out by 0.1 m.

### Shapes

| Shape | What else it needs | May have |
|---|---|---|
| `"box": [x0, x1, y0, y1]` | `z: [low, high]`, `wall` | `top`, and everything for walls |
| `"outline": [[x, y], ...]` or `"footprint"` | `z`, `wall`. Upright walls around any outline that doesn't cross itself | `top`, and everything for walls |
| `"profile": [[a, z], ...]` | `along: "x"` or `"y"`, `between: [from, to]`, `wall`. An upright outline, pushed through from one place to another. With `along: "x"`, `a` is x, and it reaches `between` two values of y. For gables, pediments, curved or stepped fronts, buttresses | `top` (for what faces up), `openings` |
| `"roof": kind` | `over: [x0, x1, y0, y1]` (the walls below it), `z` (top of those walls), `height`, `material`. `gable`, `hip` and `barrel` need `ridge: "x"` or `"y"`, the way the ridge runs. `shed` needs `high: "+x"`, the side where it is high. `pyramid` has neither | `overhang` (0.4), `gable` (a wall material, for the triangles of a gable or barrel roof) |
| `"round": [x, y]` | `rings: [[z, radius], ...]` upwards, `wall`. For round towers, domes, cones, lanterns, turrets. Two rings at one height make a ledge, a last radius of 0 a point. A dome of radius 5 from z = 10: `[[10,5],[12,4.6],[13.5,3.5],[14.7,1.8],[15,0]]` | `sides` (16; 8 is an octagon, 4 a square), `turn` (degrees), `top`. Without `turn` a square already has its sides along x and y. The radius reaches to the corners, so a square 8 m wide needs 5.66 |
| `"columns": [[x, y], [x, y]]` | `count`, `radius`, `z`, `wall`. A row from the first place to the second | `sides` (8), `trim` (material of base and capital) |
| `"steps": [x0, x1, y0, y1]` | `z: [low, high]`, `down: "+y"` (the way one goes down), `count`, `wall` | `top` |
| `"beam": [[x, y, z], [x, y, z]]` | `thick`, `wall`. Square, for poles, rails, struts | |
| `"cross": [x, y, z]` | `height`, `facing: "+y"`, `wall`. The place is its foot | |
| `"statue": [x, y, z]` | the same. A standing figure | |

### What is on walls

For `box`, `outline` and, only openings, `profile`:

- `openings`: a list of windows, doors, louvres, clocks, round windows, blind arches.
  - `on`: a side such as `"+x"`, or a list of sides. For an `outline` the number of the side: 0 runs from the first corner to the second.
  - `at`: where their middle is, **from the middle of that wall**, positive towards +x or +y (for an `outline` towards its next corner). A number, a list, or `{ "count": 5, "gap": 4.6 }` for a row around the middle, perhaps with `middle`.
  - `z`: the lower edge, above the ground. A list for several storeys: every `at` gets every `z`.
  - `size`: `[width, height]`. `pane`: its material. `shape`: `flat`, `round` (top), `pointed` (top) or `circle`.
  - Perhaps `frame` (a material), `frame_width` (0.2), `out` (how far the frame stands out, 0.15), `bars: [upright, level]` and their material `bar`, `sill: true`, `clock: true` (for a circle with a pale pane).
  - Openings on one wall must not overlap. Leave room for the frames.
- `bands`: ledges and cornices all around: `{ "z": 8, "height": 0.5, "out": 0.3, "material": ... }`.
- `corners`: dressed stone or pilasters at every corner: `{ "width": 0.9, "material": ..., "out": 0.12 }`.
- `patches`: 1 to 3 materials for single blocks, usually the darker and lighter one of the wall.

## Materials

Only those of the library below, at most 16 in one building, and 8 to 12 are usually enough. There is no way to add one: take the nearest. Colours of photos depend on the light, so choose by what the building is made of, and then by shade.

## What is checked

That every shape touches another or the ground, that the walls cover at least 80% of the real footprint and reach out of it by at most 20% of its size, that openings fit on their walls, can be seen and don't overlap, that nothing flickers, that the height fits if the map knows it, and that there are at most 12,000 triangles. A plain window has about 15, one with a round top about 90. Passing the checks doesn't make it look right: compare the pictures with the photos.
