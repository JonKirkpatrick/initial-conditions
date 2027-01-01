"""Builds one landmark from its recipe, measures it and takes pictures of it. landmark.py runs this in Blender.

    blender -b --factory-startup --python tools/landmarks/build.py -- folder [pictures]

landmark.py has checked the recipe by now. It is only data: nothing in it is run. Z is up. x and y are those of the footprint,
whose middle is the origin, so the model stands right in the game once it is turned by `turned`.
"""
import json, math, os, random, sys
from mathutils import Vector as V
from mathutils.bvhtree import BVHTree
from mathutils.geometry import tessellate_polygon
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(HERE, '..', 'blender')); sys.dont_write_bytecode = True
ARGS = sys.argv[sys.argv.index('--') + 1:]; FOLDER = os.path.abspath(ARGS[0]) + '/'
import bpy, buildings
from buildings import MATS, ROOT, Part, Wall, corners, hull, mat, sc
RECIPE, ABOUT = (json.load(open(FOLDER + n)) for n in ('recipe.json', 'landmark.json'))
FOOT = -5.0  # How deep walls go, for sloping land
OUT = {'+x': (1, 0), '-x': (-1, 0), '+y': (0, 1), '-y': (0, -1)}
for m in json.load(open(ROOT + 'bin/building_materials.json')):
    mat(m['name'], m['colour'], m['roughness']); MATS[m['name']].node_tree.nodes['Principled BSDF'].inputs['Metallic'].default_value = m['metallic']

# ---- Faces, and all copies of them ----

class Shape(Part):
    """One entry of the recipe with its copies. Keeps what is needed to measure it"""
    def __init__(s, i, spec):
        super().__init__('Shape%d' % i); s.i, s.spec, s.body, s.solids, s.panes, s.detail = i, spec, [], [], [], False
        moves = [(0, 0), *map(tuple, spec.get('also', []))]; m = spec.get('mirror', {})
        s.copies = [lambda p, a=a, b=b: V((p[0] + a, p[1] + b, p[2])) for a, b in moves]
        if 'x' in m: s.copies += [lambda p, c=c: (lambda q: V((2 * m['x'] - q.x, q.y, q.z)))(c(p)) for c in list(s.copies)]
        if 'y' in m: s.copies += [lambda p, c=c: (lambda q: V((q.x, 2 * m['y'] - q.y, q.z)))(c(p)) for c in list(s.copies)]
    def face(s, pts, m, out):
        for c in s.copies:
            q = [c(p) for p in pts]; n = c(V(out)) - c(V((0, 0, 0))); super().face(q, m, n)
            if not s.detail: s.body.append((q, m, n.normalized()))
    def solid(s, pts): s.solids += [[c(p) for p in pts] for c in s.copies]

def deep(z): return FOOT if z <= .01 else z
def prism(s, ring, z, wall, top):
    """Upright walls around an outline that goes counter-clockwise, and its top. The underside only if it can be seen"""
    for a, b in zip(ring, ring[1:] + ring[:1]): s.face([(*a, z[0]), (*b, z[0]), (*b, z[1]), (*a, z[1])], wall, (b[1] - a[1], a[0] - b[0], 0))
    s.face([(*p, z[1]) for p in ring], top, (0, 0, 1))
    if z[0] > 0: s.face([(*p, z[0]) for p in ring], wall, (0, 0, -1))
def area(r): return sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(r, r[1:] + r[:1])) / 2
def convex(r):
    n = len(r); return all((r[i - 1][0] - r[i - 2][0]) * (r[i][1] - r[i - 1][1]) - (r[i - 1][1] - r[i - 2][1]) * (r[i][0] - r[i - 1][0]) >= -1e-6 for i in range(n))
def pieces(r): return [r] if convex(r) else [[r[i] for i in t] for t in tessellate_polygon([[V((*p, 0)) for p in r]])]

# ---- What is on walls ----

class Side:
    """A wall with its middle, half its length and what of it can be built on"""
    def __init__(s, middle, out, half, inside): s.wall = Wall(middle, out); s.half, s.inside = half, inside
def rim(shape, w, inner, outer, m, d):
    for i in range(len(inner)):
        a, b, c, e = inner[i], inner[(i + 1) % len(inner)], outer[(i + 1) % len(inner)], outer[i]
        if math.dist(a, b) + math.dist(c, e) < .01: continue
        out = V(((c[0] + e[0] - a[0] - b[0]) / 2, (c[1] + e[1] - a[1] - b[1]) / 2)); away = w.r * out.x + V((0, 0, out.y))
        shape.face([w.at(*a, d), w.at(*b, d), w.at(*c, d), w.at(*e, d)], m, w.n)
        shape.face([w.at(*e, 0), w.at(*c, 0), w.at(*c, d), w.at(*e, d)], m, away)
        if d > .1: shape.face([w.at(*a, .05), w.at(*b, .05), w.at(*b, d), w.at(*a, d)], m, -away)
