"""Models the Confederation Building in St. John's: art/props/confederation_building.blend and bin/models. See tools/README.md.

+Y is the front, with the doors. The origin is on the ground before them, and the floor is F metres higher: the land
rises 8 m along the front, and this way no wing is buried.
"""
import math, os, sys
from mathutils import Vector as V
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.dont_write_bytecode = True
from buildings import Part, Wall, corners, finish, mat, rng, shot, stage

rng.seed(1960)
for name, colour in {
    'ConfedBrick': (.560, .395, .200), 'ConfedBrickDark': (.450, .310, .155), 'ConfedStone': (.560, .535, .480), 'ConfedBase': (.360, .345, .315),
    'ConfedFrame': (.600, .620, .620), 'ConfedPanel': (.020, .105, .190), 'ConfedRoof': (.330, .330, .320), 'ConfedDark': (.040, .042, .045),
    'CopperRoof': (.200, .350, .255), 'CopperDark': (.080, .160, .120)}.items(): mat(name, colour)
mat('ConfedGlass', (.030, .055, .090), .35)

FOOT, F, SILL, STOREY = -9.0, 1.2, 3.4, 3.55 # How deep the walls go, the floor; and from the floor: the first tall window, a storey
walls, windows = Part('ConfedWalls'), Part('ConfedWindows')
Wall.part = walls
solid = []

def body(name, x, y, top, cap=1.0, base=True):
    """A block of brick with a band of stone at the top, `top` metres above the floor"""
    walls.box(x, y, (FOOT, F + top), 'ConfedBrick', 'ConfedRoof')
    walls.box((x[0] - .12, x[1] + .12), (y[0] - .12, y[1] + .12), (F + top - cap, F + top + .15), 'ConfedStone', 'ConfedRoof', bottom=True)
    if base: walls.box((x[0] - .15, x[1] + .15), (y[0] - .15, y[1] + .15), (FOOT, F + .5), 'ConfedBase')
    solid.append((name, corners(x, y, (FOOT, F + top + .15))))
def quad(w, u, z, m, d): windows.face([w.at(a, F + b, d) for a, b in ((u[0], z[0]), (u[1], z[0]), (u[1], z[1]), (u[0], z[1]))], m, w.n)
def strip(w, u, z, storeys, width=2.5, h=STOREY, panes=3):
    """A tall strip of windows, with a blue panel under the window of every storey"""
    a, b = u - width / 2, u + width / 2
    quad(w, (a - .12, b + .12), (z - .12, z + h * storeys + .12), 'ConfedFrame', .06)
    for k in range(storeys):
        q = z + h * k; quad(w, (a, b), (q, q + h * .40), 'ConfedPanel', .10); quad(w, (a, b), (q + h * .44, q + h * .97), 'ConfedGlass', .10)
    for k in range(1, panes): x = a + width * k / panes; quad(w, (x - .05, x + .05), (z, z + h * storeys), 'ConfedFrame', .14)
def small(w, u, z, width=2.5, h=1.1, d=.06): quad(w, (u - width / 2 - .1, u + width / 2 + .1), (z - .1, z + h + .1), 'ConfedFrame', d); quad(w, (u - width / 2, u + width / 2), (z, z + h), 'ConfedGlass', d + .04)

# --- The wings, stepping down away from the tower
STEPS = ((12.0, 51.5, 20.2, 4, 6, 6.15), (51.5, 64.5, 15.7, 3, 2, 6.0), (64.5, 88.8, 12.1, 2, 4, 5.9)) # From, to, height, storeys, strips, their distance
for s in (-1, 1):
    for i, (x0, x1, top, storeys, count, gap) in enumerate(STEPS):
        body('wing', sorted((s * x0, s * x1)), (-22, 0), top)
        for out, at in (((0, 1), 0), ((0, -1), -22)):
            w = Wall((0, at), out); side = s * out[1] * -1 # What is to the right as seen from outside
            mid = (x0 + x1) / 2 + (1.0 if i == 0 else 0)
            for k in range(count):
                u = side * (mid + (k - (count - 1) / 2) * gap)
                strip(w, u, SILL, storeys); small(w, u, 1.2); small(w, u, -2.5, d=.2) # The lowest show where the land falls away
            for k in range(count - 1): # Shallow lines in the brick between them
                u = side * (mid + (k - (count - 2) / 2) * gap); quad(w, (u - .05, u + .05), (.6, top - 1.1), 'ConfedBrickDark', .03)
    end = Wall((s * 88.8, -11), (s, 0))
    for u in (-6, 0, 6): strip(end, u, SILL, 2); small(end, u, 1.2); small(end, u, -2.5, d=.2)

