"""What the scripts of the buildings share: materials, walls and what is on them, the export and pictures.

Buildings face +Y, and Z is up. See tools/README.md.
"""
import bpy, bmesh, math, os, random, sys
from mathutils import Vector as V

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))) + '/'
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
sc.unit_settings.system = 'METRIC'
rng = random.Random()  # Every building seeds it, so that it always comes out the same

MATS = {}
def mat(name, colour, rough=.9):
    m = bpy.data.materials.new(name); m.use_nodes = True; m.diffuse_color = (*colour, 1)
    b = m.node_tree.nodes['Principled BSDF']
    b.inputs['Base Color'].default_value = (*colour, 1); b.inputs['Roughness'].default_value = rough; b.inputs['Metallic'].default_value = 0
    MATS[name] = m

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
    part = None # What new walls belong to
    def __init__(s, at, out): s.o = V((*at, 0)); s.n = V((*out, 0)).normalized(); s.r = V((-s.n.y, s.n.x, 0))
    def at(s, u, z, d=0): return s.o + s.r * u + s.n * d + V((0, 0, z))
    def panel(s, pts, m, d): s.part.face([s.at(u, z, d) for u, z in pts], m, s.n)
    def slab(s, u, z, d, m, part=None): (part or s.part).block([s.at(a, b, c) for a in u for b in z for c in d], m, bottom=True)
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
            s.part.face([s.at(*c, 0), s.at(*c, depth), s.at(*d, depth), s.at(*d, 0)], m, away)
            s.part.face([s.at(*a, 0), s.at(*a, depth), s.at(*b, depth), s.at(*b, 0)], m, -away)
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

def finish(name, file, parts, solid):
    """Puts a building in a collection with the exporter that the game's props have. `solid`: names and points of convex shapes"""
    col = bpy.data.collections.new(name); sc.collection.children.link(col)
    shown = [p.done(col) for p in parts]
    for i, (kind, pts) in enumerate(solid):
        me = bpy.data.meshes.new('hull_%s%d' % (kind, i)); b = bmesh.new()
        for tri, n in hull(pts):
            if (tri[1] - tri[0]).cross(tri[2] - tri[0]).dot(n) < 0: tri.reverse()
            b.faces.new([b.verts.new(p) for p in tri])
        bmesh.ops.remove_doubles(b, verts=b.verts[:], dist=.001); b.to_mesh(me); b.free()
        h = bpy.data.objects.new(me.name, me); col.objects.link(h); h.display_type = 'WIRE'; h.hide_render = True; h.hide_set(True)
    print('STAT', name, 'triangles', [len(x.data.polygons) for x in shown], 'solid', len(solid), 'low', min(v.co.z for x in shown for v in x.data.vertices))
    bpy.context.view_layer.active_layer_collection = bpy.context.view_layer.layer_collection.children[name]
    bpy.ops.collection.exporter_add(name='IO_FH_gltf2'); e = col.exporters[-1].export_properties
    e.filepath = '//../../bin/models/' + file + '.glb'; e.export_format = 'GLB'; e.export_yup = True; e.export_apply = True
    e.export_draco_mesh_compression_enable = False; e.export_animations = False
    if 'export' in sys.argv:
        bpy.ops.wm.save_as_mainfile(filepath=ROOT + 'art/props/' + file + '.blend')
        bpy.ops.collection.export_all()

def stage(ground):
    """A sun, a sky and a camera. `ground`: four corners of each piece of land"""
    mat('Ground', (.10, .17, .04))
    me = bpy.data.meshes.new('ground'); me.from_pydata([p for q in ground for p in q], [], [tuple(range(4 * i, 4 * i + 4)) for i in range(len(ground))]); me.materials.append(MATS['Ground']); sc.collection.objects.link(bpy.data.objects.new('ground', me))
    su = bpy.data.lights.new('s', 'SUN'); su.energy = 3.6; su.angle = .02; so = bpy.data.objects.new('s', su); so.rotation_euler = (math.radians(50), 0, math.radians(145)); sc.collection.objects.link(so)
    wd = bpy.data.worlds.new('w'); sc.world = wd; wd.use_nodes = True; wd.node_tree.nodes['Background'].inputs[0].default_value = (.45, .62, .9, 1); wd.node_tree.nodes['Background'].inputs[1].default_value = .8
    cam = bpy.data.cameras.new('c'); co = bpy.data.objects.new('c', cam); sc.collection.objects.link(co); sc.camera = co; cam.clip_end = 2000
    sc.render.engine = 'BLENDER_EEVEE'; sc.view_settings.view_transform = 'Standard'; sc.eevee.taa_render_samples = 16

def shot(name, at, frm, lens, w=1400, h=950):
    co = sc.camera; co.data.lens = lens; co.location = frm; co.rotation_euler = (V(at) - V(frm)).to_track_quat('-Z', 'Y').to_euler()
    sc.render.resolution_x, sc.render.resolution_y = w, h; sc.render.filepath = ROOT + 'build/blender/' + name + '.png'; bpy.ops.render.render(write_still=True)
