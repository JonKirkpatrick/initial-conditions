"""Models the Basilica of St. John the Baptist in St. John's: art/props/basilica.blend and bin/models. See tools/README.md.

The front faces +Y, and Z is up. The origin is just inside the front doors, level with their sill, so that the
doors meet the ground. The walls go FOOT metres deeper, for sloping land.
"""
import bpy, bmesh, math, os, random, sys
from mathutils import Vector as V

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))) + '/'
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
sc.unit_settings.system = 'METRIC'
rng = random.Random(1855)

MATS = {}
def mat(name, colour, rough=.9):
    m = bpy.data.materials.new(name); m.use_nodes = True; m.diffuse_color = (*colour, 1)
    b = m.node_tree.nodes['Principled BSDF']
    b.inputs['Base Color'].default_value = (*colour, 1); b.inputs['Roughness'].default_value = rough; b.inputs['Metallic'].default_value = 0
    MATS[name] = m
for name, colour in {
    'BluestoneMid': (.250, .268, .280), 'BluestoneDark': (.185, .200, .213), 'BluestoneLight': (.325, .340, .348), # Front and towers
    'RubbleMid': (.190, .172, .140), 'RubbleDark': (.138, .125, .103), 'RubbleLight': (.255, .233, .190),          # Sides and back
    'GraniteTrim': (.580, .557, .505), 'GraniteShade': (.410, .393, .358), 'GranitePink': (.490, .390, .335),
    'CopperRoof': (.200, .350, .255), 'CopperDark': (.080, .160, .120), 'DoorRed': (.300, .022, .018),
    'StatueMarble': (.760, .750, .710), 'ClockWhite': (.800, .790, .740), 'ClockBlack': (.015, .015, .017)}.items(): mat(name, colour)
mat('LeadedPane', (.030, .042, .058), .35)

class Part:
    def __init__(s, name): s.bm = bmesh.new(); s.name = name; s.slots = []
    def slot(s, m):
        if m not in s.slots: s.slots.append(m)
        return s.slots.index(m)
    def face(s, pts, m, out):
        """One flat face that is seen from the side `out`"""
        pts = [V(p) for p in pts]; n = sum(((pts[i] - pts[0]).cross(pts[i + 1] - pts[0]) for i in range(1, len(pts) - 1)), V())
        if n.dot(V(out)) < 0: pts.reverse()
        f = s.bm.faces.new([s.bm.verts.new(p) for p in pts]); f.material_index = s.slot(m)
    def block(s, pts, m, top=None, bottom=False):
        """The convex shape around some points. `top` is for what faces up. The underside is left out, as nobody sees it"""
        for tri, n in hull(pts):
            if n.z < -.99 and not bottom: continue
            s.face(tri, top if top and n.z > .2 else m, n)
    def box(s, x, y, z, m, top=None, bottom=False): s.block(corners(x, y, z), m, top, bottom)
    def done(s, col):
        me = bpy.data.meshes.new(s.name); bmesh.ops.triangulate(s.bm, faces=s.bm.faces[:]); s.bm.to_mesh(me); s.bm.free()
        for n in s.slots: me.materials.append(MATS[n])
        o = bpy.data.objects.new(s.name, me); col.objects.link(o); return o

def corners(x, y, z): return [(a, b, c) for a in x for b in y for c in z]
def hull(pts):
    b = bmesh.new(); [b.verts.new(p) for p in pts]; bmesh.ops.convex_hull(b, input=b.verts[:]); b.normal_update()
    mid = sum((V(p) for p in pts), V()) / len(pts); out = []
    for f in b.faces:
        n = f.normal.copy()
        if n.dot(f.calc_center_median() - mid) < 0: n.negate()
        out.append(([v.co.copy() for v in f.verts], n))
    b.free(); return out

