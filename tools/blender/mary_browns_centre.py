"""Models Mary Brown's Centre, the arena in St. John's: art/props/mary_browns_centre.blend and bin/models. See tools/README.md.

+Y is the side with the main doors, and the origin is on the ground at them. The arena is measured on the map in a
frame along New Gower Street, x to the southwest and y to the street, which S() turns to the one of the model: the doors
are on a corner. The footbridge over the street is left out, as there is nothing on the other side.
"""
import bpy, math, os, sys
from mathutils import Vector as V
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.dont_write_bytecode = True
from buildings import Part, Wall, corners, finish, mat, rng, shot, stage

rng.seed(2001)
for name, colour in {
    'ArenaWhite': (.660, .675, .680), 'ArenaJoint': (.430, .445, .455), 'ArenaRoof': (.430, .450, .450), 'ArenaRoofWhite': (.720, .720, .700),
    'ArenaBrick': (.330, .235, .160), 'ArenaBrickDark': (.255, .175, .118), 'ArenaRed': (.270, .022, .028), 'ArenaOrange': (.390, .075, .040),
    'ArenaConcrete': (.390, .385, .365), 'ArenaMetal': (.250, .265, .275), 'ArenaBlack': (.020, .020, .022),
    'SignOrange': (.800, .200, .015), 'SignBlue': (.010, .230, .560), 'SignGrey': (.230, .240, .250)}.items(): mat(name, colour)
mat('ArenaGlass', (.040, .090, .110), .35)

FOOT = -10.0
walls, roofs, glass = Part('ArenaWalls'), Part('ArenaRoofs'), Part('ArenaGlazing')
Wall.part = walls
solid = []
DOOR, OUT = V((39.6, 33.0)), V((.58, .815)).normalized()
def S(x, y, z=0): d = V((x, y)) - DOOR; return V((d.x * OUT.y - d.y * OUT.x, d.dot(OUT), z))
def block(name, pts, z, m, top='ArenaRoof', part=None):
    """An upright shape on a convex outline. `z`: from and to, or a list with the height of each corner"""
    c = [S(*p, h) for i, p in enumerate(pts) for h in (z[0], z[1][i] if isinstance(z[1], (list, tuple)) else z[1])]
    (part or walls).block(c, m, top)
    if name: solid.append((name, c))
rect = lambda x, y: [(x[0], y[0]), (x[1], y[0]), (x[1], y[1]), (x[0], y[1])]
def side(a, b, inside=(-4, -3)):
    """The wall from a to b, and its length"""
    a, b, c = S(*a), S(*b), S(*inside); n = V((b.y - a.y, a.x - b.x, 0)).normalized(); mid = (a + b) / 2
    if n.dot(mid - c) < 0: n.negate()
    return Wall((mid.x, mid.y), (n.x, n.y)), (b - a).length
def quad(w, u, z, m, d, part=None): (part or glass).face([w.at(a, b, d) for a, b in ((u[0], z[0]), (u[1], z[0]), (u[1], z[1]), (u[0], z[1]))], m, w.n)
def grid(w, u, z, cols, rows, d=.06, bar=.12, m='ArenaGlass', frame='ArenaWhite'):
    quad(w, u, z, m, d)
    for i in range(cols + 1): x = u[0] + (u[1] - u[0]) * i / cols; quad(w, (x - bar / 2, x + bar / 2), z, frame, d + .07)
    for j in range(rows + 1): y = z[0] + (z[1] - z[0]) * j / rows; quad(w, u, (y - bar / 2, y + bar / 2), frame, d + .07)

# --- The bowl: a low ring of brick, and the white drum in it
N = 9
def oval(e): # Two round ends with a straight piece between them
    right = [(29 + (22 - e) * math.cos(a), -3 + (35 - e) * math.sin(a)) for a in (math.pi * (k / N - .5) for k in range(N + 1))]
    return right + [(-36 - (23 - e) * math.cos(a), -3 + (35 - e) * math.sin(a)) for a in (math.pi * (.5 - k / N) for k in range(N + 1))]
