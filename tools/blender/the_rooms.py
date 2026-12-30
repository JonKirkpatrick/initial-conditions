"""Models The Rooms, the museum and archives in St. John's: art/props/the_rooms.blend and bin/models. See tools/README.md.

+Y is the side with the entrance, and the origin is on the ground at its doors: the land under the building bulges,
so that is the height that has to be right. The outline follows the map: three gabled halls, one of them turned by 45
degrees, with glass between them.
"""
import math, os, sys
from mathutils import Vector as V
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.dont_write_bytecode = True
from buildings import Part, Wall, corners, finish, mat, rng, shot, stage

rng.seed(2005)
for name, colour in {
    'RoomsWall': (.600, .500, .345), 'RoomsJoint': (.450, .370, .255), 'RoomsRoof': (.215, .030, .034), 'RoomsSeam': (.150, .021, .025),
    'RoomsBlue': (.045, .080, .170), 'RoomsDeck': (.330, .335, .330), 'RoomsRed': (.480, .050, .045), 'RoomsStone': (.300, .300, .290),
    'GranitePink': (.490, .390, .335), 'GraniteShade': (.410, .393, .358)}.items(): mat(name, colour)
for name, colour in {'RoomsGlass': (.012, .130, .140), 'RoomsGlassLight': (.030, .200, .195), 'RoomsGlassDark': (.008, .060, .072), 'RoomsFrame': (.010, .040, .050)}.items(): mat(name, colour, .35)

FOOT, BASE, EAVE, RIDGE = -5.0, 4.4, 20.0, 31.0
walls, roofs, glass = Part('RoomsWalls'), Part('RoomsRoofs'), Part('RoomsGlazing')
Wall.part = walls
solid = []
S = lambda x, y: V((x + 8, y - 28, 0)) # From the middle of the plot, where the map was measured, to the doors
up = lambda z: V((0, 0, z))

def wall_between(a, b, inside):
    """The upright wall from a to b, and its length. It faces away from `inside`"""
    mid = (a + b) / 2; n = V((b.y - a.y, a.x - b.x, 0)).normalized()
    if n.dot(mid - inside) < 0: n.negate()
    return Wall((mid.x, mid.y), (n.x, n.y)), (b - a).length
def grid(w, u, z, cols, rows, d=.05, bar=.14, shades=()):
    """Panes in a frame"""
    W, H = (u[1] - u[0]) / cols, (z[1] - z[0]) / rows
    put = lambda a, b, m, e: glass.face([w.at(x, y, e) for x, y in ((a[0], b[0]), (a[1], b[0]), (a[1], b[1]), (a[0], b[1]))], m, w.n)
    if not shades: put(u, z, 'RoomsGlass', d)
    else:
        for i in range(cols):
            for j in range(rows): put((u[0] + W * i, u[0] + W * (i + 1)), (z[0] + H * j, z[0] + H * (j + 1)), rng.choice(shades) or 'RoomsGlass', d)
    for i in range(cols + 1): put((u[0] + W * i - bar / 2, u[0] + W * i + bar / 2), z, 'RoomsFrame', d + .08)
    for j in range(rows + 1): put(u, (z[0] + H * j - bar / 2, z[0] + H * j + bar / 2), 'RoomsFrame', d + .08)