class Wall:
    """Puts things on an upright wall: u metres to the right as seen from outside, z up, and d out of it"""
    def __init__(s, at, out): s.o = V((*at, 0)); s.n = V((*out, 0)).normalized(); s.r = V((-s.n.y, s.n.x, 0))
    def at(s, u, z, d=0): return s.o + s.r * u + s.n * d + V((0, 0, z))
    def panel(s, pts, m, d): stone.face([s.at(u, z, d) for u, z in pts], m, s.n)
    def slab(s, u, z, d, m, part=None): (part or stone).block([s.at(a, b, c) for a in u for b in z for c in d], m, bottom=True)
    def arch(s, u, z0, w, h, frame, m='LeadedPane', ring='GraniteTrim', sides=8, bars=0, sill=True, depth=.32):
        """An opening with a round top, h metres high in all, in a frame that stands out of the wall"""
        r = w / 2; spring = z0 + h - r
        inner = [(u - r, z0)] + [(u - r * math.cos(math.pi * i / sides), spring + r * math.sin(math.pi * i / sides)) for i in range(sides + 1)] + [(u + r, z0)]
        R = r + frame
        outer = [(u - R, z0)] + [(u - R * math.cos(math.pi * i / sides), spring + R * math.sin(math.pi * i / sides)) for i in range(sides + 1)] + [(u + R, z0)]
        s.panel(inner, m, .10)
        s.rim(inner, outer, ring, depth)
        if sill: s.slab((u - R - .15, u + R + .15), (z0 - .35, z0), (0, depth + .15), ring)
        for k in range(1, bars + 1): # Tracery
            z = z0 + (spring - z0) * k / bars
            s.panel([(u - r, z - .07), (u + r, z - .07), (u + r, z + .07), (u - r, z + .07)], ring, .16)
        if bars: s.panel([(u - .08, z0), (u + .08, z0), (u + .08, z0 + h), (u - .08, z0 + h)], ring, .18)
    def rim(s, inner, outer, m, depth, closed=False):
        n = len(inner)
        for i in range(n if closed else n - 1):
            a, b, c, d = inner[i], inner[(i + 1) % n], outer[(i + 1) % n], outer[i]; e = V(((c[0] + d[0] - a[0] - b[0]) / 2, (c[1] + d[1] - a[1] - b[1]) / 2))
            s.panel([a, b, c, d], m, depth)
            away = s.r * e.x + V((0, 0, e.y))
            stone.face([s.at(*c, 0), s.at(*c, depth), s.at(*d, depth), s.at(*d, 0)], m, away)
            stone.face([s.at(*a, 0), s.at(*a, depth), s.at(*b, depth), s.at(*b, 0)], m, -away)
    def disc(s, u, z, r, frame, m, sides=16, depth=.35):
        ring = lambda q: [(u + q * math.cos(math.tau * i / sides), z + q * math.sin(math.tau * i / sides)) for i in range(sides)]
        s.panel(ring(r), m, .10); s.rim(ring(r), ring(r + frame), 'GraniteTrim', depth, True)
    def clock(s, u, z, r):
        s.disc(u, z, r, .42, 'ClockWhite')
        for k in range(12): # Hours
            a = math.tau * k / 12; f = V((math.sin(a), math.cos(a))); g = V((f.y, -f.x)); w = .07 if k % 3 else .12
            s.panel([V((u, z)) + f * q * r + g * e for q, e in ((.72, -w), (.72, w), (.93, w), (.93, -w))], 'ClockBlack', .15)
        for hours, length, w in ((10 + 10 / 60, .48, .10), (2, .78, .07)):
            a = math.tau * hours / 12; f = V((math.sin(a), math.cos(a))); g = V((f.y, -f.x))
            s.panel([V((u, z)) - f * .15 * r - g * w, V((u, z)) - f * .15 * r + g * w, V((u, z)) + f * length * r + g * w * .5, V((u, z)) + f * length * r - g * w * .5], 'ClockBlack', .20)
    def stones(s, u, z, kind, count, clear=()):
        """Some blocks of another shade, in courses, to suggest the masonry. None in the way of anything in `clear`"""
        put = []
        for _ in range(count * 4):
            if len(put) == count: break
            w = rng.uniform(.7, 1.5); h = .42; a = rng.uniform(u[0], u[1] - w); b = z[0] + math.floor(rng.uniform(0, z[1] - z[0] - h) / h) * h
            box = (a, a + w, b, b + h)
            if any(box[0] < q[1] + .1 and box[1] > q[0] - .1 and box[2] < q[3] and box[3] > q[2] for q in (*put, *clear)): continue
            put.append(box); s.panel([(a, b), (a + w, b), (a + w, b + h), (a, b + h)], kind + rng.choice(('Dark', 'Light', 'Light')), .05)