# --- The tower
body('shoulder', (-12.7, 12.7), (-24, 3), 40, 1.2)
for s in (-1, 1):
    body('pier', sorted((s * 8.6, s * 15.2)), (-1, 5.2), 21.2, 1.5)
    w = Wall((s * 12.7, -10.5), (s, 0))
    for k in range(5): u = (k - 2) * 4.6; strip(w, u, 21.4, 5, 1.7 if k in (0, 4) else 2.3)
bow = [(-8.3, 3.6), (-2.75, 5.2), (2.75, 5.2), (8.3, 3.6)] # The front is slightly bent
shape = lambda z0, z1, e=0: [(x * (1 + e / 8), y + (e if y > 0 else -e), z) for x, y in bow + [(-8.3, -25), (8.3, -25)] for z in (z0, z1)]
walls.block(shape(FOOT, F + 49), 'ConfedBrick', 'ConfedRoof'); walls.block(shape(F + 45.2, F + 49.3, .15), 'ConfedStone', 'ConfedRoof', bottom=True); solid.append(('tower', shape(FOOT, F + 49.3)))
def face(w, half):
    strip(w, 0, 5.4, 10, half * 2 - 1.5, 3.55); quad(w, (-half + .75, half - .75), (41.0, 42.7), 'ConfedStone', .10)
    for k in range(3): quad(w, (-1.5 + k, -.6 + k), (41.35, 42.35), 'ConfedBase', .14) # Carvings
    small(w, 0, 43.0, half * 2 - 1.5, 1.8)
    for k in (-1, 0, 1): quad(w, (k * 1.25 - .5, k * 1.25 + .5), (46.6, 47.5), 'ConfedDark', .24)
for a, b in zip(bow, bow[1:]):
    d = V(b) - V(a); w = Wall(((a[0] + b[0]) / 2, (a[1] + b[1]) / 2), (-d.y, d.x)); face(w, d.length / 2)
for k in (-1, 0, 1): # The back, above the rear wing
    w = Wall((k * 5.5, -25), (0, -1)); strip(w, 0, 15.7, 7, 3.6); small(w, 0, 43.0, 4.0, 1.8)
    for j in (-1, 0, 1): quad(w, (j * 1.25 - .5, j * 1.25 + .5), (46.6, 47.5), 'ConfedDark', .24)
for s in (-1, 1):
    w = Wall((s * 8.3, -10.5), (s, 0))
    for k in range(5): small(w, (k - 2) * 4.8, 42.0, 2.0, 1.9); [quad(w, ((k - 2) * 4.8 + j - .4, (k - 2) * 4.8 + j + .4), (46.6, 47.5), 'ConfedDark', .24) for j in (-.6, .6)]

# --- Its copper roof and the lantern
sq = lambda hx, hy, z: [(x, -10 + y, F + z) for x in (-hx, hx) for y in (-hy, hy)]
walls.block(sq(7.4, 9.4, 49.2) + sq(7.4, 9.4, 49.9), 'CopperDark'); walls.block(sq(7.2, 9.2, 49.9) + sq(3.7, 4.4, 53.6), 'CopperRoof', bottom=True); walls.block(sq(3.7, 4.4, 53.6) + sq(1.15, 1.15, 56.8), 'CopperRoof')
solid.append(('roof', sq(7.4, 9.4, 49) + sq(1.15, 1.15, 56.8)))
ring = lambda r, z, n=8: [(r * math.cos(math.tau * (k + .5) / n), -10 + r * math.sin(math.tau * (k + .5) / n), F + z) for k in range(n)]
walls.block(ring(1.35, 56.6) + ring(1.35, 57.0), 'CopperDark', bottom=True); walls.block(ring(.85, 57.0) + ring(.85, 59.2), 'ConfedFrame')
for k in range(8): a = math.tau * (k + .5) / 8; x, y = 1.0 * math.cos(a), -10 + 1.0 * math.sin(a); walls.box((x - .1, x + .1), (y - .1, y + .1), (F + 57, F + 59.2), 'CopperDark')
walls.block(ring(1.25, 59.2) + ring(1.0, 59.7) + [(0, -10, F + 62.0)], 'CopperDark', bottom=True)

