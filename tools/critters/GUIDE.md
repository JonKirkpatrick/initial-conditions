# How to make a critter

You describe a four-legged animal in a recipe: one JSON file with shapes, joints, colours, and how it moves and behaves. The game builds the model and animates it. You need no 3D program, and a recipe holds no code.

1. Read this guide and both examples: `examples/fox.json` (paws) and `examples/deer.json` (hooves, antlers).
2. Write your recipe. Starting from the nearer example, with every number adapted to your animal, works better than starting from nothing.
3. Check it: `python3 tools/critters/critter.py your.json`. It lists every problem it finds, with measurements.
4. **Look at the pictures** it makes. Passing the checks only means that the animal works. Whether it is recognisable and charming is up to you.
5. Improve and repeat until all checks pass and you are happy with the pictures.

## Style

- Someone should know the animal at a glance, from its outline alone. Find the two or three features that make it what it is, and exaggerate them a little: a hump, a mask, a huge tail, a drooping nose.
- Low-poly and faceted, like folded paper. Large simple shapes, few of them. No tiny details.
- Real proportions of the body, but rather large eyes, 0.3 to 0.6 of the width of the head from side to side (twice `radius`). Set them about half into the skull, or they bulge and stare. They give the animals their charm.
- A mood comes from the face: slanted or uneven brows as small lofts just above the eyes, a mouth as a thin tube. These need not be mirrored.
- Colours of nature, a bit warmer and clearer than real. Three tones for the coat, and one pale or dark accent for markings.
- Sizes: the characters are about 1 m tall and the world suits them. The fox is 0.9 m tall, the deer 1.7 m without its antlers, a bear 1.4 m, a skunk 0.65 m. At least 0.25 m, at most 3.2 m.

## Space

Metres. `x` is to the animal's right, `y` is **forward**, `z` is up, and the ground is at `z = 0`. The animal stands with the middle of its body near `x = 0, y = 0`, its head at positive `y` and its tail at negative `y`. Every position is in this one space, for a standing animal; nothing is relative to a joint.

Ears, legs and the eye are given for the **right side** (`x > 0`) and mirrored by the builder.

## The recipe

| Key | What it holds |
|---|---|
| `name` | One word of letters with a capital first, such as `MountainGoat` |
| `colours` | 2 to 12 names, each with a colour: `"dark": "#6d4c32"`. Everything else refers to these names |
| `joints` | `Rump`, `Chest`, `Neck`, `Head`, `Tail`: the points that these parts turn about, with `x = 0` |
| `body` | For each of those five parts, a list of shapes |
| `ears` | `joint`, and either `leaf` or `shapes` |
| `eye` | `at` (its middle), `radius`, `iris` (a colour as `"#c68642"`), `lid` (the name of a colour, that of the face), `outward` (0.2 to 1.2: how far it looks to the side; 0.5 for hunters, 0.7 for grazers) |
| `legs` | `hind`, `front`, `feet` |
| `moves` | `walkSpeed` and `runSpeed` in metres per second. The rest can be left out |
| `habits` | Distances in metres, see below |
| `note` | A remark, if you like. Shapes can have one too |

### Joints and body

The body is two halves that bend a little against each other when it gallops, so make them overlap a lot:

- `Rump`: the hindquarters. Its joint is in the middle of the body, a bit behind `Chest`'s.
- `Chest`: the chest **and the belly**. Use a ball for the chest and another for the belly that reaches well into the rump.
- `Neck`: its joint is inside the front of the chest. The neck turns down about it to graze, so begin the shape inside the chest and level with the joint: whatever is behind the joint swings up when it grazes. The neck and head together must be nearly as long as the neck joint is high.
- `Head`: its joint is at the top of the neck, inside the back of the skull. Skull, muzzle, nose, horns, tusks, whiskers.
- `Tail`: its joint is where the tail leaves the rump.

Every part must overlap the one it hangs on, and every shape must overlap another of its part.

### Shapes

```json
{ "ball": [x,y,z], "size": [half width, half length, half height], "colour": ... }
{ "loft": [ [x,y,z, half width, half height], ... ], "colour": ... }
{ "tube": [ [x,y,z, radius], ... ], "colour": "name" }
{ "spikes": [x,y,z], "size": [as the ball they stand on], "count": 60, "length": 0.12, "colour": ["root", "tip"] }
```

- **ball**: an uneven ball, for bodies, skulls, humps, cheeks, noses. May have `tilt` (degrees, nose up), `taper` (0 to 0.8, narrower towards the front), `rough` (0 to 0.25, usually 0.04) and `detail` (`low` 80 triangles, `normal` 320, `high` 1280). Use `low` for anything small.
- **loft**: a skin over 2 to 12 rings, for necks, muzzles, tails, trunks, beards. The rings stand across the way it goes: half width is always to the side for one that goes forward, down or up (half height is then its thickness from front to back if it goes up or down). For one that goes sideways, such as an ear or an eyebrow, half width is its thickness from front to back. Finish with a small ring to close it to a point. `sides` is 3 to 12, usually 6 to 8.
- **tube**: round, in one colour, for horns, antlers, tusks and thin tails. `sides` is 3 to 12, usually 4 or 5.
- **spikes**: quills or bristles pointing out and back, on a ball that you also have to add. May have `thick` (radius, 0.0075), `lowest` (-1 to 0.9: how far down the ball, -0.15), `back` (0 straight out to 1 flat back). 20 to 100 of them. For a mane, use a narrow, tall ball along the spine, `thick` 0.017 and tips only a little lighter than the roots. **Shaggy hair** looks better as a few large lofts that overlap and end in a point.