FOOT = -7.0
SILL_FRONT, NAVE, AISLE, EAVES, RIDGE = 6.0, 9.5, 14.5, 17.0, 23.5 # Front of the middle, half widths, heights
LOW, LEAN = 6.3, 9.2                                               # The roof of the aisles, from its eaves to the wall
CROSS_FRONT, CROSS_BACK, CROSS = -30.0, -51.0, 30.0                # The transept, and how far it reaches to either side
APSE = -60.0                                                      # Where the round end begins
stone, roof = Part('BasilicaStone'), Part('BasilicaRoof')
solid = [] # Simple shapes to bump into and stand on

# --- Towers, 8.2 m wide
def tower(cx):
    cy, side = SILL_FRONT + .6 - 4.1, math.copysign(1, cx)
    sq = lambda h, z: corners((cx - h, cx + h), (cy - h, cy + h), z)
    stone.block(sq(4.1, (FOOT, 19.0)), 'BluestoneMid')
    stone.block(sq(3.9, (19.0, 30.9)), 'BluestoneMid')
    stone.block(sq(3.75, (30.9, 37.6)), 'GraniteShade')
    stone.block(sq(4.4, (FOOT, .5)), 'GraniteShade', 'GraniteTrim')
    for z, h, out in ((4.6, .35, 4.28), (9.0, .4, 4.3), (19.0, .8, 4.65), (30.7, .5, 4.35)): stone.block(sq(out, (z, z + h)), 'GraniteTrim', bottom=True)
    stone.block(sq(4.15, (37.2, 37.7)), 'GraniteTrim', bottom=True)
    stone.block(sq(4.75, (37.7, 38.2)), 'GraniteTrim', bottom=True)
    for z0, z1, h, w, m in ((.5, 9.0, 4.1, 1.25, 'GraniteShade'), (9.4, 19.0, 4.1, 1.2, 'GranitePink'), (19.8, 30.7, 3.9, 1.15, 'GranitePink'), (31.2, 37.2, 3.75, 1.0, 'GraniteTrim')):
        for sx in (-1, 1): # Corners of dressed stone
            for sy in (-1, 1):
                e = h + .14; stone.box(sorted((cx + sx * e, cx + sx * (e - w))), sorted((cy + sy * e, cy + sy * (e - w))), (z0, z1), m)
    for out in ((0, 1), (side, 0), (0, -1), (-side, 0)):
        front, inside = out == (0, 1), out == (-side, 0)
        w = lambda h: Wall((cx + out[0] * h, cy + out[1] * h), out)
        a, b, c = w(4.1), w(3.9), w(3.75)
        if not inside and out != (0, -1):
            a.arch(0, 5.6, 1.1, 2.1, .4, sides=6)
            a.slab((-1.25, 1.25), (16.3, 16.9), (0, .22), 'GraniteTrim'); a.slab((-1.0, 1.0), (11.0, 16.3), (0, .14), 'GraniteTrim'); a.panel([(-.45, 11.4), (.45, 11.4), (.45, 16.1), (-.45, 16.1)], 'LeadedPane', .22)
            a.stones((-2.8, 2.8), (.6, 4.5), 'Bluestone', 9); a.stones((-2.8, 2.8), (9.5, 18.8), 'Bluestone', 22, [(-1.3, 1.3, 10.9, 17)])
            b.stones((-2.6, 2.6), (19.9, 25.2), 'Bluestone', 9, [(-1.6, 1.6, 20, 25.2)])
        if front or not inside: b.arch(0, 20.6, 1.7, 3.9, .45, sides=6, bars=3)
        b.slab((-2.75, 2.75), (25.3, 25.75), (0, .3), 'GraniteTrim')
        b.slab((-2.75, 2.75), (25.75, 30.7), (0, .06), 'GraniteShade')
        if front: b.clock(0, 28.25, 1.25)
        else: b.disc(0, 28.25, 1.15, .40, 'GraniteShade', 12)
        for u in (-1.28, 1.28): # Louvres of the bells
            c.arch(u, 32.0, 1.6, 4.1, .38, 'ClockBlack', sides=6, sill=False)
            for z in (32.3, 32.95, 33.6, 34.25, 34.9): c.panel([(u - .78, z), (u + .78, z), (u + .78, z + .22), (u - .78, z + .22)], 'GraniteShade', .17)
        c.slab((-2.7, 2.7), (31.5, 32.0), (0, .4), 'GraniteTrim')
    roof.block(sq(4.85, (38.2, 38.35)) + sq(3.6, (39.9,)), 'CopperDark', 'CopperRoof', True)
    roof.block(sq(3.6, (39.9,)) + sq(2.35, (40.7,)), 'CopperRoof')
    for sx, sy in ((0, 1), (0, -1), (1, 0), (-1, 0)): # Cresting
        e = Wall((cx + sx * 2.3, cy + sy * 2.3), (sx, sy))
        for z in (41.0, 41.5): e.slab((-2.34, 2.34), (z, z + .1), (-.08, 0), 'CopperDark', roof)
        for k in range(7):
            u = -2.25 + .75 * k; e.slab((u - .06, u + .06), (40.7, 41.95 if k % 2 == 0 else 41.7), (-.1, .02), 'CopperDark', roof)
    cross(cx, cy, 40.7, 3.6, .17, 'StatueMarble')
    solid.append(('tower', sq(4.2, (FOOT, 38.2)) + sq(2.4, (40.7,))))
