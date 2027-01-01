# The region file

A `.region` file holds one place to play in: its land, roads and level, and what there is to know about it. It is one file, so it can be passed on as it is. The game reads single tiles out of it while it is played, and never unpacks it to the disk.

[Landfall](https://github.com/JonKirkpatrick/landfall-app) makes these files, in `src/landfall/terrain/regionfile.py` and `tileset.py`. The game reads them in `src/environment/RegionFile.cpp`, `TerrainManifest.cpp`, `RegionInfo.cpp` and `Landmarks.cpp`, and adds the level. `tools/region.py` reads and changes them with nothing but Python, and is the shortest thing to read next to this page.

All numbers are little-endian. Checksums are CRC-32 as in zlib.

## The beginning: 80 bytes

| At | Bytes | What |
|---|---|---|
| 0 | 8 | Signature: `89 52 47 4E 0D 0A 1A 0A`, which is `\x89RGN\r\n\x1a\n` |
| 8 | 4 | Version: 1 |
| 12 | 4 | 0 |
| 16 | 32 | First pointer to the list of parts |
| 48 | 32 | Second pointer |

Each pointer:

| At | Bytes | What |
|---|---|---|
| 0 | 8 | Edition. 0 if this pointer is not in use |
| 8 | 8 | Where the list begins in the file |
| 16 | 4 | Number of its lines, 65536 at most |
| 20 | 4 | Checksum of the list |
| 24 | 4 | 0 |
| 28 | 4 | Checksum of the 28 bytes before |

The pointer with the higher edition counts. If it or its list is damaged, the other one does.

## The list of parts

One line of 40 bytes for each part, sorted by kind, row and column:

| At | Bytes | What |
|---|---|---|
| 0 | 4 | Kind: four letters |
| 4 | 4 | Row of the tile, signed. 0 if it belongs to none |
| 8 | 4 | Column, likewise |
| 12 | 4 | Packing |
| 16 | 8 | Where it begins in the file |
| 24 | 4 | Bytes in the file |
| 28 | 4 | Bytes when unpacked, 256 MB at most |
| 32 | 4 | Checksum of the bytes in the file |
| 36 | 4 | 0 |

| Packing | How |
|---|---|
| 0 | Not at all |
| 1 | A zlib stream |
| 2 | For numbers of four bytes. Each is taken as a whole number without sign, and replaced by its difference to the one before, modulo 2³². The first one's is to 0. Then come the lowest bytes of all of them, then the second, third and highest ones, and all that as a zlib stream |

Nothing is lost by any of them. The second makes heights about half as large as zlib alone.

## The parts

| Kind | What | Packing used |
|---|---|---|
| `INFO` | What it is, as JSON. See below | 1 |
| `LEVL` | The level, like `bin/open_world.txt` but without `Terrain`. Landfall leaves it out, and the game makes one up if it is missing | 1 |
| `RIBN` | The roads: `{"ribbons": [...]}`, each with `paved` and `points`: x, height, z, half the width, and how much it rises per metre to its right. Left out if there are none | 1 |
| `LMRK` | The landmarks: `{"landmarks": [...]}`, the most important first. See below. Left out if there are none, or Landfall was older than 0.3 | 1 |
| `PICT` | A picture from above, north up: width and height with two bytes each, then red, green and blue of every pixel | 1 |
| `HGHT` | Height of a tile: 257×257 floats, in metres | 2 |
| `ROAD` | How far its roads are: 513×513×2 bytes | 1 |
| `WATR` | Height of its lakes and rivers: 257×257 floats. Left out if it has none | 1 |
| `COVR` | What covers it: 257×257 bytes. Left out if nothing is known | 1 |

Landfall's README says what the values in the tiles mean. Older land has the same bytes in files called `tile_`, `road_`, `water_` and `cover_`. A program should pass over kinds that it doesn't know, and keep them when it changes the file.

`INFO`:

| Name | What |
|---|---|
| `id` | 32 hexadecimal digits at random. Made once, and kept when Landfall builds over an older file of the same region: it tells two regions of the same name apart |
| `title` | What the player reads |
| `author` | Who made it. Empty unless the recipe says so: nobody's name gets in unasked |
| `made` | The day, such as `2027-01-31` |
| `outline` | North, west, south and east, in degrees |
| `credits` | Whose data it is made of. **These have to stay with the region wherever it goes** |
| `land` | `name`, `worldOriginLatLon`, `tileBoundsUpperLeft`, `tileBoundsLowerRight`, `channels`, `madeBy` |

Each landmark in `LMRK`:

| Name | What |
|---|---|
| `id` | What it is in OpenStreetMap, such as `way/39248805`. Stays the same when the region is made again |
| `name`, `english` | Its name there, and the English one if that is another. Only `name` is always there |
| `kind` | `building`, `bridge`, `lighthouse`, `monument`, `castle`, `tower`, `artwork` or `other`. There may be more some day |
| `at` | x and z of its middle, in metres from the first tile, like the roads |
| `latLon` | The same in degrees |
| `turned` | Degrees counterclockwise, from -45 to 45. That is how far its shape has to be turned to lie as it does |
| `outline` | Points around it as x and y, in metres from its middle, counterclockwise. Before it is turned, x is east and y is north, and most of its walls run along them. Yards inside it are not told apart |
| `line` | The same along it, for a bridge that nobody has drawn an outline of. What is only a point on the map has neither |
| `wikidata` | Its page there, such as `Q4867384`. Left out if it has none |
| `tags` | What else OpenStreetMap says that helps to build it, such as `height` and `building:material`, in its words |

## Writing

- **A new file** is written under another name, read again in full, and only then given its own name.
- **A change** puts the new parts at the end, and a new list after them. Once both are safely on the disk, the older of the two pointers is made to point to the new list, with the next edition: the first pointer if the edition is even, otherwise the second. If anything goes wrong before that, the file is as it was. What was replaced still takes its room.

## Files from strangers

Regions are made to be shared, so the game trusts nothing in them.

- Every size and place is checked against the file and against what the part may be at most, before anything is read. Damaged parts are refused.
- Tiles with heights that are no number count as missing. So do roads that leave the world.
- Landmarks that lie outside the region, or whose id is anything but one of OpenStreetMap's, are left out. So are all after the first 2000. Their names and tags are words of strangers: an agent that reads them must have no tools.
- A level may only say where one starts and which animals, vehicles, plants and weather there are, within limits. `safeLevel()` has the list. Files it may name only if they lie right in `bin/`, so a region can't reach anywhere else. `Critters` is left out, because it lets an agent work on this computer.