LOW, HIGH = 8.0, 14.6
ring, drum = oval(0), oval(3.2)
block('ring', ring, (FOOT, LOW), 'ArenaBrick'); block('drum', drum, (LOW - 1, HIGH), 'ArenaWhite')
for pts, kind in ((ring, 0), (drum, 1)):
    for i, a in enumerate(pts):
        w, l = side(a, pts[(i + 1) % len(pts)]); h = l / 2 + .03; parts = 1 if l < 20 else 9
        if kind == 0:
            w.slab((-h, h), (LOW - .5, LOW + .2), (-.3, .12), 'ArenaWhite'); w.slab((-h, h), (FOOT, .4), (0, .12), 'ArenaConcrete')
            for z in (2.2, 4.0, 5.8): quad(w, (-h, h), (z, z + .16), 'ArenaBrickDark', .04, walls)
        else:
            w.slab((-h, h), (HIGH - .35, HIGH + .35), (-.35, .14), 'ArenaWhite')
            for z in (9.6, 11.2, 12.8): quad(w, (-h, h), (z, z + .07), 'ArenaJoint', .04, walls)
            for k in range(parts): u = -h + 2 * h * k / parts; quad(w, (u - .035, u + .035), (LOW, HIGH - .35), 'ArenaJoint', .04, walls)

# --- The arched roof across the middle, with red sides
A0, A1, RISE, M = -25.0, 18.0, 3.6, 10
arch = [(-3 + 32.2 * (2 * k / M - 1), HIGH + RISE * (1 - (2 * k / M - 1) ** 2)) for k in range(M + 1)]
for (y0, z0), (y1, z1) in zip(arch, arch[1:]):
    roofs.face([S(A0, y0, z0 + .12), S(A1, y0, z0 + .12), S(A1, y1, z1 + .12), S(A0, y1, z1 + .12)], 'ArenaRoofWhite', (0, 0, 1))
for x, s in ((A0, -1), (A1, 1)): roofs.face([S(x, y, z + .12) for y, z in arch], 'ArenaRed', S(s, 0) - S(0, 0))
solid.append(('arch', [S(x, y, z) for x in (A0, A1) for y, z in arch] + [S(x, y, HIGH - 1) for x in (A0, A1) for y in (arch[0][0], arch[-1][0])]))
for x in (-16, 9):
    for y in (-18, -3, 12): block(None, rect((x - 1.1, x + 1.1), (y - 1.1, y + 1.1)), (HIGH, HIGH + RISE * (1 - ((y + 3) / 32.2) ** 2) + 1.0), 'ArenaWhite', 'ArenaMetal', roofs)
for x, y in ((-36, -26), (-36, 19), (28, 19), (28, -26)): # The air conditioning, behind screens
    block('plant', rect((x - 5, x + 5), (y - 2.4, y + 2.4)), (HIGH - .5, HIGH + 2.7), 'ArenaMetal', 'ArenaRoof', roofs)
    for k in range(4): block(None, rect((x - 4.4 + 2.3 * k, x - 2.7 + 2.3 * k), (y - 1.3, y + 1.3)), (HIGH, HIGH + 3.3), 'ArenaConcrete', 'ArenaWhite', roofs)