def hole(kind, u, z, w, h, grow=0):
    """Its outline: counter-clockwise from the lower left. `grow` is for the outside of the frame"""
    r, low = w / 2 + grow, z - grow
    if kind == 'circle': return [(u + (w / 2 + grow) * math.cos(math.tau * k / 16), z + h / 2 + (h / 2 + grow) * math.sin(math.tau * k / 16)) for k in range(16)]
    if kind == 'round': s = max(z + h - w / 2, z); rise = z + h + grow - s; return [(u - r, low), (u + r, low)] + [(u + r * math.cos(math.pi * k / 8), s + rise * math.sin(math.pi * k / 8)) for k in range(9)]
    if kind == 'pointed':
        s = max(z + h - w * .87, z); rise = z + h + grow - s; half = [(1, 0), (.9, .38), (.62, .72), (0, 1)]
        return [(u - r, low), (u + r, low)] + [(u + r * a, s + rise * b) for a, b in half] + [(u - r * a, s + rise * b) for a, b in half[-2::-1]]
    return [(u - r, low), (u + r, low), (u + r, z + h + grow), (u - r, z + h + grow)]
def within(ring, u, z):
    hit = False
    for (a, b), (c, d) in zip(ring, ring[1:] + ring[:1]):
        if (b > z) != (d > z) and u < (c - a) * (z - b) / (d - b) + a: hit = not hit
    return hit
TROUBLE = []
def opening(shape, k, o, side, u, z, taken):
    w, (wide, high), kind = side.wall, o['size'], o.get('shape', 'flat'); inner = hole(kind, u, z, wide, high); d = o.get('out', .15)
    if not all(side.inside(a * .98 + u * .02, b * .98 + (z + high / 2) * .02) for a, b in inner): TROUBLE.append((shape.i, k, f"does not fit on its wall at {u:g}, z {z:g}. That wall reaches {side.half:.1f} m to either side of its middle"))
    box = (u - wide / 2, u + wide / 2, z, z + high)
    for other, j in taken:
        if min(box[1], other[1]) - max(box[0], other[0]) > .05 and min(box[3], other[3]) - max(box[2], other[2]) > .05: TROUBLE.append((shape.i, k, f"overlaps openings[{j}] of the same wall, at {u:g}, z {z:g}"))
    taken.append((box, k)); shape.detail = True
    shape.face([w.at(a, b, .06) for a, b in inner], o['pane'], w.n)
    shape.panes.append((k, w.at(u, z + high / 2, .35), V(w.n)))
    if 'frame' in o:
        grow = o.get('frame_width', .2); rim(shape, w, inner, hole(kind, u, z, wide, high, grow), o['frame'], d)
        if o.get('sill'): shape.block([w.at(a, b, c) for a in (u - wide / 2 - grow - .1, u + wide / 2 + grow + .1) for b in (z - grow - .18, z - grow + .02) for c in (0, d + .15)], o['frame'], bottom=True)
    up, level = o.get('bars', (0, 0)); bar = o.get('bar') or o.get('frame') or 'PaintWhite'; t = min(.045 + .008 * wide, .12)
    for i in range(1, up + 1):
        a = u - wide / 2 + wide * i / (up + 1); top = max(q for q in (z + high * n / 24 for n in range(25)) if q <= z + .01 or within(inner, a, q - .01))
        low = min(q for q in (z + high * n / 24 for n in range(25)) if kind != 'circle' or within(inner, a, q + .01) or q >= z + high - .01)
        if top > low: shape.face([w.at(a - t, low, .10), w.at(a + t, low, .10), w.at(a + t, top, .10), w.at(a - t, top, .10)], bar, w.n)
    for i in range(1, level + 1):
        b = z + high * i / (level + 1); reach = max((q for q in (wide / 2 * n / 24 for n in range(25)) if within(inner, u + q * .999 + 1e-4, b)), default=0)
        if reach: shape.face([w.at(u - reach, b - t, .11), w.at(u + reach, b - t, .11), w.at(u + reach, b + t, .11), w.at(u - reach, b + t, .11)], bar, w.n)
    if o.get('clock'):
        r = min(wide, high) / 2; mid = V((u, z + high / 2)); hand = lambda turns, a, b, t, d: (lambda f: (lambda g: shape.face([w.at(*(mid + f * q * r + g * e), d) for q, e in ((a, -t * r), (b, -t * r), (b, t * r), (a, t * r))], 'PaintBlack', w.n))(V((f.y, -f.x))))(V((math.sin(math.tau * turns), math.cos(math.tau * turns))))
        for h in range(12): hand(h / 12, .76, .94, .05, .09)
        hand(10.17 / 12, -.1, .5, .07, .12); hand(2 / 12, -.1, .8, .05, .13)
    shape.detail = False
