"""Models Cabot Tower on Signal Hill in St. John's: art/props/cabot_tower.blend and bin/models. See tools/README.md.

+Y is its south side. The turret with the door is to the left of the middle as the model faces, at -X. The origin
is in the middle of the main block, and the stone goes FOOT metres deeper, for the slope of the hill.
"""
import math, os, sys
from mathutils import Vector as V
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.dont_write_bytecode = True
from buildings import Part, Wall, corners, finish, mat, rng, shot, stage

rng.seed(1897)
for name, colour in {
    'SignalStoneMid': (.200, .207, .187), 'SignalStoneDark': (.128, .135, .128), 'SignalStoneLight': (.300, .305, .280),
    'SignalTrim': (.330, .265, .185), 'SignalRedMid': (.235, .125, .110), 'SignalRedDark': (.170, .086, .078), 'SignalRedLight': (.310, .180, .160),
    'MastGrey': (.500, .500, .470), 'HutGrey': (.330, .370, .400), 'WindowFrame': (.480, .530, .560), 'ChimneyBrick': (.330, .110, .060),
    'FlagRed': (.600, .020, .020), 'FlagWhite': (.800, .800, .780), 'DoorSlate': (.120, .150, .180)}.items(): mat(name, colour)
mat('LeadedPane', (.030, .042, .058), .35)

FOOT, HALF, BASE, DECK, TOP = -6.0, 4.85, 2.4, 11.0, 12.0 # Depth, half width, top of the red stone, the roof, its parapet
T = V((-3.6, 5.6)); R = 2.6                               # The turret, and how far its sides are from its middle
stone, timber = Part('CabotStone'), Part('CabotTimber')
Wall.part = stone
solid = []
RED = lambda: 'SignalRed' + rng.choice(('Dark', 'Light'))

def ring(r, z, at=T): # Eight sides, one of them facing +Y
    k = r / math.cos(math.pi / 8); return [(at.x + k * math.cos(math.pi * (i + .5) / 4), at.y + k * math.sin(math.pi * (i + .5) / 4), z) for i in range(8)]
square = lambda h, z: [(x, y, z) for x in (-h, h) for y in (-h, h)]

def windows(w, us, z, h, width=.72):
    """A group of narrow windows between a heavy lintel and a sill"""
    lo, hi = min(us) - width / 2 - .28, max(us) + width / 2 + .28
    w.slab((lo - .15, hi + .15), (z + h, z + h + .38), (0, .16), 'SignalTrim'); w.slab((lo, hi), (z - .28, z), (0, .2), 'SignalTrim')
    w.slab((lo, hi), (z, z + h), (0, .08), 'SignalTrim')
    for u in us:
        w.panel([(u - width / 2, z), (u + width / 2, z), (u + width / 2, z + h), (u - width / 2, z + h)], 'WindowFrame', .12)
        for a, b in ((z + .08, z + h * .52), (z + h * .52 + .07, z + h - .08)): w.panel([(u - width / 2 + .09, a), (u + width / 2 - .09, a), (u + width / 2 - .09, b), (u - width / 2 + .09, b)], 'LeadedPane', .16)
    return lo - .2, hi + .2, z - .3, z + h + .4

# --- The main block
stone.block(square(HALF + .75, 0) + square(HALF + .12, BASE), 'SignalRedMid'); stone.block(square(HALF + .75, FOOT) + square(HALF + .75, 0), 'SignalRedMid')
stone.block(square(HALF, BASE) + square(HALF, 9.9), 'SignalStoneMid')
stone.box((-HALF - .1, HALF + .1), (-HALF - .1, HALF + .1), (BASE - .05, BASE + .22), 'SignalTrim')
for z, h, e in ((6.15, .28, .12), (9.9, .28, .42)): stone.box((-HALF - e, HALF + e), (-HALF - e, HALF + e), (z, z + h), 'SignalTrim', bottom=True)
P = HALF + .3 # The parapet stands on the corbels, around a roof one can walk on
stone.box((-P, P), (-P, P), (10.1, DECK), 'SignalStoneMid', 'MastGrey')
for s in (-1, 1):
    for x, y in (((-P, P), sorted((s * P, s * (P - .5)))), (sorted((s * P, s * (P - .5))), (-P + .5, P - .5))):
        stone.box(x, y, (DECK, TOP - .2), 'SignalStoneMid'); solid.append(('parapet', corners(x, y, (DECK - .5, TOP))))
        stone.box((x[0] - .06, x[1] + .06), (y[0] - .06, y[1] + .06), (TOP - .2, TOP), 'SignalTrim', bottom=True)