def cross(x, y, z, h, t, m):
    stone.box((x - t, x + t), (y - t, y + t), (z, z + h), m); stone.box((x - h * .29, x + h * .29), (y - t * .9, y + t * .9), (z + h * .62, z + h * .62 + t * 2), m, bottom=True)
TOWER = 12.9
for x in (-TOWER, TOWER): tower(x)

# --- The front between the towers
half = TOWER - 4.1; F = SILL_FRONT
gable = lambda y, h, low, high, foot: [(x, yy, z) for yy in y for x, z in ((-h, foot), (h, foot), (-h, low), (h, low), (0, high))]
stone.block(gable((-2.4, F), half, 22.6, 27.6, FOOT), 'BluestoneMid')
solid.append(('front', gable((-2.4, F + .6), half, 22.6, 28.2, FOOT)))
front = Wall((0, F), (0, 1))
for s in (-1, 1): # The slopes of the gable
    stone.block([(s * x, y, z) for y in (-2.6, F + .45) for x, z in ((half, 22.5), (half, 23.1), (half - 1.4, 22.5), (half - 1.4, 23.1))], 'GraniteTrim', bottom=True)
    stone.block([(s * x, y, z) for y in (-2.6, F + .45) for x, z in ((half - 1.4, 22.5), (half - 1.4, 23.15), (0, 27.6), (0, 28.3))], 'GraniteTrim', bottom=True)