def places(o):
    a = o['at']
    if isinstance(a, dict): return [a.get('middle', 0) + (i - (a['count'] - 1) / 2) * a['gap'] for i in range(a['count'])]
    return a if isinstance(a, list) else [a]
listed = lambda v: v if isinstance(v, list) else [v]
def dress(shape, sides, z):
    """Bands, corners, openings and patches, in this order. sides: by what the recipe calls them"""
    spec = shape.spec; rng = random.Random(shape.i); taken = {k: [] for k in sides}; shape.detail = True
    slab = lambda s, a, b, out, m: shape.block([s.wall.at(u, h, d) for u in a for h in b for d in (-.05, out)], m, bottom=True)
    for s in sides.values():
        for b in spec.get('bands', []): slab(s, (-s.half - b['out'] + .002, s.half + b['out'] - .002), (b['z'], b['z'] + b['height']), b['out'], b['material'])
        if c := spec.get('corners'):
            e = c.get('out', .12)
            for a in ((-s.half - e + .001, -s.half + c['width']), (s.half - c['width'], s.half + e - .001)): slab(s, a, (z[0], z[1] - .02), e, c['material'])
    for k, o in enumerate(spec.get('openings', [])):
        for on in listed(o['on']):
            if on not in sides: TROUBLE.append((shape.i, k, f"is on side {on}, and there are only {len(sides)}")); continue
            # `at` grows towards +x or +y, and for an outline towards the next corner. Walls count to the right as seen from outside
            s = sides[on]; flip = 1 if isinstance(on, int) or s.wall.r.x + s.wall.r.y > 0 else -1
            for u in places(o):
                for h in listed(o['z']): opening(shape, k, o, s, u * flip, h, taken[on])
    shape.detail = True
    for name, s in sides.items():
        if not spec.get('patches'): continue
        low = max(z[0], 0); put = [t[0] for t in taken[name]] + [(-999, 999, b['z'], b['z'] + b['height']) for b in spec.get('bands', [])]; edge = spec.get('corners', {}).get('width', 0) + .2
        count = min(int(2 * s.half * (z[1] - low) / 11), 40)
        for _ in range(count * 3):
            if count <= 0 or 2 * (s.half - edge) < 1.8 or z[1] - low < 1.5: break
            w, h = rng.uniform(.7, 1.5), .42; a = rng.uniform(-s.half + edge, s.half - edge - w); b = low + .2 + math.floor(rng.uniform(0, z[1] - low - h - .3) / h) * h
            if any(a < q[1] + .35 and a + w > q[0] - .35 and b < q[3] + .35 and b + h > q[2] - .35 for q in put): continue
            put.append((a, a + w, b, b + h)); count -= 1; shape.face([s.wall.at(*p, .04) for p in ((a, b), (a + w, b), (a + w, b + h), (a, b + h))], rng.choice(spec['patches']), s.wall.n)
    shape.detail = False

# ---- Shapes ----

def box(s, e):
    x0, x1, y0, y1 = e['box']; walls(s, e, [(x0, y0), (x1, y0), (x1, y1), (x0, y1)], ('-y', '+x', '+y', '-x'))
def outline(s, e):
    r = [tuple(p) for p in (ABOUT['footprint'] if e['outline'] == 'footprint' else e['outline'])]; names = list(range(len(r)))
    if area(r) < 0: r.reverse(); names = names[-2::-1] + [len(r) - 1]  # Side 0 still runs from the first corner to the second
    walls(s, e, r, names)
def walls(s, e, ring, names):
    z = (deep(e['z'][0]), e['z'][1]); prism(s, ring, z, e['wall'], e.get('top', e['wall']))
    for p in pieces(ring): s.solid([(*q, h) for q in p for h in z])
    sides = {}
    for name, a, b in zip(names, ring, ring[1:] + ring[:1]):
        half = math.dist(a, b) / 2; sides[name] = Side(((a[0] + b[0]) / 2, (a[1] + b[1]) / 2), (b[1] - a[1], a[0] - b[0]), half, lambda u, h, half=half: abs(u) <= half and e['z'][0] - .01 <= h <= z[1])
    dress(s, sides, z)