# --- The front, bent around the corner: brick, with the white wall for the sign
front = [(27.4, 40.6), (33.0, 37.6), (45.3, 28.85), (50.2, 23.0)]
inner = [(24, 26), (44, 12)]
block('front', front + inner, (FOOT, 9.6), 'ArenaBrick')
for i, (a, b) in enumerate(zip(front, front[1:])):
    w, l = side(a, b, (30, 20)); h = l / 2
    w.slab((-h, h), (9.3, 9.8), (-.3, .14), 'ArenaWhite')
    for z in (6.2, 7.8): quad(w, (-h, h), (z, z + .14), 'ArenaBrickDark', .04, walls)
    grid(w, (-h + .2, h - .2), (.08, 3.7), round(l / 1.55), 1 if i == 1 else 2)
    w.slab((-h - .8, h + .8), (4.0, 4.55), (0, 2.6), 'ArenaWhite') # The canopy
    solid.append(('canopy', [w.at(u, z, d) for u in (-h - .8, h + .8) for z in (4.0, 4.55) for d in (0, 2.6)]))
    if i == 1:
        for k in range(6): u = -h + .2 + (l - .4) * (k + 1.5) / 8; w.slab((u - .05, u + .05), (1.0, 1.5), (.13, .24), 'ArenaMetal')
        grid(w, (-h + .2, h - .2), (2.6, 3.7), 10, 1, .16)
        PANEL = 11.6; w.slab((-h - .3, h + .3), (4.55, PANEL), (-.5, .5), 'ArenaWhite')
        for z in (5.7, 6.9, 8.1, 9.3, 10.5): quad(w, (-h - .3, h + .3), (z, z + .05), 'ArenaJoint', .53, walls)
        for k in range(1, 6): u = -h - .3 + (l + .6) * k / 6; quad(w, (u - .025, u + .025), (4.55, PANEL), 'ArenaJoint', .53, walls)
        sign = w
def text(words, m, u, z, size, bold=.02):
    """Flat letters on the wall of the sign, from u to the right. Gives the place where they end"""
    c = bpy.data.curves.new('t', 'FONT'); c.body = words; c.size = size; c.offset = bold; c.resolution_u = 2; c.fill_mode = 'FRONT'
    o = bpy.data.objects.new('t', c); bpy.context.scene.collection.objects.link(o); bpy.context.view_layer.update()
    me = o.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
    for p in me.polygons: glass.face([sign.at(u + me.vertices[i].co.x, z + me.vertices[i].co.y, .60) for i in p.vertices], m, sign.n)
    end = u + max(v.co.x for v in me.vertices); bpy.data.objects.remove(o); bpy.data.curves.remove(c); return end
e = text('Mary', 'SignOrange', -6.6, 8.4, 2.45, .045); text("BROWN'S", 'SignBlue', e + .12, 8.4, 1.95, .045); text('CENTRE', 'SignGrey', e + 1.9, 6.7, 1.5, .035)

# --- The red block at the left, with its glass corner
red = [(45.5, -9), (58, -9), (57, 25.5), (47.5, 25.5)]
block('red', red, (FOOT, (8.2, 8.2, 11.2, 11.2)), 'ArenaRed')
w, l = side(red[2], red[3], (52, 0)); grid(w, (-l / 2 + 1.0, l / 2 - .4), (.4, 9.4), 5, 6, .1); w.slab((-l / 2, l / 2), (FOOT, 0), (0, .15), 'ArenaConcrete')
w, l = side(red[1], red[2], (50, 8)); u = S(*red[2]) - S(*red[1]); s = 1 if w.r.dot(u) > 0 else -1
a, b = sorted((s * (l / 2 - .4), s * (l / 2 - 6))); grid(w, (a, b), (.4, 9.0), 4, 6, .1); w.slab((-l / 2, l / 2), (FOOT, 0), (0, .15), 'ArenaConcrete')
for z in (2.7, 5.0, 7.3): a, b = sorted((-s * l / 2, s * (l / 2 - 6.4))); quad(w, (a, b), (z, z + .06), 'ArenaBlack', .04, walls)