stone.box((-1.1, 1.1), (F - 1.6, F + .5), (27.4, 29.0), 'GraniteTrim'); stone.box((-1.35, 1.35), (F - 1.85, F + .7), (29.0, 29.35), 'GraniteTrim', bottom=True)
cross(0, F - .55, 29.35, 3.7, .22, 'GraniteShade')
front.disc(0, 23.2, 1.55, .5, 'BluestoneDark')
stone.box((-half, half), (F - .5, F + .5), (19.0, 19.7), 'GraniteTrim', bottom=True)
for u in (-3.55, 0, 3.55): front.arch(u, 10.6, 2.6, 6.0, .42, bars=4, sill=False, depth=.45)
for u in (-5.35, -1.775, 1.775, 5.35): # Columns
    front.slab((u - .24, u + .24), (10.6, 14.9), (.3, .75), 'GraniteShade'); front.slab((u - .38, u + .38), (14.9, 15.35), (0, .85), 'GraniteTrim')
front.slab((-6.1, 6.1), (10.0, 10.6), (0, .9), 'GraniteTrim')
front.stones((-half + .1, half - .1), (9.7, 18.9), 'Bluestone', 26, [(-6.2, 6.2, 9.6, 17.2)]); front.stones((-6.5, 6.5), (19.8, 24.0), 'Bluestone', 16, [(-2.2, 2.2, 21, 26)])
stone.box((-7.2, 7.2), (F - .5, F + .6), (FOOT, 8.7), 'GraniteShade'); stone.box((-7.6, 7.6), (F - .5, F + 1.0), (8.7, 9.35), 'GraniteTrim', bottom=True)
porch = Wall((0, F + .6), (0, 1))
for u in (-4.3, 0, 4.3):
    porch.arch(u, 0, 2.7, 6.0, .42, 'ClockBlack', sill=False, depth=.5)
    for s in (-1, 1):
        a, b = sorted((u + s * .05, u + s * 1.3)); porch.panel([(a, .05), (b, .05), (b, 4.1), (a, 4.1)], 'DoorRed', .18)
        for z, h in ((.4, 1.3), (2.1, 1.6)): porch.panel([(a + .25, z), (b - .25, z), (b - .25, z + h), (a + .25, z + h)], 'ClockBlack' if z > 2 else 'RubbleDark', .22)
    porch.panel([(u - 1.35, 4.1), (u + 1.35, 4.1), (u + 1.35, 4.4), (u - 1.35, 4.4)], 'GraniteTrim', .24)
for u in (-6.45, -2.15, 2.15, 6.45): porch.slab((u - .42, u + .42), (4.3, 4.75), (0, .62), 'GraniteTrim')

# --- Steps, down to wherever the ground is
RISE, RUN, STEPS, TOP = .3, .45, 12, F + 3.4
stone.box((-8.7, 8.7), (F, TOP), (FOOT, 0), 'GraniteShade', 'GraniteTrim')
for k in range(1, STEPS + 1): stone.box((-8.7, 8.7), (TOP + RUN * (k - 1), TOP + RUN * k), (FOOT, -RISE * k), 'GraniteShade', 'GraniteTrim')
solid.append(('steps', corners((-8.7, 8.7), (F, TOP), (FOOT, 0)) + corners((-8.7, 8.7), (TOP + RUN * STEPS,), (FOOT, -RISE * STEPS))))
def statue(x, y, z):
    ring = lambda h, a, b: [(x + a * math.cos(math.tau * k / 7), y + b * math.sin(math.tau * k / 7), z + h) for k in range(7)]
    for low, high in (((0, .62, .5), (1.5, .42, .36)), ((1.5, .42, .36), (2.25, .52, .34)), ((2.25, .52, .34), (2.6, .2, .18)), ((2.55, .17, .17), (2.8, .24, .24)), ((2.8, .24, .24), (3.1, .12, .12))): stone.block(ring(*low) + ring(*high), 'StatueMarble')
    stone.block([(x + a, y + b, z + c) for a in (-.3, .3) for b, c in ((.25, 1.7), (.52, 1.8), (.3, 2.05))], 'StatueMarble', bottom=True) # Folded arms