def profile(s, e):
    r = [tuple(p) for p in e['profile']]; r = r if area(r) > 0 else r[::-1]; c0, c1 = e['between']; along = e['along'] == 'x'
    r = [(a, deep(z)) for a, z in r]; at = (lambda a, z, c: (a, c, z)) if along else (lambda a, z, c: (c, a, z))
    for c, d in ((c0, -1), (c1, 1)): s.face([at(a, z, c) for a, z in r], e['wall'], at(0, 0, d))
    for (a, z), (b, y) in zip(r, r[1:] + r[:1]):
        if z == y == FOOT: continue
        n = (y - z, a - b); s.face([at(a, z, c0), at(b, y, c0), at(b, y, c1), at(a, z, c1)], e.get('top', e['wall']) if n[1] > .2 * math.hypot(*n) else e['wall'], at(*n, 0))
    for p in pieces(r): s.solid([at(*q, c) for q in p for c in (c0, c1)])
    sides = {}; mid = (min(a for a, _ in r) + max(a for a, _ in r)) / 2; half = max(a for a, _ in r) - mid
    for name in (('+y', '-y') if along else ('+x', '-x')):
        c = c1 if name[0] == '+' else c0; out = OUT[name]; w = Wall((mid, c) if along else (c, mid), out); way = w.r.x + w.r.y
        sides[name] = Side((mid, c) if along else (c, mid), out, half, lambda u, z, way=way: within(r, mid + u * way, z))
    dress(s, sides, (min(z for _, z in r), max(z for _, z in r)))
def roof(s, e):
    o = e.get('overhang', .4); x0, x1, y0, y1 = e['over']; z, h, kind, m = e['z'], e['height'], e['roof'], e['material']; X, Y = (x0 - o, x1 + o), (y0 - o, y1 + o); t = .2
    low = corners(X, Y, (z, z + t)); mx, my = (x0 + x1) / 2, (y0 + y1) / 2; along = e.get('ridge') == 'x'
    if kind == 'pyramid': pts = low + [(mx, my, z + h)]
    elif kind == 'shed':
        a = OUT[e['high']]; pts = low + [(x, y, z + h) for x in X for y in Y if (x - mx) * a[0] + (y - my) * a[1] > 0]
    elif kind == 'hip':
        half = (Y[1] - Y[0] if along else X[1] - X[0]) / 2; long = (X[1] - X[0] if along else Y[1] - Y[0]) / 2; q = max(long - half, 0)
        pts = low + [(mx + q * k, my, z + h) if along else (mx, my + q * k, z + h) for k in (-1, 1)]
    else:
        n = 10 if kind == 'barrel' else 2; C = Y if along else X; cut = [(C[0] + (C[1] - C[0]) * (.5 - .5 * math.cos(math.pi * k / n)), z + t + (h - t) * math.sin(math.pi * k / n)) for k in range(n + 1)]
        cut = [(C[0], z), (C[0], z + t)] + cut[1:-1] + [(C[1], z + t), (C[1], z)]; L = X if along else Y
        pts = [(l, c, q) if along else (c, l, q) for l in L for c, q in cut]
        if g := e.get('gable'):  # The wall under it, as wide as the building
            W, E = ((y0, y1), (x0, x1)) if along else ((x0, x1), (y0, y1)); k = (h - t) / (C[1] - C[0]) * 2
            for end, out in zip(E, (-1, 1)):
                face = [(W[0], z), (W[1], z)] + [(min(max(c, W[0]), W[1]), q - .12) for c, q in reversed(cut[1:-1]) if q - .12 > z]
                d = end + out * (o + .03); s.face([(d, c, q) if along else (c, d, q) for c, q in face], g, (out, 0, 0) if along else (0, out, 0))
    for tri, n in hull(pts): s.face(tri, m, n)
    s.solid(pts)