solid.append(('block', square(HALF + .75, FOOT) + square(HALF + .75, 0) + square(HALF + .1, BASE) + square(P, 9.9) + square(P, DECK)))
sides = {'south': (0, 1), 'north': (0, -1), 'west': (1, 0), 'east': (-1, 0)}
for name, out in sides.items():
    w = Wall((out[0] * HALF, out[1] * HALF), out); p = Wall((out[0] * P, out[1] * P), out)
    u0 = {'south': -1.6, 'east': 1.6}.get(name, 0) # Out of the way of the turret
    a = windows(w, [u0 + k * .98 for k in (-1, 0, 1)], 2.95, 1.75); b = windows(w, [u0 + k * .98 for k in (-1, 0, 1)], 6.95, 1.35)
    for k in range(11): # Corbels
        u = -4.4 + .88 * k; w.slab((u - .2, u + .2), (9.2, 9.9), (0, .36), 'SignalTrim')
    for s in (-1, 1):
        w.slab(sorted((s * HALF, s * (HALF - .55))), (BASE, 9.2), (0, .07), 'SignalTrim')
    w.stones((-4.2, 4.2), (BASE + .25, 6.1), 'SignalStone', 34, [a]); w.stones((-4.2, 4.2), (6.5, 9.15), 'SignalStone', 24, [b])
    p.stones((-5.0, 5.0), (10.2, 11.75), 'SignalStone', 16)
    for _ in range(26): # The slanting stones at the foot
        z = .1 + .42 * rng.randrange(5); u = rng.uniform(-4.8, 3.7); l = rng.uniform(.7, 1.3); d = lambda z: .8 - .63 * z / BASE
        w.part.face([w.at(u, z, d(z)), w.at(u + l, z, d(z)), w.at(u + l, z + .4, d(z + .4)), w.at(u, z + .4, d(z + .4))], RED(), w.n)
for sx, sy in ((1, 1), (1, -1), (-1, -1)): # Buttresses, but for the corner with the turret
    foot = lambda e, z: [(sx * x, sy * y, z) for x in (HALF - .8, HALF + e) for y in (HALF - .8, HALF + e)]
    stone.block(foot(.95, FOOT) + foot(.95, 0) + foot(.5, BASE), 'SignalRedMid'); stone.block(foot(.5, BASE) + foot(.42, 5.2) + foot(.02, 5.95), 'SignalTrim')

# --- The turret
stone.block(ring(R + .75, FOOT) + ring(R + .75, 0), 'SignalRedMid'); stone.block(ring(R + .75, 0) + ring(R + .1, BASE), 'SignalRedMid')
stone.block(ring(R, BASE) + ring(R, 12.2), 'SignalStoneMid'); stone.block(ring(R + .42, 12.75) + ring(R + .42, 15.0), 'SignalStoneMid', 'MastGrey')
for z, h, e in ((BASE - .05, .27, .1), (6.15, .25, .12), (8.7, .22, .12), (9.35, .22, .12), (12.45, .3, .5), (13.75, .2, .5), (15.0, .22, .52)): stone.block(ring(R + e, z) + ring(R + e, z + h), 'SignalTrim', bottom=True)
solid.append(('turret', ring(R + .75, FOOT) + ring(R + .75, 0) + ring(R + .1, BASE) + ring(R + .45, 12.4) + ring(R + .5, 15.2)))
DOOR = 3 # The southeast side
for k in range(8):
    angle = math.pi * k / 4; out = (math.cos(angle), math.sin(angle)); at = lambda r: (T.x + out[0] * r, T.y + out[1] * r); w, top = Wall(at(R), out), Wall(at(R + .42), out)
    half = R * math.tan(math.pi / 8)
    for s in (-1, 1): w.slab(sorted((s * half, s * (half - .3))), (BASE, 12.2), (0, .05), 'SignalTrim'); top.slab((s * half * 1.1 - .3, s * half * 1.1 + .3), (11.75, 12.75), (-.45, .1), 'SignalTrim')
    if k in (6, 7, 0): continue # Those sides are in the main block
    for _ in range(4): # The slanting stones at its foot
        z = .1 + .42 * rng.randrange(5); l = rng.uniform(.6, 1.0); u = rng.uniform(-1.15, 1.15 - l); d = lambda z: .8 - .65 * z / BASE
        stone.face([w.at(u, z, d(z)), w.at(u + l, z, d(z)), w.at(u + l, z + .4, d(z + .4)), w.at(u, z + .4, d(z + .4))], RED(), w.n)
    if k == DOOR:
        w.slab((-.75, .75), (BASE, 4.95), (0, .14), 'SignalTrim'); w.panel([(-.5, BASE), (.5, BASE), (.5, 4.6), (-.5, 4.6)], 'WindowFrame', .18); w.panel([(-.4, BASE + .05), (.4, BASE + .05), (.4, 4.05), (-.4, 4.05)], 'DoorSlate', .22); w.panel([(-.4, 4.15), (.4, 4.15), (.4, 4.52), (-.4, 4.52)], 'LeadedPane', .22)
        clear = [(-.8, .8, BASE, 5)]
    else: clear = [windows(w, [0], 2.95, 1.75)]
    clear.append(windows(w, [0], 6.95, 1.35)); windows(top, [0], 12.85, .75, .5)
    w.stones((-.75, .75), (BASE + .25, 12.0), 'SignalStone', 14, clear); top.stones((-1.1, 1.1), (13.95, 14.95), 'SignalStone', 4)