for x in (-7.75, 7.75):
    stone.box((x - .8, x + .8), (F + .9, F + 2.5), (0, 2.0), 'GraniteShade'); stone.box((x - .95, x + .95), (F + .75, F + 2.65), (2.0, 2.3), 'GraniteTrim', bottom=True)
    statue(x, F + 1.7, 2.3); solid.append(('statue', corners((x - .85, x + .85), (F + .85, F + 2.55), (0, 2.3)) + corners((x - .3, x + .3), (F + 1.4, F + 2.0), (5.2,))))

# --- Nave, transept and the round end behind it, of rough stone
arc = lambda r, z, n=8: [(r * math.cos(math.pi * k / n), APSE - r * math.sin(math.pi * k / n), z) for k in range(n + 1)]
stone.box((-NAVE, NAVE), (APSE, -1.5), (FOOT, EAVES), 'RubbleMid')
stone.box((-CROSS, CROSS), (CROSS_BACK, CROSS_FRONT), (FOOT, EAVES), 'RubbleMid')
stone.block(arc(NAVE, FOOT) + arc(NAVE, EAVES), 'RubbleMid')
o = .55 # Eaves
stone.box((-NAVE - .3, NAVE + .3), (APSE, -1.6), (EAVES - .7, EAVES), 'GraniteTrim', bottom=True)
stone.box((-CROSS - .3, CROSS + .3), (CROSS_BACK - .3, CROSS_FRONT + .3), (EAVES - .7, EAVES), 'GraniteTrim', bottom=True)
stone.block(arc(NAVE + .3, EAVES - .7) + arc(NAVE + .3, EAVES), 'GraniteTrim', bottom=True)
nave = [(x, y, z) for y in (APSE, -1.6) for x, z in ((-NAVE - o, EAVES), (NAVE + o, EAVES), (-NAVE - o, EAVES + .25), (NAVE + o, EAVES + .25), (0, RIDGE))]
mid = (CROSS_FRONT + CROSS_BACK) / 2
transept = corners((-CROSS - o, CROSS + o), (CROSS_BACK - o, CROSS_FRONT + o), (EAVES, EAVES + .25)) + [(-CROSS + 10, mid, RIDGE), (CROSS - 10, mid, RIDGE)]
end = arc(NAVE + o, EAVES) + arc(NAVE + o, EAVES + .25) + [(0, APSE, RIDGE)]
for pts in (nave, transept, end): roof.block(pts, 'CopperDark', 'CopperRoof', True)
solid += [('nave', corners((-NAVE, NAVE), (APSE, -1.5), (FOOT,)) + nave), ('transept', corners((-CROSS, CROSS), (CROSS_BACK, CROSS_FRONT), (FOOT,)) + transept), ('end', arc(NAVE, FOOT) + end)]

# Low aisles with a roof that leans on the walls, along the nave, before the transept and around the end
def aisle(name, wall, low, high):
    """wall: the outline on the ground. low and high: where the roof begins and ends"""
    stone.block([(*p, z) for p in wall for z in (FOOT, LOW)], 'RubbleMid')
    stone.block([(*p, z) for p in low for z in (LOW - .4, LOW)] + [(*p, z) for p in high for z in (LOW - .4, LOW)], 'GraniteTrim', bottom=True)
    top = [(*p, z) for p in low for z in (LOW, LOW + .2)] + [(*p, LOW) for p in high] + [(*p, LEAN) for p in high]
    roof.block(top, 'CopperDark', 'CopperRoof', True); solid.append((name, [(*p, FOOT) for p in wall] + top))
WALK = CROSS_FRONT + 5.0 # Front of the aisle before the transept
for s in (-1, 1):
    x0, x1, x2 = s * NAVE, s * AISLE, s * (AISLE + .4)
    for a, b in ((-1.7, CROSS_FRONT), (CROSS_BACK, APSE)): aisle('aisle', [(x0, a), (x1, a), (x1, b), (x0, b)], [(x2, a), (x2, b)], [(x0, a), (x0, b)])
    aisle('walk', [(x0, WALK), (s * CROSS, WALK), (s * CROSS, CROSS_FRONT), (x0, CROSS_FRONT)], [(x0, WALK + .4), (s * (CROSS + .4), WALK + .4)], [(x0, CROSS_FRONT), (s * (CROSS + .4), CROSS_FRONT)])