def round_(s, e):
    n = e.get('sides', 16); x, y = e['round']; turn = math.radians(e.get('turn', 0)) + math.pi / n
    R = [(deep(z) if i == 0 else z, r) for i, (z, r) in enumerate(e['rings'])]; at = lambda k, z, r: V((x + r * math.cos(turn + math.tau * k / n), y + r * math.sin(turn + math.tau * k / n), z))
    for (z0, a), (z1, b) in zip(R, R[1:]):
        for k in range(n):
            pts = [at(k, z0, a), at(k + 1, z0, a), at(k + 1, z1, b), at(k, z1, b)]; pts = pts[2:] + pts[:1] if a == 0 else pts[:3] if b == 0 else pts
            mid = turn + math.tau * (k + .5) / n; lie = (a - b) / max(math.hypot(a - b, z1 - z0), 1e-6); up = math.sqrt(max(1 - lie * lie, 0)) if z1 > z0 else 0
            s.face(pts, e['wall'], (math.cos(mid) * up, math.sin(mid) * up, lie))
    if R[-1][1] > 0: s.face([at(k, *R[-1]) for k in range(n)], e.get('top', e['wall']), (0, 0, 1))
    if R[0][1] > 0 and R[0][0] > 0: s.face([at(k, *R[0]) for k in range(n)], e['wall'], (0, 0, -1))
    step = max(n // 12, 1)
    for a, b in zip(R, R[1:]):
        if b[0] > a[0] and max(a[1], b[1]) > .3: s.solid([at(k, *q) for q in (a, b) for k in range(0, n, step)])
def columns(s, e):
    (ax, ay), (bx, by) = e['columns']; n, r, (z0, z1), sides = e['count'], e['radius'], e['z'], e.get('sides', 8); z0 = deep(z0)
    for i in range(n):
        t = i / (n - 1) if n > 1 else .5; x, y = ax + (bx - ax) * t, ay + (by - ay) * t; ring = lambda q, z: [V((x + q * math.cos(math.tau * (k + .5) / sides), y + q * math.sin(math.tau * (k + .5) / sides), z)) for k in range(sides)]
        cap = min(r * .9, (z1 - max(z0, 0)) * .1) if 'trim' in e else 0
        a, b = ring(r, max(z0, e['z'][0]) + cap if z0 > FOOT else z0), ring(r * .86, z1 - cap)
        for k in range(sides): s.face([a[k], a[(k + 1) % sides], b[(k + 1) % sides], b[k]], e['wall'], a[k] + a[(k + 1) % sides] - 2 * V((x, y, a[k].z)))
        if cap:
            q = r * 1.3; low = e['z'][0]
            for z in ((low, low + cap * .7), (z1 - cap, z1)): s.block(corners((x - q, x + q), (y - q, y + q), z), e['trim'], bottom=True)
            if z0 > FOOT: [s.face([a[k] - V((0, 0, cap * .3)), a[(k + 1) % sides] - V((0, 0, cap * .3)), a[(k + 1) % sides], a[k]], e['wall'], a[k] + a[(k + 1) % sides] - 2 * V((x, y, a[k].z))) for k in range(sides)]
        else: s.face(b, e['wall'], (0, 0, 1))
        s.solid(corners((x - r, x + r), (y - r, y + r), (z0, z1)))
def steps(s, e):
    x0, x1, y0, y1 = e['steps']; low, high = e['z']; n = e['count']; way = e['down']; X = way[1] == 'x'; a, b = (x0, x1) if X else (y0, y1); rise, run = (high - low) / n, (b - a) / n
    for k in range(n):  # Each reaches back under the ones above
        c = (a, a + run * (k + 1)) if way[0] == '+' else (b - run * (k + 1), b)
        s.box(*((c, (y0, y1)) if X else ((x0, x1), c)), (deep(low), high - rise * k), e['wall'], e.get('top', e['wall']))
    far, near = (b, a) if way[0] == '+' else (a, b); at = lambda c, d, z: (c, d, z) if X else (d, c, z); D = (y0, y1) if X else (x0, x1)
    s.solid([at(near, d, z) for d in D for z in (deep(low), high)] + [at(near + (far - near) / n, d, high) for d in D] + [at(far, d, z) for d in D for z in (deep(low), low + rise)])
def beam(s, e):
    a, b = map(V, e['beam']); d = (b - a).normalized(); u = d.cross(V((0, 0, 1))); u = (u if u.length > .01 else V((1, 0, 0))).normalized(); v = d.cross(u); t = e['thick'] / 2
    pts = [p + u * i * t + v * j * t for p in (a, b) for i in (-1, 1) for j in (-1, 1)]; s.block(pts, e['wall'], bottom=True)
    if t >= .15: s.solid(pts)
def cross(s, e):
    x, y, z = e['cross']; h = e['height']; t = h * .045; r = h * .29; wide = e['facing'][1] == 'y'; q = lambda a, d: ((x - a, x + a), (y - d, y + d)) if wide else ((x - d, x + d), (y - a, y + a))
    s.box(*q(t, t), (z - .1, z + h), e['wall']); s.box(*q(r, t * .9), (z + h * .6, z + h * .6 + 2 * t), e['wall'], bottom=True)
def statue(s, e):
    x, y, z = e['statue']; k = e['height'] / 3.1; f = V((*OUT[e['facing']], 0)); g = V((-f.y, f.x, 0)); o = V((x, y, z)); ring = lambda h, a, b: [o + (g * a * math.cos(math.tau * i / 7) + f * b * math.sin(math.tau * i / 7) + V((0, 0, h))) * k for i in range(7)]
    for a, b in (((0, .62, .5), (1.5, .42, .36)), ((1.5, .42, .36), (2.25, .52, .34)), ((2.25, .52, .34), (2.6, .2, .18)), ((2.55, .17, .17), (2.8, .24, .24)), ((2.8, .24, .24), (3.1, .12, .12))): s.block(ring(*a) + ring(*b), e['wall'])
    s.block([o + (g * a + f * b + V((0, 0, c))) * k for a in (-.3, .3) for b, c in ((.25, 1.7), (.52, 1.8), (.3, 2.05))], e['wall'], bottom=True)
    s.solid(ring(0, .6, .5) + ring(3.1, .2, .2))
BUILD = {'box': box, 'outline': outline, 'profile': profile, 'roof': roof, 'round': round_, 'columns': columns, 'steps': steps, 'beam': beam, 'cross': cross, 'statue': statue}

shapes = []
for i, e in enumerate(RECIPE['shapes']):
    s = Shape(i, e); s.kind = next(k for k in BUILD if k in e); BUILD[s.kind](s, e); shapes.append(s)

# ---- Measures ----

def tree(faces):
    pts, polys = [], []
    for q, _, _ in faces: polys.append(tuple(range(len(pts), len(pts) + len(q)))); pts += q
    return BVHTree.FromPolygons(pts, polys)
class Piece:
    def __init__(s, pts): s.planes = [(n, n.dot(t[0])) for t, n in hull(pts)]; s.low, s.high = min(p[2] for p in pts), max(p[2] for p in pts); s.pts = pts
    def has(s, p): return all(n.dot(p) < d - .01 for n, d in s.planes)
# Each copy of a shape has to touch something that in the end stands on the ground
parts = []
for s in shapes:
    n = len(s.copies); s.pieces = [Piece(p) for p in s.solids]
    for c in range(n): own = s.body[c::n]; parts.append((s, tree(own), min(p.z for f in own for p in f[0]), own[0][0][0], s.pieces[c::n]))
def touch(a, b): return bool(a[1].overlap(b[1])) or any(q.has(b[3]) for q in a[4]) or any(q.has(a[3]) for q in b[4])
held = [p for p in parts if p[2] <= .05]; rest = [p for p in parts if p[2] > .05]; new = held
while new and rest: new = [p for p in rest if any(touch(p, q) for q in new)]; rest = [p for p in rest if not any(p is q for q in new)]; held = held + new
loose = [{'shape': p[0].i, 'gap': min((q[1].find_nearest(v)[3] for q in held for f in p[0].body[:40] for v in f[0]), default=0)} for p in rest]
if not held: loose = [{'shape': 0, 'gap': min(p[2] for p in parts)}]

for s in shapes:  # Openings that something stands right in front of
    hidden = {}
    for k, p, n in s.panes:
        for at, out in [(c(p), 0) for c in s.copies]:
            by = next((o for o in shapes if o is not s and o.kind != 'columns' and any(q.has(at) for q in o.pieces)), None)
            hidden.setdefault(k, []).append(by)
    for k, all_ in hidden.items():
        if all(all_): o = all_[0]; TROUBLE.append((s.i, k, f"can't be seen: it is behind or inside shapes[{o.i}] ({o.spec.get('note') or o.kind})"))

flicker, planes = [], {}
for s in shapes:
    for q, m, n in s.body:
        if s.kind in ('statue', 'cross'): continue
        d = n.dot(q[0]); planes.setdefault((round(n.x, 2) + 0., round(n.y, 2) + 0., round(n.z, 2) + 0., round(d * 20)), []).append((s, q, m, n, d))
def inside_face(p, q, n): # Of a flat face with any outline
    a = max(range(3), key=lambda i: abs(n[i])); flat = lambda v: tuple(v[i] for i in range(3) if i != a); return within([flat(v) for v in q], *flat(p))
told = set()
for same in planes.values():
    for i, (s, q, m, n, d) in enumerate(same):
        for o, r, k, _, e in same[i + 1:]:
            if o is s or m == k or abs(d - e) > .015 or (s.i, o.i) in told: continue
            for one, two in ((q, r), (r, q)):
                mid = sum(one, V()) / len(one); hit = next((p for p in [mid] + [v.lerp(mid, .1) for v in one] if p.z > .05 and inside_face(p, two, n) and inside_face(p, one, n) and not any(x.has(p + n * .1) for o2 in shapes for x in o2.pieces)), None)
                if hit: told.add((s.i, o.i)); flicker.append((s.i, o.i, [round(v, 1) for v in hit])); break

foot = [tuple(p) for p in ABOUT['footprint']]; size = math.sqrt(area(foot)); step = max(size / 60, .4)
base = [[(p[0], p[1]) for p in q.pts] for s in shapes if s.kind in ('box', 'outline', 'profile', 'round') for q in s.pieces if q.low < 1.0 and q.high > 2.0]
def outline_of(pts):
    pts = sorted(set((round(x, 3), round(y, 3)) for x, y in pts)); turn = lambda o, a, b: (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]); ring = []
    for way in (pts, pts[::-1]):
        part = []
        for p in way:
            while len(part) > 1 and turn(part[-2], part[-1], p) <= 0: part.pop()
            part.append(p)
        ring += part[:-1]
    return ring