Any shape may have `"mirror": true`, which adds its mirror image, for horns, cheeks and the like, and `"near_only": true`, which leaves it out of the simple version for the distance.

### Colour

Either a name, or:

```json
{ "base": { "coat": ["dark", "mid", "light"], "seed": 1, "shift": 0, "patches": 2.6 },
  "rules": [ { "colour": "pale", "where": { "up": [-1, -0.4] } } ] }
```

A coat without rules can also be given on its own: `{ "coat": ["dark", "mid", "light"], "seed": 1 }`. `base` is a name or a `coat`, which is darker along the back and lighter below, in patches. A positive `shift` makes it darker, a negative one lighter. `patches` is higher for smaller patches; try 5 for animals smaller than a fox.

The first of the `rules` that fits a triangle decides its colour. Everything named in `where` has to fit:

- `x` (distance from the middle, never negative), `y`, `z`: where the middle of the triangle is, `[from, to]`
- `up`, `front`, `side`: which way it faces, each `[from, to]` within -1 to 1. `up` of `[-1, -0.4]` is the underside, `side` of `[0.7, 1]` the flanks
- `spots`: `{ "size": 0.07, "over": 0.25, "seed": 0 }`. A higher `over` gives fewer spots
- `stripes`: `{ "along": "y", "every": 0.2, "share": 0.5, "start": 0, "wobble": 0.05 }`. They follow each other along that axis

Each triangle has one colour, and those of a normal ball are about a third of its radius wide. Markings must be larger than that. For a sharp marking, add a shape of its own instead: a thin loft or a flat ball that stands out by 1 to 3 cm, or more on a large animal. One that is nearly flush shows as ragged patches.

**Rings on a tail:** give each ring a short loft of its own, in turn in the two colours. `stripes` cut straight across an axis, so on a tail that slopes or curves they turn into a chequered pattern.

### Ears

`joint` is where the ear meets the skull, inside it by a centimetre. A `leaf` is hollow in front: `length`, `width` (half), `lean` (the direction it points: `[0.3, -0.1, 1]` is up, `[1, -0.1, 0.5]` out to the side), `outside`, `inside`, and perhaps `tip` (colours), `pointed` and `cup` (0 to 1, how hollow, usually 0.28). For other ears give `shapes`, for the right ear only and without `mirror`: a flat ball with a smaller one in front makes a round ear, a flat loft going outwards a large or leaf-like one. An animal without visible ears still needs some: use a cheek horn or a small lump.

### Legs

```json
"hind":  { "hip": [x,y,z], "knee": [x,y,z], "hock": [x,y,z], "toe": [x,y], "muscle": [half width, half length, half height],
           "thick": 0.062, "thin": 0.034, "upper": colour, "middle": colour, "lower": colour }
"front": { "shoulder": ..., "elbow": ..., "wrist": ..., "toe": ..., and the same }
"feet":  { "kind": "paws", "size": 0.03, "colour": colour }
```

- Seen from the side a hind leg is a Z: the knee is ahead of the hip, the hock (the heel, high off the ground) is behind the knee, and the toe is on the ground, a bit ahead of the hock. In a front leg the elbow is a bit behind the shoulder, and the wrist ahead of the elbow.
- **Bend them.** A leg that is nearly straight can't stretch when the animal walks on a slope.
- The toes belong about below the hip and the shoulder.
- `muscle` is the thigh or upper arm, `thick` the radius at the knee, `thin` that at the hock.
- `kind`: `paws` (on its toes: dogs, cats), `hooves`, or `soles` (on its whole foot: bears, badgers, raccoons). For `soles`, the hock and wrist are low, near the back of the foot, and `toe` is at its front end. For a badger-sized animal, `[y, z]`: hip `[-0.19, 0.30]`, knee `[-0.095, 0.185]`, hock `[-0.215, 0.06]`, toe y `-0.125`.
- `size` is half the width of a foot. `length` can be left out (2.7 times `size` for paws, 3.4 times for soles; round feet like an elephant's need about 2.1). `claws` (a colour) and `claw_length` add claws.

### Moves and habits

`walkSpeed` is 0.4 for a skunk, 1.0 for a fox and 1.3 for a moose; `runSpeed` is 1.8, 7 and 8. Short legs can't run fast. You may also set `walkTime` and `runTime` (seconds for all four feet to take a step), `turnSpeed`, `gains` (how quickly it changes speed), `bounds` (0 to 1.6, how much it rocks when it gallops), `neckDown` and `headDown` (radians, when grazing) and `neckUp`. If left out they follow from its size, which is usually best.

`notices` is the distance at which it stops and watches someone, `scares` the one at which it runs, `safe` the one at which it stops running: `scares` < `notices` < `safe`. `roams` is how far it goes from its home, `grazes` (0.02 to 1) how often it puts its head down, and `group` (1 to 8) how many live together. A bold animal has a small `scares`. A slow one needs a small `safe`: it has to get there within 14 seconds.

## What is checked

That every part is there and holds together, that its feet are on the ground and nothing else is in it, that its size and number of triangles are reasonable (700 to 4000, and at most 950 for the simple version), that its eyes can be seen and can see, and that it can graze. Then it walks, climbs a slope, flees, is chased about and is left alone by the sea, with the same rules as in the game: its feet mustn't slip or sink, and its legs mustn't come apart.