flat = lambda pts: [p[:2] for p in pts]
aisle('ambulatory', flat(arc(AISLE, 0)), flat(arc(AISLE + .4, 0)), flat(arc(NAVE, 0)))

# Windows and dressed stone of the sides
def low_window(w, u): w.slab((u - .85, u + .85), (2.0, 4.7), (0, .16), 'GraniteTrim'); w.panel([(u - .5, 2.35), (u + .5, 2.35), (u + .5, 4.35), (u - .5, 4.35)], 'LeadedPane', .24)
def quoin(x, y, sx, sy, z, w=1.3, e=.15): stone.box(sorted((x + sx * e, x - sx * w)), sorted((y + sy * e, y - sy * w)), z, 'GraniteTrim')
for s in (-1, 1):
    side = lambda x, y: Wall((s * x, y), (s, 0)) # u runs along the wall, away from y in one direction or the other
    for k in range(5): side(NAVE, -5.4 - 4.7 * k).arch(0, 10.3, 1.9, 5.0, .38, sides=6, bars=3)
    for k in range(5): low_window(side(AISLE, -5.0 - 4.6 * k), 0)
    ends = side(CROSS, mid); high = [(-6.4, .0), (0, 0), (6.4, 0)]
    for u, _ in high: ends.arch(u, 9.6, 2.3, 5.6, .42, bars=3); low_window(ends, u)
    ends.slab((-10.5, 10.5), (7.6, 8.0), (0, .2), 'GraniteTrim')
    ends.stones((-9, 9), (0, 7.5), 'Rubble', 22, [(u - 1, u + 1, 1.8, 4.9) for u, _ in high]); ends.stones((-9, 9), (8.1, 16.2), 'Rubble', 26, [(u - 1.8, u + 1.8, 9, 16) for u, _ in high])
    for y, f in ((CROSS_FRONT, 1), (CROSS_BACK, -1)):
        w = Wall((s * 21.5, y), (0, f)); w.arch(0, 9.9, 2.3, 5.4, .42, bars=3); w.stones((-6.8, 6.8), (LEAN + .1, 16.2), 'Rubble', 16, [(-1.8, 1.8, 9, 16)])
        quoin(s * CROSS, y, s, f, (FOOT, EAVES - .7))
    w = Wall((s * 22, WALK), (0, 1))
    for u in (-5, 0, 5): low_window(w, u)
    w.stones((-6.5, 6.5), (0, 5.8), 'Rubble', 14, [(u - 1, u + 1, 1.8, 4.9) for u in (-5, 0, 5)])
    quoin(s * CROSS, WALK, s, 1, (FOOT, LOW - .4), .9)
    w = Wall((s * 22, CROSS_BACK), (0, -1))
    for u in (-4, 4): low_window(w, u)
    n = side(NAVE, -14.5); n.stones((-10, 10), (LEAN + .1, 16.2), 'Rubble', 14, [(v - 1.4, v + 1.4, 9, 16) for v in (-9.4, -4.7, 0, 4.7, 9.4)] )
    side(AISLE, -13.5).stones((-11, 11), (0, 5.8), 'Rubble', 16, [(v - 1, v + 1, 1.8, 4.9) for v in (-9.2, -4.9, -4.3, -.3, .3, 4.3, 4.9, 9.2)])
    low_window(side(AISLE, (CROSS_BACK + APSE) / 2), 0); side(NAVE, (CROSS_BACK + APSE) / 2).arch(0, 10.3, 1.9, 5.0, .38, sides=6, bars=3)