# --- Along the street: an orange block at either end, and glass between them
block('orange', rect((14, 27.6), (28, 42.4)), (FOOT, 10.2), 'ArenaOrange', 'ArenaWhite')
block('orange', rect((-35.2, -23), (26, 39.6)), (FOOT, 9.4), 'ArenaOrange', 'ArenaWhite')
block('hall', rect((-23.2, 14.2), (28, 39.0)), (FOOT, (9.8, 9.8, 7.4, 7.4)), 'ArenaWhite', 'ArenaRoofWhite')
eave = [S(x, y, z) for x in (-22.9, 13.9) for y, z in ((36, 8.05), (36, 8.35), (41, 6.95), (41, 7.25))]; roofs.block(eave, 'ArenaWhite', 'ArenaRoofWhite', bottom=True)
w, l = side((-23, 39), (14, 39)); grid(w, (-l / 2 + .3, l / 2 - .3), (.6, 6.6), 18, 3); w.slab((-l / 2, l / 2), (FOOT, .3), (0, .2), 'ArenaConcrete')
for k in range(7): u = -l / 2 + .4 + (l - .8) * k / 6; w.slab((u - .15, u + .15), (FOOT, 7.0), (1.3, 1.6), 'ArenaWhite')
for a, b, c in (((14, 42.4), (27.6, 42.4), (20, 30)), ((-35.2, 39.6), (-23, 39.6), (-30, 30)), ((-35.2, 26), (-35.2, 39.6), (-30, 30)), ((27.6, 28), (27.6, 42.4), (20, 30))):
    w, l = side(a, b, c); w.slab((-l / 2, l / 2), (FOOT, .3), (0, .12), 'ArenaConcrete')
    for z in (3.4, 6.6): quad(w, (-l / 2, l / 2), (z, z + .07), 'ArenaBrickDark', .04, walls)
block('annex', rect((-50, -42.5), (18, 30)), (FOOT, 4.6), 'ArenaBrick')

# --- The steps down to the street
STEP, RUN, COUNT, EDGE, W = .28, .42, 18, 5.4, 9.4
def flight(m, x0, x1, name):
    walls.box((x0, x1), (-3, EDGE), (FOOT, 0), m)
    for k in range(1, COUNT + 1): walls.box((x0, x1), (EDGE + RUN * (k - 1), EDGE + RUN * k), (FOOT, -STEP * k), m)
    solid.append((name, corners((x0, x1), (-3, EDGE), (FOOT, 0)))); solid.append((name, [(x, y, z) for x in (x0, x1) for y, z in ((EDGE, FOOT), (EDGE, 0), (EDGE + RUN * COUNT, -STEP * COUNT), (EDGE + RUN * COUNT, FOOT))]))
flight('ArenaConcrete', -W, W, 'steps')
END = EDGE + RUN * COUNT
for x in (-W, -W / 2, 0, W / 2, W): # Handrails
    walls.block([(x + a, y, h + b) for a in (-.05, .05) for b in (-.05, .05) for y, h in ((EDGE, .95), (END, .95 - STEP * COUNT))], 'ArenaMetal', bottom=True)
    for k in range(5): y = EDGE + .2 + (END - EDGE - .4) * k / 4; h = -STEP * COUNT * (y - EDGE) / (END - EDGE); walls.box((x - .05, x + .05), (y - .05, y + .05), (h - .3, h + .95), 'ArenaMetal')
for s in (-1, 1): # Planters, and a lamp in each
    x = sorted((s * (W + .1), s * (W + 3.2))); c = [(a, y, z) for a in x for y, z in ((1.5, FOOT), (1.5, .6), (EDGE + 1.5, .6), (END, 1.0 - STEP * COUNT), (END, FOOT))]
    walls.block(c, 'ArenaConcrete'); solid.append(('planter', c)); m = sum(x) / 2
    walls.box((m - .09, m + .09), (EDGE - .09, EDGE + .09), (0, 6.6), 'ArenaBlack')
    for q in (-1, 1): walls.box((m + q * .7 - .4, m + q * .7 + .4), (EDGE - .35, EDGE + .35), (6.4, 6.75), 'ArenaBlack', bottom=True)

finish('MaryBrownsCentre', 'mary_browns_centre', (walls, roofs, glass), solid)
stage([[(-200, -200, -4), (200, -200, -4), (200, 200, -4), (-200, 200, -4)]])
shot('mary_front', (0, 0, 4.5), (5, 52, -1.5), 24)
shot('mary_air', (-10, -25, 0), (10, 110, 75), 34)
shot('mary_street', (-20, -5, 4), (-75, 55, 0), 26)
shot('mary_back', (-10, -30, 4), (60, -140, 45), 34)