# --- The House of Assembly's wing, at the back
body('rear', (-8, 18), (-66, -21), 12.6); body('pavilion', (-10, 20), (-86, -64), 13.8)
for x, n in ((-8, -1), (18, 1)):
    w = Wall((x, -43.5), (n, 0))
    for k in range(6): u = (k - 2.5) * 6.2; strip(w, u, SILL, 2, 2.2); small(w, u, 1.2, 2.2); small(w, u, -2.5, 2.2, d=.2)
w = Wall((5, -86), (0, -1))
for u in (-10.5, -5.25, 0, 5.25, 10.5): strip(w, u, 3.0, 2, 2.4, 4.1)
for x in (-10, 20):
    w = Wall((x, -75), (1 if x > 0 else -1, 0))
    for u in (-6, 0, 6): strip(w, u, 3.0, 2, 2.4, 4.1)
top = [(x, y, F + 13.9) for x in (-3, 13) for y in (-83, -67)] + [(5, -75, F + 18.2)]
walls.block(top, 'ConfedRoof', 'ConfedStone'); solid.append(('skylight', top))

# --- The way in
w = Wall((0, 5.2), (0, 1))
walls.box((-8.5, 8.5), (3.6, 9.4), (F + 4.0, F + 4.6), 'ConfedStone', 'ConfedRoof', bottom=True); solid.append(('canopy', corners((-8.5, 8.5), (3.6, 9.4), (F + 4.0, F + 4.6))))
for x in (-7.8, -2.7, 2.7, 7.8): walls.box((x - .22, x + .22), (8.6, 9.04), (F, F + 4.0), 'ConfedStone')
quad(w, (-2.7, 2.7), (.05, 3.7), 'ConfedFrame', .08)
for k in range(4): u = -1.95 + 1.3 * k; quad(w, (u - .55, u + .55), (.1, 2.6), 'ConfedGlass', .13); quad(w, (u - .55, u + .55), (2.75, 3.55), 'ConfedGlass', .13); w.slab((u + .3, u + .38), (F + 1.0, F + 1.5), (.13, .24), 'ConfedDark')
W, RISE, RUN, COUNT, EDGE = 11.0, .28, .42, 19, 11.5 # The stair and the terrace before the doors
walls.box((-17, 17), (-1, EDGE), (FOOT, F), 'ConfedBase', 'ConfedStone'); solid.append(('terrace', corners((-17, 17), (-1, EDGE), (FOOT, F))))
for k in range(1, COUNT + 1): walls.box((-W, W), (EDGE + RUN * (k - 1), EDGE + RUN * k), (FOOT, F - RISE * k), 'ConfedStone')
solid.append(('stairs', [(x, y, z) for x in (-W, W) for y, z in ((EDGE, FOOT), (EDGE, F), (EDGE + RUN * COUNT, F - RISE * COUNT), (EDGE + RUN * COUNT, FOOT))]))
for x in (-W - .5, W + .5): # Low walls beside it, with a lamp on each
    c = [(x + e, y, z) for e in (-.5, .5) for y, z in ((EDGE - 1, FOOT), (EDGE - 1, F + .7), (EDGE + .5, F + .7), (EDGE + RUN * COUNT, F - RISE * COUNT + .7), (EDGE + RUN * COUNT, FOOT))]
    walls.block(c, 'ConfedBase', 'ConfedStone'); solid.append(('stairwall', c))
    walls.box((x - .1, x + .1), (EDGE - .6, EDGE - .4), (F + .7, F + 3.6), 'ConfedDark'); walls.block([(x + a, EDGE - .5 + b, F + 3.9 + c) for a, b, c in ((.4, 0, 0), (-.4, 0, 0), (0, .4, 0), (0, -.4, 0), (0, 0, .42), (0, 0, -.42))], 'ConfedFrame', bottom=True)
for s in (-1, 1): # A parapet along the rest of the terrace
    for x, y in ((sorted((s * 12, s * 17)), (EDGE - .4, EDGE)), (sorted((s * 16.6, s * 17)), (0, EDGE - .4))): walls.box(x, y, (F, F + .8), 'ConfedBase', 'ConfedStone'); solid.append(('parapet', corners(x, y, (F - .5, F + .8))))

finish('ConfederationBuilding', 'confederation_building', (walls, windows), solid)
stage([[(-200, -200, 1), (200, -200, -7), (200, 200, -7), (-200, 200, 1)]])
shot('confed_front', (0, 0, 25), (-8, 190, 14), 34)
shot('confed_corner', (4, 0, 24), (52, 62, 3), 24)
shot('confed_back', (5, -20, 20), (-120, -190, 60), 36)
shot('confed_door', (0, 0, 9), (7, 34, 2), 26)
