"""Makes the characters that are models with arms and legs: art/props/characters.blend, and bin/models/<name>.glb for each.

    blender -b --factory-startup --python tools/blender/characters.py               only says how big they are
    blender -b --factory-startup --python tools/blender/characters.py -- export     writes the models and the .blend

Forward is +Y. Metres. Their shapes and colours come from character_concepts.py, where they were drawn first. Each is made
of rigid parts that turn about their own joints. At rest it stands with arms and legs straight down; src/environment/Figure.cpp
poses it. Parts whose names start with mid_ are the simpler version for the distance. The game draws the eyes.
"""
import bpy, bmesh, os, sys, math
from mathutils import Vector as V, Matrix
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); sys.dont_write_bytecode=True
import character_concepts as art
ROOT=art.ROOT
ROUGH={'blue':.48,'bluedark':.48,'white':.40}

def material(name,colour):
    n=name+colour.capitalize()
    if n in bpy.data.materials: return bpy.data.materials[n]
    m=bpy.data.materials.new(n); m.use_nodes=True; b=m.node_tree.nodes['Principled BSDF']; b.inputs['Base Color'].default_value=(*art.lin(art.COL[colour]),1)
    b.inputs['Roughness'].default_value=ROUGH.get(colour,.62); b.inputs['Metallic'].default_value=0; return m

class Character:
    def __init__(s,name):
        s.name=name; s.c=bpy.data.collections.new(name); bpy.context.scene.collection.children.link(s.c); s.count={0:0,1:0}
    def part(s,name,at,build,simple=None):
        """build adds shapes with the functions of character_concepts, where they are on the whole character"""
        for mid in(0,1):
            art.PARTS=[]; art.FLAT=False; art.LOW=2 if mid else 1; (simple if mid and simple else build)()
            vs,fs,ms,slots=[],[],[],[]
            for v,f,m,_ in art.PARTS:
                k=len(vs); vs+=[p-V(at) for p in v]
                if m not in slots: slots.append(m)
                for q in f: fs.append([i+k for i in q]); ms.append(slots.index(m))
            me=bpy.data.meshes.new(name); me.from_pydata(vs,[],fs)
            for m in slots: me.materials.append(material(s.name,m))
            me.polygons.foreach_set('material_index',ms); me.polygons.foreach_set('use_smooth',[True]*len(fs))
            b=bmesh.new(); b.from_mesh(me); bmesh.ops.remove_doubles(b,verts=b.verts,dist=1e-5); bmesh.ops.recalc_face_normals(b,faces=b.faces); bmesh.ops.triangulate(b,faces=b.faces); b.to_mesh(me); b.free()
            o=bpy.data.objects.new(s.name+('_mid_' if mid else '_')+name,me); o.location=at; o['part']=('mid_' if mid else '')+name; s.c.objects.link(o); s.count[mid]+=len(me.polygons)
            if mid: o.hide_render=True; o.hide_set(True)
    def both(s,name,at,build,simple=None):
        for side,k in(('R',1),('L',-1)): s.part(name+side,(at[0]*k,at[1],at[2]),lambda:build(k),simple and (lambda:simple(k)))
    def empty(s,name,at):
        e=bpy.data.objects.new(s.name+'_'+name,None); e['part']=name; e.location=at; e.empty_display_size=.05; s.c.objects.link(e)

def yaro():
    s=art.spec('d','Yaro'); c=Character('Yaro'); r=s['r']; C=V((0,0,s['z'])); main,dark,pale,skin='blue','bluedark','white','yellow'
    hip,sh=V(s['hip']),V(s['shoulder']); down=lambda p,l:V((p.x,p.y,p.z-l)); flip=lambda p,k:V((p.x*k,p.y,p.z))
    knee=down(hip,s['leg'][0]); ankle=down(knee,s['leg'][1]); elbow=down(sh,s['arm'][0]); wrist=down(elbow,s['arm'][1])
    art.eyes=lambda *a,**k:None # The game's own
    along=lambda q,d:C+V((0,math.sin(q),math.cos(q)))*d
    c.part('Body',C,lambda:art.ell(C,(r,r,r),skin))
    def hair(flat):
        def go(): art.figure.pose=dict(flat=flat); art.body('d','Yaro',s,Matrix.Identity(4),(0,1,0),(0,0)); art.PARTS[:]=[p for p in art.PARTS if p[2]!=skin]
        return go
    c.part('Hair',C,hair(False)); c.part('HairFlat',C,hair(True))
    c.both('Arm',sh,lambda k:art.tube([flip(sh,k),flip(elbow,k)],[.038,.034],skin))
    def fore(k):
        w=flip(wrist,k); art.tube([flip(elbow,k),w],[.034,.033],skin)
        for x,m in((-.012,pale),(.014,main),(.040,pale)): art.ringof(w+V((0,0,x)),.035,.0155,m)
    c.both('Fore',elbow,fore)
    for name,curl in(('Hand',.35),('Fist',1.0)):
        c.both(name,wrist,lambda k,curl=curl:art.hand(flip(wrist,k),(0,0,-1),(-k,0,0),k,s['hs'],main,curl),
               lambda k:art.ell(flip(wrist,k)-V((0,0,.075)),(.045,.062,.080),main))
    c.both('Thigh',hip,lambda k:art.tube([flip(hip,k),flip(knee,k)],[.047,.042],skin))
    c.both('Shin',knee,lambda k:art.tube([flip(knee,k),flip(ankle,k)],[.042,.040],skin))
    def pad(k): n=flip(knee,k); art.ell(n+V((0,.026,0)),(.047,.054,.030),main,art.turn((0,1,0),(0,0,-1))); art.ringof(n,.042,.011,dark)
    c.both('Pad',knee,pad)
    def foot(k):
        a=flip(ankle,k); S=s['fs']; art.boot(a,(0,1,0),(0,0,1),S,main,sole=pale,shaft=.040,cuff=pale,toe=pale)
        if art.LOW<2:
            for x in(.052,.080): p=a+V((0,x,.040-.32*(x-.045)))*S; art.tube([p+V((-.030,0,-.010))*S,p,p+V((.030,0,-.010))*S],[.0075*S]*3,pale)
    c.both('Foot',ankle,foot)
    c.empty('eye',(r*.3333,r*.80,s['z']+.05*r)); return c

bpy.ops.wm.read_factory_settings(use_empty=True)
CAST=[yaro()]
bpy.context.view_layer.update()
for c in CAST:
    pts=[o.matrix_world@v.co for o in c.c.objects if o.type=='MESH' for v in o.data.vertices]
    print('STAT',c.name,c.count[0],'triangles, from afar',c.count[1],'low %.3f high %.3f'%(min(p.z for p in pts),max(p.z for p in pts)))
if 'export' in sys.argv:
    for c in CAST:
        for o in c.c.objects: o['was']=o.name; o.name=o['part']
        bpy.ops.object.select_all(action='DESELECT')
        for o in c.c.objects: o.hide_set(False); o.select_set(True)
        bpy.ops.export_scene.gltf(filepath=ROOT+'bin/models/%s.glb'%c.name.lower(),export_format='GLB',use_selection=True,export_yup=True,export_apply=True,export_draco_mesh_compression_enable=False,export_animations=False)
        for o in c.c.objects: o.name=o['was']; o.hide_set('_mid_' in o.name)
    bpy.ops.wm.save_as_mainfile(filepath=ROOT+'art/props/characters.blend')