stone.box((T.x + .6, T.x + 1.3), (T.y - 1.7, T.y - 1.0), (15.0, 16.3), 'ChimneyBrick'); stone.box((T.x + .75, T.x + 1.15), (T.y - 1.55, T.y - 1.15), (16.3, 16.8), 'SignalTrim')

# --- On the roof
timber.box((-3.2, -.9), (1.2, 3.6), (DECK, 13.0), 'HutGrey'); timber.box((-3.35, -.75), (1.05, 3.75), (13.0, 13.2), 'SignalRedDark', bottom=True)
solid.append(('hut', corners((-3.2, -.9), (1.2, 3.6), (DECK - .5, 13.2))))
def pole(x, y, z0, z1, r, m='MastGrey', sides=6):
    timber.block([(x + q * math.cos(math.tau * k / sides), y + q * math.sin(math.tau * k / sides), z) for z, q in ((z0, r), (z1, r * .6)) for k in range(sides)], m)
    timber.block([(x + a * .2, y + b * .2, z1 + .12 + c * .2) for a, b, c in ((1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1))], m, bottom=True)
for x, y, z in ((.6, -.6, 22.4), (-2.2, -1.4, 18.0), (2.8, .6, 19.2)): pole(x, y, DECK, z, .15)
timber.box((-1.4, 2.6), (-.7, -.5), (18.1, 18.27), 'MastGrey', bottom=True) # The yard for signals
for s in (1, -1): # The flag, seen from both sides
    side = (0, s, 0); y = -.6 + s * .02; box = lambda a, b, m, d=0: timber.face([(.75 + a, y + s * d, 20.4), (.75 + b, y + s * d, 20.4), (.75 + b, y + s * d, 21.9), (.75 + a, y + s * d, 21.9)], m, side)
    box(0, .75, 'FlagRed'); box(.75, 2.25, 'FlagWhite'); box(2.25, 3.0, 'FlagRed')
    timber.face([(2.25 + a * .5, y + s * .02, 21.12 + b * .5) for a, b in ((0, 1), (.32, .45), (.9, .5), (.6, -.1), (.7, -.45), (0, -.55), (-.7, -.45), (-.6, -.1), (-.9, .5), (-.32, .45))], 'FlagRed', side)

# --- Wooden steps up to the door
n = V((math.cos(math.pi * DOOR / 4), math.sin(math.pi * DOOR / 4), 0)); r = V((-n.y, n.x, 0)); start = V((*T, 0)) + n * R
at = lambda u, d, z: start + r * u + n * d + V((0, 0, z))
RISE, RUN, LAND, STEPS = .3, .4, 1.9, 12
timber.block([at(u, d, z) for u in (-.95, .95) for d in (0, LAND) for z in (BASE - .15, BASE)], 'MastGrey', bottom=True)
for k in range(1, STEPS + 1): timber.block([at(u, d, z) for u in (-.95, .95) for d in (LAND + RUN * (k - 1), LAND + RUN * k + .05) for z in (BASE - RISE * k - .12, BASE - RISE * k)], 'MastGrey', bottom=True)
slope = lambda d: BASE - max(0, d - LAND) * RISE / RUN
end = LAND + RUN * STEPS
for u in (-.95, .95):
    for z in (.55, 1.05): # Rails
        for a, b in ((0, LAND), (LAND, end)): timber.block([at(u + e, d, slope(d) + z + h) for e in (-.05, .05) for d in (a, b) for h in (0, .1)], 'MastGrey', bottom=True)
    for k in range(6): d = .75 + (end - .8) * k / 5; timber.block([at(u + e, d + f, z) for e in (-.06, .06) for f in (-.06, .06) for z in (slope(d) - 2.5, slope(d) + 1.1)], 'MastGrey')
solid.append(('steps', [at(u, d, z) for u in (-.95, .95) for d, z in ((0, FOOT), (0, BASE), (LAND, BASE), (end, BASE - RISE * STEPS), (end, FOOT))]))

finish('CabotTower', 'cabot_tower', (stone, timber), solid)
stage([[(-90, -90, 0), (90, -90, 0), (90, 90, 0), (-90, 90, 0)]])
shot('cabot_south', (-1, 0, 9.5), (13, 31, 3), 32, 1000, 1000)
shot('cabot_north', (0, 0, 9.5), (-19, -27, 3), 32, 1000, 1000)
shot('cabot_air', (0, 0, 9), (-26, 24, 27), 34, 1000, 1000)
