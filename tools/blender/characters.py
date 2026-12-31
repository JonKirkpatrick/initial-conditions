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
ROUGH={'blue':.48,'bluedark':.48,'white':.40,'red':.42,'reddark':.48,'spotpale':.40,'spot':.50,'jade':.40,'jadedark':.48,'jadelight':.40,'wing':.30}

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

def athlete(name,who,main,dark,pale,skin,head,eye):
    """Everything they have in common. head adds what is on it, and eye says how high the eyes are, as a share of the body"""
    s=art.spec('d',who); c=Character(name); r=s['r']; C=V((0,0,s['z']))
    hip,sh=V(s['hip']),V(s['shoulder']); down=lambda p,l:V((p.x,p.y,p.z-l)); flip=lambda p,k:V((p.x*k,p.y,p.z))
    knee=down(hip,s['leg'][0]); ankle=down(knee,s['leg'][1]); elbow=down(sh,s['arm'][0]); wrist=down(elbow,s['arm'][1])
    art.eyes=lambda *a,**k:None # The game's own
    c.part('Body',C,lambda:art.ell(C,(r,r,r),skin))
    head(c,s,C)
    c.both('Arm',sh,lambda k:art.tube([flip(sh,k),flip(elbow,k)],[.038,.034],skin))
    def fore(k):
        w=flip(wrist,k); art.tube([flip(elbow,k),w],[.034,.033],skin)
        for x,m in((-.012,pale),(.014,main),(.040,pale)): art.ringof(w+V((0,0,x)),.035,.0155,m)
    c.both('Fore',elbow,fore)
    for part,curl in(('Hand',.35),('Fist',1.0)):
        c.both(part,wrist,lambda k,curl=curl:art.hand(flip(wrist,k),(0,0,-1),(-k,0,0),k,s['hs'],main,curl),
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
    c.empty('eye',(r*.3333,r*.80,s['z']+eye*r)); return c

def yaro():
    def crest(c,s,C):
        def hair(flat):
            def go(): art.figure.pose=dict(flat=flat); art.body('d','Yaro',s,Matrix.Identity(4),(0,1,0),(0,0)); art.PARTS[:]=[p for p in art.PARTS if p[2]!='yellow']
            return go
        c.part('Hair',C,hair(False)); c.part('HairFlat',C,hair(True))
    return athlete('Yaro','Yaro','blue','bluedark','white','yellow',crest,.05)

def tomosuke():
    def cap(c,s,C):
        # It lies on its side in the model, with its top to the right: the game can stretch a part along that axis only
        r=s['r']; at=C+V((0,-.08*r,.44*r)); a,b=1.34*r,1.16*r; side=Matrix.Translation(at)@Matrix.Rotation(math.pi/2,4,'Y')@Matrix.Translation(-at)
        def simple():
            def go():
                art.lathe([(a*math.cos(t),b*math.sin(t)) for t in(1.57,1.1,.6,.0)]+[(a*.90,-b*.13)],['red']*4,sides=14); art.lathe([(a*.91,-b*.13),(a*.30,b*.05)],['gill'],sides=14)
                for x,z,g in art.SPOTS: x,z=math.radians(x),math.radians(z); art.patch((0,0,0),(a,a,b),(math.sin(x)*math.cos(z),math.cos(x)*math.cos(z),math.sin(z)),15*g,'spot',1.02,above=0)
            art.moved(side@Matrix.Translation(at)@Matrix.Rotation(math.radians(4),4,'X'),go)
        c.part('Cap',at,lambda:art.moved(side,lambda:art.capof(at,a,b,'red',art.SPOTS,'spot','gill',tilt=4)),simple)
    return athlete('Tomosuke','Tomo','red','reddark','spotpale','cream',cap,-.04)

def ojo():
    def shell(c,s,C):
        # wingcases() draws a half with 5 shapes, and behind it 5 for each of two wings if they are spread. The left one comes first
        r=s['r']; w=V((0,-.80,.60)); top=V((0,.60,.80))
        def only(k,wide,first,last,feelers=False):
            art.PARTS=[]; art.wingcases(C,r,wide); n=15 if wide else 5; at=(0 if k<0 else n)
            art.PARTS[:]=art.PARTS[2*n:][(0 if k<0 else 2):][:2] if feelers else art.PARTS[at+first:at+last]
        def wings(k):
            only(k,1,5,15)
            for i,(v,f,m,sm) in enumerate(art.PARTS):
                if m!='wing': continue
                # A sheet with two sides
                n=len(v); up=(v[1]-v[0]).cross(v[n//3]-v[0]).normalized()*.0025
                art.PARTS[i]=([p+up for p in v]+[p-up for p in v],f+[[q+n for q in t[::-1]] for t in f]+[[j,1+j%(n-1),n+1+j%(n-1),n+j] for j in range(1,n)],m,sm)
        def simple(k): wings(k); art.PARTS[:]=[p for p in art.PARTS if p[2]=='wing']
        c.both('Case',C+(top*.86+w*.48+V((.16,0,0)))*r,lambda k:only(k,0,0,5))
        c.both('Wing',C+(w*.92+top*.30+V((.20,0,0)))*r,wings,simple)
        c.both('Feeler',C+V((.20,.46,.86))*r,lambda k:only(k,0,0,0,True))
    return athlete('Ojo','Ojo','jade','jadedark','white','yellow',shell,.05)

bpy.ops.wm.read_factory_settings(use_empty=True)
CAST=[yaro(),tomosuke(),ojo()]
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