base = [outline_of(p) for p in base]; every = foot + [p for r in base for p in r]
grid = lambda i: [min(p[i] for p in every) + step * (k + .5) for k in range(int((max(p[i] for p in every) - min(p[i] for p in every)) / step) + 1)]
real = both = 0; lacks, extra = [], []
for x in grid(0):
    for y in grid(1):
        a, b = within(foot, x, y), any(within(r, x, y) for r in base); real += a; both += a and b
        if a and not b: lacks.append((x, y))
        if b and not a: extra.append((x, y))
def crowd(pts): return [round(v) for v in max(pts[::max(len(pts) // 60, 1)], key=lambda p: sum(math.dist(p, q) < size / 6 for q in pts))] if pts else None

col = bpy.data.collections.new('Landmark'); sc.collection.children.link(col); body = Part('Landmark'); counts = {}
for s in shapes: counts[s.i] = sum(len(f.verts) - 2 for f in s.bm.faces)
for s in shapes:
    for f in s.bm.faces: g = body.bm.faces.new([body.bm.verts.new(v.co) for v in f.verts]); g.material_index = body.slot(s.slots[f.material_index])
body.bm.normal_update()  # Or faces with a dent in their outline are cut up wrongly
model = body.done(col)
solids = [q for s in shapes for q in s.solids]
for i, pts in enumerate(solids):
    me = bpy.data.meshes.new('hull_%d' % i); b = buildings.bmesh.new()
    for tri, n in hull(pts):
        if (tri[1] - tri[0]).cross(tri[2] - tri[0]).dot(n) < 0: tri.reverse()
        b.faces.new([b.verts.new(p) for p in tri])
    buildings.bmesh.ops.remove_doubles(b, verts=b.verts[:], dist=.001); b.to_mesh(me); b.free(); h = bpy.data.objects.new(me.name, me); col.objects.link(h); h.hide_render = True
for o in bpy.data.objects: o.select_set(o.name in col.objects)
bpy.ops.export_scene.gltf(filepath=FOLDER + 'model.glb', export_format='GLB', use_selection=True, export_yup=True, export_apply=True, export_draco_mesh_compression_enable=False, export_animations=False)

top = max(v.co.z for v in model.data.vertices); views = []
measured = {'height': top, 'triangles': len(model.data.polygons), 'heaviest': sorted(counts.items(), key=lambda c: -c[1])[:3], 'solids': len(solids), 'loose': loose, 'openings': TROUBLE, 'flicker': flicker,
            'covers': both / max(real, 1), 'spills': len(extra) / max(real, 1), 'lacks': crowd(lacks), 'outside': crowd(extra), 'views': views}

# ---- Pictures ----

if 'pictures' in ARGS:
    mat('Ground', (.10, .17, .04)); mat('Mark', (.9, .03, .02)); me = bpy.data.meshes.new('ground'); R = 2000; me.from_pydata([(-R, -R, 0), (R, -R, 0), (R, R, 0), (-R, R, 0)], [], [(0, 1, 2, 3)]); me.materials.append(MATS['Ground']); sc.collection.objects.link(bpy.data.objects.new('ground', me))
    f = V((*OUT[RECIPE['front']], 0)); yaw = math.atan2(f.y, f.x)
    for n, power, a in (('Sun', 3.4, yaw + .75), ('Fill', .9, yaw + 3.6)):
        l = bpy.data.lights.new(n, 'SUN'); l.energy = power; l.use_shadow = n == 'Sun'; o = bpy.data.objects.new(n, l); o.rotation_euler = (-V((math.cos(a), math.sin(a), 1.0))).to_track_quat('-Z', 'Y').to_euler(); sc.collection.objects.link(o)
    wd = bpy.data.worlds.new('w'); sc.world = wd; wd.use_nodes = True; wd.node_tree.nodes['Background'].inputs[0].default_value = (.45, .62, .9, 1); wd.node_tree.nodes['Background'].inputs[1].default_value = .7
    cam = bpy.data.objects.new('c', bpy.data.cameras.new('c')); sc.collection.objects.link(cam); sc.camera = cam; cam.data.clip_end = 5000
    # On the processor: a game that is running has the graphics card, and both at once have hung its driver
    sc.render.engine = 'CYCLES'; sc.cycles.device = 'CPU'; sc.cycles.samples = 10; sc.cycles.use_denoising = False; sc.cycles.max_bounces = 2; sc.render.use_persistent_data = True; sc.view_settings.view_transform = 'Standard'
    sc.render.resolution_x, sc.render.resolution_y = 640, 480
    X, Y = ([p[i] for p in foot] + [v.co[i] for v in model.data.vertices] for i in (0, 1)); mid = V(((min(X) + max(X)) / 2, (min(Y) + max(Y)) / 2, top * .42)); reach = V((max(X) - min(X), max(Y) - min(Y), top)).length / 2
    def shot(text, frm, at, near=None):
        """near: how much of the width of the picture `reach` takes, or the whole model"""
        d = (V(at) - V(frm)).length; cam.location = frm; cam.rotation_euler = (V(at) - V(frm)).to_track_quat('-Z', 'Y').to_euler(); cam.data.angle = min(2 * math.atan((near or reach) * 1.12 / d), 2.0)
        name = f'view_{len(views)}.png'; sc.render.filepath = FOLDER + name; bpy.ops.render.render(write_still=True); views.append((name, text))
    def around(angle, up, far=3.2): a = yaw + math.radians(angle); return mid + V((math.cos(a) * far * reach, math.sin(a) * far * reach, up * reach))
    shot('from the front', around(0, .05), mid); shot('from the front and its left', around(-42, .35), mid); shot('from the front and its right', around(42, .35), mid)
    shot('from behind', around(150, .5), mid); shot('from the air', around(-35, 2.6), mid)
    for a, b in zip(foot, foot[1:] + foot[:1]):  # The real outline, drawn over it
        c, e = V((*a, top + 1)), V((*b, top + 1)); g = (e - c).normalized().cross(V((0, 0, 1))) * size * .006; me = bpy.data.meshes.new('mark'); me.from_pydata([c - g, e - g, e + g, c + g], [], [(0, 1, 2, 3)]); me.materials.append(MATS['Mark']); o = bpy.data.objects.new('mark', me); sc.collection.objects.link(o); o.visible_shadow = False
    cam.data.type = 'ORTHO'; cam.data.ortho_scale = max(max(X) - min(X), (max(Y) - min(Y)) * 4 / 3) * 1.12; cam.location = (mid.x, mid.y, top + 50); cam.rotation_euler = (0, 0, 0)
    sc.render.filepath = FOLDER + 'view_5.png'; bpy.ops.render.render(write_still=True); views.append(('view_5.png', 'straight from above, x to the right and y up. Red: the real outline')); cam.data.type = 'PERSP'
    for o in list(sc.collection.objects):
        if o.name.startswith('mark'): o.hide_render = True
    # From where some of the photos were taken, as the same view is the easiest to compare
    try: photos = json.load(open(FOLDER + 'photos.json'))
    except FileNotFoundError: photos = []
    chosen = [p for p in photos if p.get('chosen', True) and 'from' in p and .6 * size < math.hypot(*p['from']) < 300 and not within(foot, *p['from'])]; spots = []
    for p in chosen:
        if len(spots) < 3 and all(math.dist(p['from'], q) > 12 for q in spots): spots.append(p['from']); shot(f"from where photo {int(p['file'][:2])} was taken", (*p['from'], 2.2), (mid.x, mid.y, top * .45))
json.dump(measured, open(FOLDER + 'measured.json', 'w'), indent=1)