# --- The three halls
def hall(name, start, along, length, width, tall=None, bare=()):
    """`start`: a lower corner. The ridge runs `along`, and the hall lies to the left of that. `tall`: which end has the tall window"""
    a = V((along[0], along[1], 0)).normalized(); b = V((-a.y, a.x, 0)); at = lambda l, w, z=0: start + a * l + b * w + up(z)
    mid = at(length / 2, width / 2); rise = RIDGE - EAVE
    shape = [at(l, w, z) for l in (0, length) for w in (0, width) for z in (FOOT, EAVE)] + [at(l, width / 2, RIDGE) for l in (0, length)]
    walls.block(shape, 'RoomsWall', 'RoomsRoof'); solid.append((name, shape))
    sides = {'left': (at(0, width), at(length, width)), 'right': (at(0, 0), at(length, 0)), 'start': (at(0, 0), at(0, width)), 'end': (at(length, 0), at(length, width))}
    for side, (p, q) in sides.items():
        w, l = wall_between(p, q, mid); h = l / 2; gable = side in ('start', 'end')
        w.slab((-h - .15, h + .15), (FOOT, BASE), (0, .18), 'GranitePink'); w.slab((-h - .2, h + .2), (BASE, BASE + .25), (0, .26), 'GraniteShade')
        for z in (8.1, 11.7, 15.3, 18.9): w.panel([(-h, z), (h, z), (h, z + .12), (-h, z + .12)], 'RoomsJoint', .03)
        if side not in bare: # Windows in the base
            n = int(l // 6.5)
            for k in range(n): u = (k + .5 - n / 2) * (l - 2) / n; grid(w, (u - 2.4, u + 2.4), (1.1, 3.7), 4, 2, .22, .12)
        for s in (-1, 1): # Downpipes
            w.slab(sorted((s * (h - .1), s * (h - .45))), (0, EAVE), (0, .3), 'RoomsBlue')
        if gable:
            for s in (-1, 1): # The raised edge of the roof
                walls.block([w.at(s * u, z + e, d) for u, z in ((h + .35, EAVE - .3), (0, RIDGE)) for e in (-.35, .55) for d in (-.55, .14)], 'RoomsWall', bottom=True)
            w.slab((-.07, .07), (RIDGE, RIDGE + 2.6), (-.25, -.11), 'RoomsStone'); w.panel([(-.7, 26.2), (.7, 26.2), (.7, 27.6), (-.7, 27.6)], 'RoomsJoint', .05)
            if side == tall:
                w.slab((-3.0, 3.0), (6.2, 22.4), (0, .3), 'RoomsBlue'); grid(w, (-2.7, 2.7), (6.5, 20.6), 4, 8, .33, .12, (None, None, 'RoomsGlassDark', 'RoomsGlassLight')); w.panel([(-2.7, 20.8), (2.7, 20.8), (2.7, 22.1), (-2.7, 22.1)], 'RoomsRed', .35)
        else: w.slab((-h, h), (EAVE - .35, EAVE + .1), (0, .45), 'RoomsBlue')
    n = (V((0, 0, 1)) * width / 2 + b * rise).normalized()
    for s in (0, 1): # The seams of the roof, and the rail against snow
        out = V((n.x * (2 * s - 1), n.y * (2 * s - 1), n.z)); low = lambda l, t: at(l, s * width + (.5 - s) * width * t, EAVE + rise * t)
        strip = lambda p, q, e, m: roofs.block([x + y * f + out * g for x in (p, q) for y in (e,) for f in (-1, 1) for g in (-.05, .1)], m)
        count = int(length / 1.6)
        for k in range(1, count): l = length * k / count; roofs.face([low(l - .07, 0) + out * .05, low(l + .07, 0) + out * .05, low(l + .07, 1) + out * .05, low(l - .07, 1) + out * .05], 'RoomsSeam', out)
        strip(low(.6, .45), low(length - .6, .45), (low(0, 1) - low(0, 0)).normalized() * .16, 'RoomsSeam')
hall('west', S(-50, 0), (1, 0), 32, 27, bare=('end',))                    # To the right of the entrance
near = S(28, 23); turn = V((.743, -.669, 0)); side = V((-.669, -.743, 0)) # Turned by 45 degrees, to the left of the entrance
hall('north', near + side * 27, turn, 40, 27, 'end', bare=('start', 'right'))
hall('south', S(5, -35.6), (0, 1), 32, 27, 'start', bare=('end', 'left', 'right'))
low = [S(x, y) + up(z) for x in (-31, -20) for y in (-24, 1) for z in (FOOT, 9)]; walls.block(low, 'GranitePink', 'RoomsDeck'); solid.append(('low', low))

# --- The glass between them, in steps towards the entrance
def tier(name, pts, z0, z1, cols=3.0, shades=('RoomsGlassLight', None, None, 'RoomsGlassDark', None, None), skip=()):
    """An upright glass shape on a convex outline. The sides in `skip` are against a wall"""
    pts = [S(*p) for p in pts]; mid = sum(pts, V()) / len(pts); walls.block([p + up(z) for p in pts for z in (z0, z1)], 'RoomsFrame', 'RoomsDeck')
    solid.append((name, [p + up(z) for p in pts for z in (FOOT, z1)]))
    for i in range(len(pts)):
        if i in skip: continue
        w, l = wall_between(pts[i], pts[(i + 1) % len(pts)], mid); lo = max(z0, 0)
        grid(w, (-l / 2, l / 2), (lo, z1), max(1, round(l / cols)), max(1, round((z1 - lo) / 2.6)), shades=shades)
        w.slab((-l / 2, l / 2), (z1 - .1, z1 + .35), (-.3, .2), 'RoomsBlue')
back = (10.3, 2.9)
tier('tier1', [(-18.2, 21), (15, 21), (22, 16.3), back, (-18.2, 2.9)], FOOT, 10, skip=(2, 3, 4))
tier('tier2', [(-18.2, 18.4), (10.5, 18.4), (18, 11.8), back, (-18.2, 2.9)], 9.5, 15.6, skip=(2, 3, 4))
tier('tier3', [(-18.2, 15.8), (6, 15.8), (14, 7.4), back, (-18.2, 2.9)], 15, 21.4, skip=(2, 3, 4))
tier('link', [(-18.2, 3), back, (39, -23), (31, -33), (4.8, -33), (-18.2, -10)], FOOT, 21.4, skip=(0, 1, 4, 5))
tier('top', [(5.5, -20), (5.5, -4), (17, -4), (23, -12), (23, -20)], 21, 25.2, skip=(0,), shades=('RoomsGlassDark',))

# --- The entrance, a small house of granite
E0, E1, FRONT, HIGH, PEAK = -14.5, -1.5, 28, 9.6, 16.4
house = [S(x, y) + up(z) for x in (E0, E1) for y in (17, FRONT) for z in (FOOT, HIGH)] + [S((E0 + E1) / 2, y) + up(PEAK) for y in (17, FRONT)]
walls.block(house, 'GranitePink', 'RoomsRoof'); solid.append(('entrance', house))
w = Wall((0, 0), (0, 1))
for s in (-1, 1): walls.block([w.at(s * u, z + e, d) for u, z in ((6.6, HIGH - .1), (0, PEAK)) for e in (-.3, .4) for d in (-.6, .12)], 'GraniteShade', bottom=True)
for z in (2.4, 4.8, 7.2, 9.6): [w.panel([(a, z), (b, z), (b, z + .07), (a, z + .07)], 'GraniteShade', .03) for a, b in ((-6.5, -3.7), (3.7, 6.5))]
w.slab((-3.7, 3.7), (0, 7.4), (0, .1), 'RoomsFrame')
for u, z in (((-4.0, -3.6), (0, 7.4)), ((3.6, 4.0), (0, 7.4)), ((-4.0, 4.0), (7.4, 7.8))): w.slab(u, z, (0, .4), 'GraniteShade')
grid(w, (-3.6, 3.6), (4.0, 7.3), 4, 2, .12, .16, (None, 'RoomsGlassDark')); w.slab((-3.9, 3.9), (3.2, 3.7), (.1, 1.9), 'RoomsBlue') # A canopy
for u in (-2.7, -.9, .9, 2.7): grid(w, (u - .8, u + .8), (.08, 2.9), 2, 1, .14, .13); w.slab((u - .06, u + .06), (1.0, 1.35), (.2, .3), 'RoomsStone')
w.slab((-1.7, 1.7), (10.2, 13.4), (0, .16), 'GraniteShade'); grid(w, (-1.45, 1.45), (10.45, 13.15), 2, 2, .19, .14)
for k in range(4): # A landing, level with the doors, and steps from it
    walls.box((-7 - .5 * k, 7 + .5 * k), (-1, 4 + .5 * k), (FOOT + .5, -.18 * k), 'GraniteShade')
    solid.append(('landing', corners((-7 - .5 * k, 7 + .5 * k), (-1, 4 + .5 * k), (FOOT + .5, -.18 * k))))

# --- A steel terrace with stairs
def beam(a, b, r, m='RoomsBlue'): walls.block([p + V((x, y, z)) for p in (a, b) for x in (-r, r) for y in (-r, r) for z in (-r, r)], m, bottom=True)
DX, DY, DZ, FALL = (9, 30), (20.8, 27.4), 4.6, 8.0 # Its sides, its height, and how far the stairs reach
deck = [S(x, y) + up(z) for x in DX for y in DY for z in (DZ - .35, DZ)]; walls.block(deck, 'RoomsBlue', 'RoomsDeck', bottom=True); solid.append(('terrace', deck))
for x in (9.4, 16, 23, 29.6): beam(S(x, 27.1) + up(FOOT), S(x, 27.1) + up(DZ), .16)
STEPS = 16
for k in range(1, STEPS): p = S(DX[0] - FALL * k / STEPS, 25.9) + up(DZ - (DZ + .3) * k / STEPS); walls.box((p.x, p.x + FALL / STEPS + .05), (p.y - 1.4, p.y + 1.4), (p.z - .12, p.z), 'RoomsDeck', bottom=True)
solid.append(('stairs', [S(x, y) + up(z) for y in (24.5, 27.3) for x, z in ((DX[0], DZ), (DX[0], FOOT), (DX[0] - FALL, -.3), (DX[0] - FALL, FOOT))]))
rails = [(S(DX[0], 27.3) + up(DZ), S(DX[1], 27.3) + up(DZ)), (S(DX[1], 27.3) + up(DZ), S(DX[1], 23) + up(DZ)), (S(DX[0], 24.5) + up(DZ), S(DX[0], 21.2) + up(DZ))] + [(S(DX[0], y) + up(DZ), S(DX[0] - FALL, y) + up(-.3)) for y in (24.5, 27.3)]
for a, b in rails:
    for h in (.35, .7, 1.05): beam(a + up(h), b + up(h), .04)
    n = max(1, round((b - a).length / 2.4))
    for k in range(n + 1): p = a.lerp(b, k / n); beam(p, p + up(1.05), .05)

# --- In front: lamps and a wall of boulders. The land falls away to the right
fall = lambda x: min(0, (x + 18) * .095)
for x in (-47, -38.5, -30, -21.5, 1.5):
    p = S(x, 33.5); z = fall(x)
    for r, a, b, m in ((.17, FOOT + z, 8.6 + z, 'RoomsBlue'), (.3, 8.6 + z, 9.5 + z, 'RoomsStone'), (.42, 9.5 + z, 9.7 + z, 'RoomsBlue')): walls.block([p + V((r * math.cos(math.tau * k / 6), r * math.sin(math.tau * k / 6), h)) for k in range(6) for h in (a, b)], m)
x = -48.0
while x < -20:
    l = rng.uniform(1.3, 2.3); p = S(x + l / 2, 30.6 + rng.uniform(-.2, .2)) + up(fall(x) - .4)
    walls.block([p + V((sx * l / 2 * rng.uniform(.7, 1), sy * rng.uniform(.5, .8), sz * rng.uniform(.7, 1.15))) for sx in (-1, 1) for sy in (-1, 1) for sz in (-1, 1)], 'RoomsStone', bottom=True); x += l + .1
solid.append(('boulders', [S(x, y) + up(fall(x) + z) for x in (-48, -20) for y in (30, 31.2) for z in (-1.4, .4)]))

finish('TheRooms', 'the_rooms', (walls, roofs, glass), solid)
stage([[(-150, -150, -.6), (150, -150, -.6), (150, 150, -.6), (-150, 150, -.6)]])
shot('rooms_front', (2, 0, 13), (-4, 78, 4), 24)
shot('rooms_harbour', (5, -30, 13), (125, -118, 28), 45)
shot('rooms_air', (5, -20, 10), (-80, 70, 75), 35)
shot('rooms_door', (0, 0, 6), (8, 26, 2), 26)