for k in range(8): # The round end has flat sides
    a, b = V(arc(1, 0)[k]) - V((0, APSE, 0)), V(arc(1, 0)[k + 1]) - V((0, APSE, 0)); m = (a + b) / 2; out = m.normalized()
    low_window(Wall((m.x * AISLE, APSE + m.y * AISLE), out[:2]), 0)
    if k % 2: Wall((m.x * NAVE, APSE + m.y * NAVE), out[:2]).arch(0, 10.6, 1.7, 4.6, .35, sides=6, bars=3)

# --- One collection, with the exporter that the game's props have
col = bpy.data.collections.new('Basilica'); sc.collection.children.link(col)
shown = [p.done(col) for p in (stone, roof)]
for i, (name, pts) in enumerate(solid):
    me = bpy.data.meshes.new('hull_%s%d' % (name, i)); b = bmesh.new()
    for tri, n in hull(pts):
        if (tri[1] - tri[0]).cross(tri[2] - tri[0]).dot(n) < 0: tri.reverse()
        b.faces.new([b.verts.new(p) for p in tri])
    bmesh.ops.remove_doubles(b, verts=b.verts[:], dist=.001); b.to_mesh(me); b.free()
    h = bpy.data.objects.new(me.name, me); col.objects.link(h); h.display_type = 'WIRE'; h.hide_render = True; h.hide_set(True)
print('STAT Basilica triangles', [len(x.data.polygons) for x in shown], 'solid', len(solid), 'low', min(v.co.z for x in shown for v in x.data.vertices))
bpy.context.view_layer.active_layer_collection = bpy.context.view_layer.layer_collection.children['Basilica']
bpy.ops.collection.exporter_add(name='IO_FH_gltf2'); e = col.exporters[-1].export_properties
e.filepath = '//../../bin/models/basilica.glb'; e.export_format = 'GLB'; e.export_yup = True; e.export_apply = True
e.export_draco_mesh_compression_enable = False; e.export_animations = False
if 'export' in sys.argv:
    bpy.ops.wm.save_as_mainfile(filepath=ROOT + 'art/props/basilica.blend')
    bpy.ops.collection.export_all()

# --- Pictures
mat('Ground', (.10, .17, .04))
me = bpy.data.meshes.new('ground'); me.from_pydata([(-300, -300, 0), (300, -300, 0), (300, F, 0), (-300, F, 0), (300, F + 60, -9), (-300, F + 60, -9)], [], [(0, 1, 2, 3), (3, 2, 4, 5)]); me.materials.append(MATS['Ground']); sc.collection.objects.link(bpy.data.objects.new('ground', me))
su = bpy.data.lights.new('s', 'SUN'); su.energy = 3.6; su.angle = .02; so = bpy.data.objects.new('s', su); so.rotation_euler = (math.radians(50), 0, math.radians(145)); sc.collection.objects.link(so)
wd = bpy.data.worlds.new('w'); sc.world = wd; wd.use_nodes = True; wd.node_tree.nodes['Background'].inputs[0].default_value = (.45, .62, .9, 1); wd.node_tree.nodes['Background'].inputs[1].default_value = .8
cam = bpy.data.cameras.new('c'); co = bpy.data.objects.new('c', cam); sc.collection.objects.link(co); sc.camera = co; cam.clip_end = 2000
sc.render.engine = 'BLENDER_EEVEE'; sc.view_settings.view_transform = 'Standard'; sc.eevee.taa_render_samples = 16
def shot(name, at, frm, lens, w=1400, h=950):
    cam.lens = lens; co.location = frm; co.rotation_euler = (V(at) - V(frm)).to_track_quat('-Z', 'Y').to_euler()
    sc.render.resolution_x, sc.render.resolution_y = w, h; sc.render.filepath = ROOT + 'build/blender/basilica_' + name + '.png'; bpy.ops.render.render(write_still=True)
shot('front', (0, 0, 19), (0, 85, 3), 42)
shot('corner', (-6, -14, 16), (-52, 62, 6), 30)
shot('air', (0, -32, 10), (-85, 55, 65), 32)
shot('back', (0, -40, 10), (75, -120, 45), 34)
shot('doors', (0, 6, 5), (-9, 28, 1), 28)
