"""Models the trees, fresh from this script: art/props/trees.blend and bin/models. See tools/README.md."""
import bpy, bmesh, math, os, random, sys
from mathutils import Vector as V, Matrix, Quaternion, noise
ROOT=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))+'/'
bpy.ops.wm.read_factory_settings(use_empty=True)
sc=bpy.context.scene; sc.unit_settings.system='METRIC'
MATS={}
def mat(n,c,r=.85):
    m=bpy.data.materials.new(n); m.use_nodes=True; m.diffuse_color=(*c,1)
    b=m.node_tree.nodes['Principled BSDF']; b.inputs['Base Color'].default_value=(*c,1); b.inputs['Roughness'].default_value=r; b.inputs['Metallic'].default_value=0
    MATS[n]=m
for n,c in {'BarkPine':(.150,.062,.034),'BarkChestnut':(.095,.060,.042),'BarkOak':(.088,.058,.036),'BarkMaple':(.120,.092,.072),'BarkRowan':(.150,.125,.100),
 'BarkBirch':(.720,.690,.620),'BarkBirchDark':(.035,.030,.028),
 'PineDark':(.012,.070,.050),'PineMid':(.028,.135,.080),'PineLight':(.065,.215,.105),
 'BarkFir':(.135,.118,.105),'FirDark':(.010,.055,.028),'FirMid':(.026,.125,.050),'FirLight':(.075,.240,.085),'FirCone':(.095,.045,.140),
 'ChestnutDark':(.014,.070,.012),'ChestnutMid':(.034,.140,.020),'ChestnutLight':(.085,.250,.035),
 'OakDark':(.030,.066,.012),'OakMid':(.075,.135,.020),'OakLight':(.165,.235,.038),
 'MapleDark':(.022,.090,.012),'MapleMid':(.060,.190,.020),'MapleLight':(.140,.330,.035),
 'RowanDark':(.022,.080,.028),'RowanMid':(.055,.160,.048),'RowanLight':(.120,.270,.080),
 'BirchDark':(.060,.130,.020),'BirchMid':(.140,.260,.035),'BirchLight':(.280,.420,.070),
 'PineCone':(.190,.085,.035),'ConkerHusk':(.200,.330,.045),'Acorn':(.330,.165,.040),'AcornCap':(.100,.055,.028),
 'MapleKey':(.420,.230,.070),'RowanBerry':(.720,.070,.012),'Catkin':(.330,.230,.060)}.items(): mat(n,c,.93 if 'Bark' in n else .85)
mat('Conker',(.130,.028,.010),.3)

DET=0
class Part:
    def __init__(s,name,mute=False): s.bm=bmesh.new(); s.name=name; s.slots=[]; s.mute=mute
    def slot(s,m):
        if m not in s.slots: s.slots.append(m)
        return s.slots.index(m)
    def face(s,pts,m):
        if s.mute: return
        f=s.bm.faces.new([s.bm.verts.new(p) for p in pts]); f.material_index=s.slot(m); return f
    def tube(s,pts,rad,m,sides=6,cap=True,twist=0,pick=None):
        if s.mute: return
        if DET: sides=min(sides,5 if DET==1 else 3)
        if DET==2 and 4<V(pts[-1]).z<7 and m!='BarkBirch' and V(pts[0]).z<0: pts=[*pts[:-1],V(pts[-1])+V((0,0,2.6))]
        if DET==2 and rad[0]>.15 and 1.2<V(pts[-1]).z<3: pts=[*pts[:-1],V(pts[-1])+V((0,0,.9))] # Into the crown, which has no branches
        if DET==1 and len(pts)>10: sides=3
        if DET==2 and len(pts)>3: i=len(pts)//2; pts=[pts[0],pts[i],pts[-1]]; rad=[rad[0],rad[i],rad[-1]]; pick=None
        pts=[V(p) for p in pts]; rings=[]
        d=pts[1]-pts[0]; side=V((1,0,0)) if abs(d.x)<.8*d.length else V((0,0,1))
        for i,p in enumerate(pts):
            d=(pts[min(i+1,len(pts)-1)]-pts[max(i-1,0)]).normalized()
            side=(side-d*side.dot(d)).normalized(); up=d.cross(side)
            rings.append([s.bm.verts.new(p+(side*math.cos(a)+up*math.sin(a))*rad[i]) for a in [math.tau*k/sides+twist*i for k in range(sides)]])
        for i in range(len(rings)-1):
            for k in range(sides):
                f=s.bm.faces.new((rings[i][k],rings[i][(k+1)%sides],rings[i+1][(k+1)%sides],rings[i+1][k])); f.material_index=s.slot(pick(i,k) if pick else m)
        if cap:
            f=s.bm.faces.new(rings[-1]); f.material_index=s.slot(m)
    def done(s,col):
        me=bpy.data.meshes.new(s.name); bmesh.ops.triangulate(s.bm,faces=s.bm.faces[:]); s.bm.to_mesh(me); s.bm.free()
        for n in s.slots: me.materials.append(MATS[n])
        o=bpy.data.objects.new(s.name,me); col.objects.link(o); return o

def ico(sub):
    b=bmesh.new(); bmesh.ops.create_icosphere(b,subdivisions=sub,radius=1); v=[x.co.copy() for x in b.verts]; b.verts.index_update(); f=[[x.index for x in g.verts] for g in b.faces]; b.free(); return v,f
ICO={k:ico(k) for k in (1,2,3)}
class Crown:
    """Lumps of leaves. What is inside another lump is left out."""
    def __init__(s,lumps,rng,rough=.16,sub=2):
        s.l=[]; v,f=ICO[1 if DET==2 else sub]; big=1.12 if DET==2 else 1
        for c,r in lumps:
            c=V(c); r=V((r,r,r*.85) if not hasattr(r,'__len__') else r); off=V([rng.uniform(-50,50) for _ in range(3)]); rot=Quaternion(V((rng.random(),rng.random(),rng.random())).normalized(),rng.uniform(0,6))
            p=[]
            for x in v:
                x=rot@x; k=big*(1+rough*2*noise.noise(x*1.6+off)); p.append(c+V((x.x*r.x,x.y*r.y,x.z*r.z))*k)
            s.l.append((c,r,p,f))
        s.low=min(q.z for _,_,p,_ in s.l for q in p); s.top=max(q.z for _,_,p,_ in s.l for q in p)
    def inside(s,q,skip,k=.8): return any(i!=skip and V(((q-c).x/r.x,(q-c).y/r.y,(q-c).z/r.z)).length<k for i,(c,r,_,_) in enumerate(s.l))
    def faces(s):
        for i,(c,r,p,f) in enumerate(s.l):
            for g in f:
                t=[p[k] for k in g]; m=(t[0]+t[1]+t[2])/3
                if all(s.inside(q,i) for q in t): continue
                n=(t[1]-t[0]).cross(t[2]-t[0]).normalized(); yield i,t,m,n
    def shade(s,m,n,rng): return max(0,min(2,int(1.5*(.62*(n.z*.5+.5)+.38*(m.z-s.low)/(s.top-s.low))*2+rng.uniform(-.22,.22))))
    def build(s,part,names,rng):
        for i,t,m,n in s.faces(): part.face(t,names[s.shade(m,n,rng)])
    def spots(s,rng,count,lo=-1,hi=1,gap=.5):
        a=[(m,n) for i,t,m,n in s.faces() if lo<=n.z<=hi and not s.inside(m,i,1.02)]; rng.shuffle(a); out=[]
        for m,n in a:
            if all((m-q).length>gap for q,_ in out): out.append((m,n))
            if len(out)==count: break
        return out
def frame(p,z,spin=0,s=1):
    q=V(z).normalized().to_track_quat('Z','Y')@Quaternion((0,0,1),spin); return lambda x,y,h=0:V(p)+q@(V((x,y,h))*s)
# Outlines of leaves, about 1 long, from the stalk at 0,0 along +Y
def mirror(h): return h+[(-x,y) for x,y in reversed(h) if x>0]
LEAF={'maple':mirror([(0,0),(.12,.14),(.42,.08),(.34,.26),(.58,.50),(.32,.48),(.30,.60),(.16,.62),(0,1.0)]),
 'oak':mirror([(0,0),(.08,.12),(.20,.20),(.14,.32),(.30,.44),(.18,.56),(.27,.72),(.13,.84),(0,1.0)]),
 'birch':mirror([(0,0),(.34,.30),(.24,.62),(0,1.0)])}
def leaf(part,kind,p,n,rng,size,m):
    if DET: return
    # Hangs down a little, away from the lump
    d=(V(n)*.9+V((rng.uniform(-.55,.55),rng.uniform(-.55,.55),-.30))).normalized(); z=(V(n)-d*V(n).dot(d)); z=(z.normalized() if z.length>.05 else V((0,0,1))); x=d.cross(z); o=V(p)-V(n)*.05
    at=lambda a,b,h=0:o+(x*a+d*b+z*h)*size
    if kind=='chestnut':
        for k in range(5):
            a=(k-2)*.62; l=1-.13*abs(k-2); c,q=math.cos(a),math.sin(a); f=lambda u,v:(u*c+v*q,-u*q+v*c)
            part.face([at(*f(0,0)),at(*f(.15,.62*l),.04),at(*f(0,l),-.06),at(*f(-.15,.62*l),.04)],m)
    elif kind=='rowan':
        for k in range(4):
            for sx in(-1,1):
                y=.12+.22*k; part.face([at(0,y),at(sx*.18,y+.02,.03),at(sx*.36,y+.16),at(sx*.16,y+.14,-.02)],m)
        part.face([at(0,.8),at(.09,.95),at(0,1.15),at(-.09,.95)],m)
    else: part.face([at(a,b,-.12*b*b) for a,b in LEAF[kind]],m)
def leaves(part,crown,kind,rng,count,size,names,gap):
    if DET: return
    for p,n in crown.spots(rng,count,-.5,1,gap): leaf(part,kind,p,n,rng,size*rng.uniform(.8,1.2),names[min(2,crown.shade(p,n,rng)+(rng.random()<.6))])
def lathe(part,at,prof,m,sides=6):
    if DET: sides=3; prof=[prof[0],max(prof,key=lambda q:q[0]),prof[-1]]
    r=[[at(q*math.cos(math.tau*k/sides),q*math.sin(math.tau*k/sides),z) for k in range(sides)] for q,z in prof]
    for i in range(len(r)-1):
        for k in range(sides):
            a,b,c,d=r[i][k],r[i][(k+1)%sides],r[i+1][(k+1)%sides],r[i+1][k]
            if prof[i][0]==0: part.face((a,c,d),m)
            elif prof[i+1][0]==0: part.face((a,b,c),m)
            else: part.face((a,b,c,d),m)
DOWN=(0,0,-1)
def ball(part,p,r,m,sub=1,k=(1,1,1)):
    v,f=ICO[sub]
    for g in f: part.face([V(p)+V((v[i].x*k[0],v[i].y*k[1],v[i].z*k[2]))*r for i in g],m)
def bud(part,p,r,m): # Eight faces
    a=[V(p)+V(x)*r for x in((1,0,0),(0,1,0),(-1,0,0),(0,-1,0),(0,0,1),(0,0,-1))]
    for k in range(4): part.face((a[k],a[(k+1)%4],a[4]),m); part.face((a[(k+1)%4],a[k],a[5]),m)
def acorn(part,p,rng):
    for s in(-1,1):
        q=V(p)+V((.07*s,.03*s,-.03-.03*s)); at=frame(q,(.25*s,.1,-1))
        lathe(part,at,[(0,-.02),(.066,.0),(.080,.055),(0,.062)],'AcornCap',5); lathe(part,at,[(.060,.055),(.058,.13),(0,.2)],'Acorn',5)
def conker(part,p,rng):
    p=V(p)-V((0,0,.12)); is_open=rng.random()<.55; v,f=ICO[1]; r=.115
    for g in f:
        t=[p+v[i]*r for i in g]; m=(t[0]+t[1]+t[2])/3; n=(m-p).normalized()
        if is_open and n.z<-.55: continue
        for i in range(3): part.face((t[i],t[(i+1)%3],m+n*.055),'ConkerHusk')
    if is_open: ball(part,p-V((0,0,.035)),.095,'Conker')
def keys(part,p,rng):
    a=rng.uniform(0,6); d=V((math.cos(a),math.sin(a),0)); z=V((0,0,1)); p=V(p)-z*.06
    for s in(-1,1):
        at=lambda u,w:p+d*s*u+z*w
        part.face([at(.01,.02),at(.06,.03),at(.17,-.03),at(.21,-.13),at(.17,-.18),at(.08,-.09),at(.02,-.04)],'MapleKey'); bud(part,at(.035,-.01),.036,'Acorn')
def berries(part,p,rng):
    if DET==1: bud(SIMPLE,V(p)-V((0,0,.12)),.13,'RowanBerry')
    if DET: return
    p=V(p)-V((0,0,.05))
    for k in range(11):
        a=k*2.4; q=.045*math.sqrt(k+.3); bud(part,p+V((q*math.cos(a),q*math.sin(a),-.05+.9*q*q*4+rng.uniform(-.02,.02))),.052,'RowanBerry')
def catkin(part,p,rng):
    at=frame(p,(rng.uniform(-.15,.15),rng.uniform(-.15,.15),-1)); lathe(part,at,[(0,-.02),(.032,.04),(.034,.17),(0,.26)],'Catkin',5)
def cone(part,p,rng):
    at=frame(p,(rng.uniform(-.3,.3),rng.uniform(-.3,.3),-1)); lathe(part,at,[(0,0),(.075,.03),(.05,.06),(.085,.09),(.055,.13),(.07,.15),(0,.24)],'PineCone',6)

def limb(w,a,b,ra,rb,m,rng,sag=.12,sides=5,pick=None,seg=3):
    a,b=V(a),V(b); L=(b-a).length; pts=[a.lerp(b,i/seg)+V((rng.uniform(-1,1)*.05*L*(0<i<seg),rng.uniform(-1,1)*.05*L*(0<i<seg),-sag*L*math.sin(math.pi*i/seg))) for i in range(seg+1)]
    if DET==0: w.tube(pts,[ra+(rb-ra)*i/seg for i in range(seg+1)],m,sides,pick=pick)
    elif DET==1 and ra>.035: w.tube([a,b],[ra,rb],m,3)
    return pts
def flare(w,h,r,m,n,rng): # Roots
    for k in range(n):
        a=math.tau*k/n+rng.uniform(-.3,.3); d=V((math.cos(a),math.sin(a),0)); DET or w.tube([d*r*.35+V((0,0,h)),d*r*1.15+V((0,0,h*.3)),d*r*1.9+V((0,0,-.25))],[r*.5,r*.42,r*.2],m,4)
SIMPLE=None; SIMPLER={}
def simpler(name,fn,seed,c,which,colr):
    # What the game draws from a distance. Hidden here, as it stands in the same place
    global DET,SIMPLE
    c0=c
    for DET in which:
        SIMPLE=Part(('mid_','far_')[DET-1]+name); rng=random.Random(seed); noise.seed_set(seed+1); fn(SIMPLE,SIMPLE,Part('x',True),rng); o=SIMPLE.done(c); o.hide_render=True; o.hide_set(True); SIMPLER[name,DET]=o
    DET=0
    # For the horizon: a trunk of three triangles, and rings around where the leaves are
    me=o.data; names=[m.name for m in me.materials]; bark=[n for n in names if 'Bark' in n][0]; green={k:n for n in names for k in('Dark','Mid','Light') if n.endswith(k) and 'Bark' not in n}
    P=[me.vertices[i].co for p in me.polygons if names[p.material_index]!=bark for i in p.vertices]; lo,hi=min(p.z for p in P),max(p.z for p in P); k=5; rings=[]
    part=Part('tiny_'+name)
    for t in(.22,.62):
        z=lo+(hi-lo)*t; q=[p for p in P if abs(p.z-z)<.22*(hi-lo)]; c=sum(q,V())/len(q); r=(.62 if 'Pine' in name else .86)*max((V((p.x-c.x,p.y-c.y))).length for p in q); rings.append([V((c.x+r*math.cos(math.tau*j/k+t*3),c.y+r*math.sin(math.tau*j/k+t*3),z)) for j in range(k)])
    top=V((sum(p.x for p in rings[1])/k,sum(p.y for p in rings[1])/k,hi)); low=V((0,0,lo))
    g=lambda n:green.get(n,green.get('Mid'))
    for j in range(k):
        n=(j+1)%k; a,b=rings; part.face((a[n],a[j],low),g('Dark')); part.face((a[j],a[n],b[n],b[j]),g('Mid' if j%2 else 'Dark')); part.face((b[j],b[n],top),g('Light' if j%2 else 'Mid'))
    r=colr*.75; t=[V((r*math.cos(math.tau*j/3),r*math.sin(math.tau*j/3),-.3)) for j in range(3)]
    for j in range(3): part.face((t[j],t[(j+1)%3],V((0,0,lo+.4*(hi-lo)))),bark)
    o=part.done(c0); o.hide_render=True; o.hide_set(True); SIMPLER[name,3]=o
TREES={}
def tree(name,seed,colr,colh):
    def deco(fn):
        rng=random.Random(seed); noise.seed_set(seed+1); c=bpy.data.collections.new(name); sc.collection.children.link(c); parts=[Part(name+x) for x in('Wood','Leaves','Fruit')]
        fn(*parts,rng); obs=[p.done(c) for p in parts]; simpler(name,fn,seed,c,(1,2),colr)
        b=bmesh.new(); bmesh.ops.create_cone(b,cap_ends=True,segments=10,radius1=colr,radius2=colr,depth=colh+.3,matrix=Matrix.Translation((0,0,(colh-.3)/2))); me=bpy.data.meshes.new('col_'+name.lower()); b.to_mesh(me); b.free()
        k=bpy.data.objects.new(me.name,me); c.objects.link(k); k.display_type='WIRE'; k.hide_render=True
        TREES[name]=(c,obs,k); return fn
    return deco

@tree('PineTree',11,.36,2.6)
def pine(w,l,f,rng):
    P=[(0,0,-.25),(.02,0,.6),(.10,.02,2.0),(.05,.05,3.4),(.16,.03,4.8),(.12,.02,5.75)]; w.tube(P,[.30,.215,.175,.13,.08,.03],'BarkPine',7); flare(w,.45,.2,'BarkPine',4,rng)
    def trunk(z):
        for a,b in zip(P,P[1:]):
            if a[2]<=z<=b[2]: return V(a).lerp(V(b),(z-a[2])/(b[2]-a[2]))
    N=['PineDark','PineMid','PineLight']
    def tuft(c,r,h,bias):
        # A flat cloud of needles with a jagged edge
        k=9; o=rng.uniform(0,6); ring=[]; mid=[]
        for i in range(k*2):
            a=o+math.pi*i/k; q=r*(rng.uniform(.95,1.12) if i%2 else rng.uniform(.66,.78)); ring.append(c+V((q*math.cos(a),q*math.sin(a),(-.10 if i%2 else .02)*r-.02)))
            if i%2==0: mid.append(c+V((.52*r*math.cos(a),.52*r*math.sin(a),h*rng.uniform(.65,.85))))
        t=c+V((rng.uniform(-.1,.1)*r,rng.uniform(-.1,.1)*r,h)); u=c-V((0,0,.10*r))
        for i in range(k):
            j=(i+1)%k; e=ring; s=N[min(2,bias+(rng.random()<.35))]; s2=N[max(0,min(2,bias-(rng.random()<.35)))]
            if DET:
                g=(e[2*i+1],e[2*j+1]) if DET==1 else (e[2*i+1],e[(2*i+7)%(2*k)]) if i%3==0 else None
                if g: l.face((*g,t),s if DET==1 else N[min(2,bias+(i<4))])
                continue
            l.face((mid[i],mid[j],t),N[min(2,bias+1)]); l.face((e[2*i],e[2*i+1],mid[i]),s2); l.face((e[2*i+1],e[2*j],mid[j]),s2); l.face((mid[i],e[2*i+1],mid[j]),s)
            l.face((e[2*i+1],e[2*i],u),N[0]); l.face((e[2*j],e[2*i+1],u),N[0])
    ang=.4
    for z,L,n in((2.15,1.75,4),(2.95,1.95,4),(3.7,1.5,4),(4.4,1.15,3),(5.0,.75,3)):
        for k in range(n):
            ang+=math.tau/n+rng.uniform(-.25,.25); le=L*rng.uniform(.75,1.12)*(1.12 if math.cos(ang)>0 else .85); d=V((math.cos(ang),math.sin(ang),0)); a=trunk(z+rng.uniform(-.15,.15)); e=a+d*le+V((0,0,.30*le))
            limb(w,a,e,.075*(L/1.95)+.02,.025,'BarkPine',rng,.12,4)
            tuft(e+V((0,0,.02)),.62*(.55+.25*L),.30,1); 
            if le>1: tuft(a.lerp(e,.55)+V((0,0,.05)),.44*(.6+.25*L),.24,0)
            if rng.random()<.8: cone(f,e+d*.05+V((rng.uniform(-.2,.2),rng.uniform(-.2,.2),-.05)),rng)
    ang+=1; tuft(trunk(5.45),.52,.35,1); tuft(trunk(5.74),.30,.32,2)
    for x,y in((.5,.35),(-.45,.55),(.75,-.5)): cone(f,(x,y,.07),rng)

def branches(w,fork,crown,m,rng,ra,pick=None,reach=.55,sides=5):
    for c,r,_,_ in crown.l:
        e=V(fork).lerp(c,1.0)+V((0,0,r.z*.25)); p=limb(w,fork,e,ra,ra*.3,m,rng,-.05,sides,pick)
        for _ in range(3): # Twigs, for when the leaves are down
            d=V((rng.uniform(-1,1),rng.uniform(-1,1),rng.uniform(-.1,1))).normalized(); q=p[2].lerp(p[3],rng.uniform(.2,.9)); limb(w,q,q+V((d.x*r.x,d.y*r.y,d.z*r.z))*.75,ra*.28,ra*.08,m,rng,-.08,3,pick,2)

@tree('HorseChestnut',22,.42,2.6)
def chestnut(w,l,f,rng):
    w.tube([(0,0,-.25),(0,0,.5),(.03,.02,1.3),(0,.03,2.2)],[.38,.27,.23,.21],'BarkChestnut',8); flare(w,.5,.26,'BarkChestnut',5,rng)
    c=Crown([((0,0,3.6),(1.55,1.5,1.35)),((1.25,.2,2.95),(1.0,1.05,.85)),((-1.2,.35,3.0),(1.05,1.0,.9)),((.25,-1.2,2.95),(1.05,.95,.85)),((-.2,1.25,3.05),(1.05,.95,.9)),((.35,.15,4.75),(1.05,1.05,.95)),((-.75,-.75,4.1),(.95,.9,.85)),((.9,.8,4.0),(.85,.85,.8))],rng,.12)
    N=['ChestnutDark','ChestnutMid','ChestnutLight']; branches(w,(0,.03,2.05),c,'BarkChestnut',rng,.12); c.build(l,N,rng); leaves(l,c,'chestnut',rng,80,.54,N,.42)
    for p,n in c.spots(rng,20,-.75,.15,.55): conker(f,p+n*.03,rng)
@tree('OakTree',33,.52,2.3)
def oak(w,l,f,rng):
    w.tube([(0,0,-.25),(0,0,.4),(-.04,.03,1.0),(.03,0,1.75)],[.52,.38,.33,.34],'BarkOak',8); flare(w,.55,.36,'BarkOak',6,rng)
    c=Crown([((0,0,3.35),(1.35,1.35,1.05)),((1.75,.35,2.75),(1.05,.95,.72)),((-1.75,-.1,2.85),(1.05,1.0,.75)),((.3,1.6,2.8),(1.0,.95,.72)),((-.35,-1.6,2.7),(1.05,.95,.7)),((1.1,-1.0,3.45),(.9,.9,.72)),((-1.05,1.0,3.55),(.95,.9,.75)),((.45,.4,4.2),(1.05,1.0,.75)),((-.65,-.5,4.0),(.85,.85,.68))],rng,.22)
    N=['OakDark','OakMid','OakLight']; branches(w,(.02,0,1.65),c,'BarkOak',rng,.17); c.build(l,N,rng); leaves(l,c,'oak',rng,150,.44,N,.30)
    for p,n in c.spots(rng,17,-.8,.2,.6): acorn(f,p+n*.04,rng)
@tree('MapleTree',44,.36,2.4)
def maple(w,l,f,rng):
    w.tube([(0,0,-.25),(0,0,.5),(.03,0,1.2),(0,.02,2.0)],[.31,.215,.18,.165],'BarkMaple',7); flare(w,.42,.2,'BarkMaple',5,rng)
    c=Crown([((0,0,3.5),(1.3,1.3,1.35)),((.95,.45,2.85),(.9,.85,.8)),((-.95,.3,2.95),(.9,.9,.85)),((.1,-1.0,2.9),(.95,.85,.85)),((-.35,.95,3.75),(.8,.8,.8)),((.75,-.45,4.15),(.8,.8,.8)),((-.6,-.45,4.45),(.8,.8,.8)),((.1,.1,5.05),(.75,.75,.8))],rng,.15)
    N=['MapleDark','MapleMid','MapleLight']; branches(w,(0,.02,1.85),c,'BarkMaple',rng,.10); c.build(l,N,rng); leaves(l,c,'maple',rng,115,.46,N,.33)
    for p,n in c.spots(rng,26,-.8,.3,.45): keys(f,p+n*.06,rng)
@tree('MountainAsh',55,.30,2.0)
def rowan(w,l,f,rng):
    w.tube([(0,0,-.2),(0,0,.4),(.06,.02,1.0),(.02,.02,1.55)],[.20,.135,.115,.10],'BarkRowan',6)
    w.tube([(.05,-.05,.15),(-.16,-.14,.9),(-.30,-.20,1.9),(-.35,-.15,2.7)],[.09,.075,.06,.03],'BarkRowan',5)
    c=Crown([((.05,.05,2.85),(.85,.85,.75)),((.7,.35,2.35),(.62,.6,.5)),((-.7,-.25,2.5),(.7,.65,.58)),((.2,-.7,2.3),(.62,.58,.48)),((-.2,.75,2.45),(.6,.6,.52)),((.25,.0,3.55),(.58,.58,.58))],rng,.2)
    N=['RowanDark','RowanMid','RowanLight']; branches(w,(.02,.02,1.45),c,'BarkRowan',rng,.06); c.build(l,N,rng); leaves(l,c,'rowan',rng,70,.42,N,.33)
    for p,n in c.spots(rng,17,-.65,.55,.42):
        # Their stalks stay when the leaves are gone, as the berries do
        q=min((x[0]+V((0,0,x[1].z*.1)) for x in c.l),key=lambda q:(q-p).length); limb(w,q,p+n*.07+V((0,0,.02)),.016,.007,'BarkRowan',rng,-.10,3,None,2); berries(f,p+n*.07,rng)
@tree('BirchTree',66,.34,2.6)
def birch(w,l,f,rng):
    def stem(a,b,ra,rb,seed):
        a,b=V(a),V(b); L=(b-a).length; ts=[0,.09]; z=.09; n=seed
        while z<.93:
            z+=rng.uniform(.045,.085); ts+=[z,z+rng.uniform(.018,.034)/L*4]; z=ts[-1]
        ts.append(1); at=lambda t:a.lerp(b,t)+V((math.sin(t*3+seed)*.09*t,math.cos(t*2.4+seed)*.09*t,0))
        start={i:rng.randrange(6) for i in range(len(ts))}; wide={i:rng.choice((2,3,3,4)) for i in range(len(ts))}
        pick=lambda i,k:'BarkBirchDark' if i>1 and i%2==1 and i<len(ts)-2 and (k-start[i])%6<wide[i] else 'BarkBirch'
        pts=[at(t) for t in ts]; w.tube(pts,[(ra+(rb-ra)*t)*(1.35 if t==0 else 1) for t in ts],'BarkBirch',6,pick=pick); return pts
    A=stem((0,0,-.25),(.22,.05,5.3),.145,.025,1); B=stem((-.08,.06,-.2),(-.85,.35,4.4),.105,.02,3)
    L=[((.15,.05,5.1),(.5,.5,.72)),((.45,-.15,4.2),(.62,.58,.62)),((-.05,.0,3.55),(.68,.65,.62)),((-.8,.35,4.25),(.52,.5,.66)),((-1.0,.15,3.35),(.58,.55,.58)),((.75,.25,3.2),(.55,.52,.52)),((-.15,.7,3.0),(.52,.5,.5)),((.15,-.7,2.95),(.52,.5,.48)),((-.55,-.45,2.75),(.45,.45,.42))]
    c=Crown(L,rng,.2); N=['BirchDark','BirchMid','BirchLight']
    for (p,r,_,_) in c.l[1:]:
        s=min(A+B,key=lambda q:abs(q.z-(p.z-.45))+.6*(q-p).length); limb(w,s,p+V((0,0,.1)),.04,.012,'BarkBirch',rng,-.08,4)
        for _ in range(3): limb(w,p,p+V((rng.uniform(-1,1)*r.x,rng.uniform(-1,1)*r.y,rng.uniform(-.7,.3)*r.z)),.016,.006,'BarkBirchDark',rng,-.15,3,None,2)
    c.build(l,N,rng); leaves(l,c,'birch',rng,120,.26,N,.26)
    # Hanging sprays
    for p,n in c.spots(rng,26,-.8,.2,.36):
        for k in range(3): leaf(l,'birch',p+V((n.x*.06,n.y*.06,-.12-.15*k)),V((n.x+rng.uniform(-.4,.4),n.y+rng.uniform(-.4,.4),-.3)),rng,.22,N[1+(k<2)])
    for p,n in c.spots(random.Random(5),24,-.8,.1,.36): catkin(f,p-V((0,0,.02)),rng)

@tree('BalsamFir',77,.70,2.5)
def fir(w,l,f,rng):
    H=5.6; w.tube([(0,0,-.3),(0,0,.4),(.02,.01,2.5),(0,0,H-.25)],[.24,.155,.11,.02],'BarkFir',7); flare(w,.35,.15,'BarkFir',4,rng)
    N=['FirDark','FirMid','FirLight']; T=13
    # Dark needles around the trunk, so that nobody looks through
    k=8; rings=[]
    for i in range(6):
        t=i/5; rings.append([V((math.cos(math.tau*j/k)*(.50*(1-t)**1.2+.015),math.sin(math.tau*j/k)*(.50*(1-t)**1.2+.015),.62+t*(H-.75))) for j in range(k)])
    for i in range(0 if DET else 5):
        for j in range(k): l.face((rings[i][j],rings[i][(j+1)%k],rings[i+1][(j+1)%k],rings[i+1][j]),N[0])
    if DET==1: l.tube([(0,0,.62),(0,0,H-.3)],[.50,.03],N[0],5)
    if DET==0: l.face(rings[0][::-1],N[0])
    zs=[.70]
    while zs[-1]<H-.62: zs.append(zs[-1]+.13+.27*(1-(zs[-1]-.7)/(H-1.3)))
    for z in zs:
        t=min((z-.7)/(H-1.3),1); L=1.38*(1-t)**.9+.17; n=max(5,round(10-5*t)); o=rng.uniform(0,6)
        for j in range(n):
            a=o+math.tau*(j+rng.uniform(-.18,.18))/n; le=L*rng.uniform(.82,1.12); d=V((math.cos(a),math.sin(a),0)); x=V((-d.y,d.x,0)); up=V((0,0,1)); wd=min(.40*le+.09,.52); dr=(.34+.30*t)*le
            # A flat bough, highest along its middle, with a jagged edge
            at=lambda u,v,h: d*(u*le)+x*(v*wd)+up*(z-dr*u**1.25+h)
            mid=[at(.0,0,.10),at(.42,0,.07+.03*le),at(.76,0,.04),at(1.0,0,-.02)]
            for sg in(-1,1):
                e=[at(.02,.30*sg,.02),at(.30,.95*sg,-.05),at(.36,.62*sg,-.01),at(.60,.84*sg,-.06),at(.67,.44*sg,-.02),at(.86,.40*sg,-.05)]
                c=[N[1],N[1],N[1 if rng.random()<.6 else 2],N[2 if rng.random()<.7 else 1]]
                if DET==1: q=(mid[0],e[1],mid[3]); l.face(q if sg>0 else q[::-1],c[2])
                if DET: continue
                for q,m in(((mid[0],e[0],e[1],e[2],mid[1]),c[0]),((mid[1],e[2],e[3],e[4],mid[2]),c[2]),((mid[2],e[4],e[5],mid[3]),c[3])): l.face(q if sg>0 else q[::-1],m)
            if t>.62 and rng.random()<.30: # Its cones stand up
                q=at(.50,rng.uniform(-.2,.2),.07); lathe(f,frame(q,(d.x*.12,d.y*.12,1)),[(0,-.03),(.040,.03),(.044,.11),(.028,.17),(0,.21)],'FirCone',5)
    if DET==2:
        k=6; Z=[.55,1.35,2.25,3.2,4.15]
        for i,z in enumerate(Z):
            q=1.25*(1-(z-.7)/(H-1.3))**.9+.20; o=i*.5; a=[V((q*math.cos(math.tau*j/k+o),q*math.sin(math.tau*j/k+o),z)) for j in range(k)]; t=V((0,0,min(z+1.9,H)))
            for j in range(k): l.face((a[j],a[(j+1)%k],t),N[1+(j+i)%2])
        return
    top=V((0,0,H-.46))
    for j in range(5):
        a=math.tau*j/5; b=math.tau*(j+1)/5; p=lambda a,q,h: top+V((q*math.cos(a),q*math.sin(a),h)); l.face((p(a,.20,-.06),p((a+b)/2,.11,.0),V((0,0,H))),N[2]); l.face((p((a+b)/2,.11,.0),p(b,.20,-.06),V((0,0,H))),N[1+j%2])

# --- Fully grown: far taller, bare for the first metres, with heavy limbs that sweep up and out
def old_tuft(l,rng,c,r,h,bias):
    N=['PineDark','PineMid','PineLight']; k=8; o=rng.uniform(0,6); ring=[]; mid=[]
    for i in range(k*2):
        a=o+math.pi*i/k; q=r*(rng.uniform(.92,1.15) if i%2 else rng.uniform(.62,.78)); ring.append(c+V((q*math.cos(a),q*math.sin(a),(-.12 if i%2 else .02)*r)))
        if i%2==0: mid.append(c+V((.5*r*math.cos(a),.5*r*math.sin(a),h*rng.uniform(.6,.9))))
    t=c+V((rng.uniform(-.1,.1)*r,rng.uniform(-.1,.1)*r,h)); u=c-V((0,0,.10*r))
    for i in range(k):
        j=(i+1)%k; e=ring; m=N[min(2,bias+(rng.random()<.35))]; m2=N[max(0,min(2,bias-(rng.random()<.35)))]
        if DET==1: l.face((e[2*i+1],e[2*j+1],t),m); continue
        if DET==2:
            if i%2==0: l.face((e[2*i+1],e[(2*i+5)%(2*k)],t),N[min(2,bias+(i<4))])
            continue
        l.face((mid[i],mid[j],t),N[min(2,bias+1)]); l.face((e[2*i],e[2*i+1],mid[i]),m2); l.face((e[2*i+1],e[2*j],mid[j]),m2); l.face((mid[i],e[2*i+1],mid[j]),m); l.face((e[2*i+1],e[2*i],u),N[0]); l.face((e[2*j],e[2*i+1],u),N[0])
@tree('OldPine',111,.72,5.6)
def old_pine(w,l,f,rng):
    P=[(0,0,-.5),(.0,0,1.2),(.10,.05,5),(.35,.0,9),(.25,.25,13),(.55,.2,17),(.45,.1,20.5)]; w.tube(P,[.80,.60,.50,.40,.29,.17,.05],'BarkPine',9); flare(w,1.1,.55,'BarkPine',6,rng)
    def trunk(z):
        for a,b in zip(P,P[1:]):
            if a[2]<=z<=b[2]: return V(a).lerp(V(b),(z-a[2])/(b[2]-a[2]))
    ang=.4; z=6.2
    for _ in range(3): # Stubs of limbs it has lost
        a=rng.uniform(0,6); h=rng.uniform(3.2,5.6); limb(w,trunk(h),trunk(h)+V((math.cos(a),math.sin(a),.15))*rng.uniform(.8,1.3),.07,.03,'BarkPine',rng,0,4,None,2)
    while z<19.6:
        t=(z-6.2)/13.4; ang+=2.4+rng.uniform(-.35,.35); L=(5.6*(1-t)**.75+.9)*rng.uniform(.72,1.12)*(1 if t>.12 else .8); d=V((math.cos(ang),math.sin(ang),0)); a=trunk(z); up=.42+.28*t
        e=a+d*L+V((0,0,up*L)); ra=.045+.032*L; p=limb(w,a,e,ra,.04,'BarkPine',rng,.16,5,None,4)
        old_tuft(l,rng,e,.75+.24*L,.55+.06*L,1); side=V((-d.y,d.x,0))
        for g in((-1,1) if L>2 else ()):
            q=p[2].lerp(p[3],rng.uniform(.0,.9)); b=q+(side*g*rng.uniform(.8,1.1)+d*.55+V((0,0,.35))).normalized()*L*.42; limb(w,q,b,ra*.5,.03,'BarkPine',rng,.08,4,None,2); old_tuft(l,rng,b,.62+.17*L,.45,rng.random()<.6)
        if L>3.4: old_tuft(l,rng,p[2]+V((0,0,.25)),.9,.45,0)
        z+=.50+.45*(1-t)*rng.uniform(.7,1.2)
    old_tuft(l,rng,trunk(20.2),1.25,.8,1); old_tuft(l,rng,trunk(20.4)+V((0,0,.35)),.75,.9,2)
def dome(rng,n,z,rx,rz,size,flat=0):
    # Lumps over a dome, evenly around it, and some within
    out=[((0,0,z+rz*.15),(rx*.62,rx*.62,rz*.68))]
    for i in range(n):
        v=1-1.72*(i+.5)/n; q=math.sqrt(1-v*v); a=i*2.39996+rng.uniform(-.25,.25); g=rng.uniform(.62,.80); k=size*rng.uniform(.78,1.2)*(1-.12*max(v,0)); out.append(((rx*g*q*math.cos(a),rx*g*q*math.sin(a),z+rz*g*v+(flat*q*q if v<0 else 0)),(k*1.12,k*1.06,k*.86)))
    return out
def old_wood(w,fork,crown,m,rng,ra):
    # A few great limbs, which carry the rest
    big=sorted(range(1,len(crown.l)),key=lambda i:crown.l[i][0].z)[:max(5,len(crown.l)//3)]; ends=[]
    for i in big: c,q,_,_=crown.l[i]; ends.append(limb(w,V(fork)+V((0,0,rng.uniform(-.9,.2))),c+V((0,0,q.z*.2)),ra*rng.uniform(.8,1.1),ra*.32,m,rng,.10,6,None,4))
    for i in range(len(crown.l)):
        if i in big: continue
        c,q,_,_=crown.l[i]; s_=min((x for p in ends for x in p[1:]),key=lambda x:(x-c).length+.4*abs(x.z-c.z)); limb(w,s_,c,ra*.42,ra*.12,m,rng,-.05,4,None,2)
        for _ in range(2): d=V((rng.uniform(-1,1),rng.uniform(-1,1),rng.uniform(-.1,1))).normalized(); limb(w,c,c+V((d.x*q.x,d.y*q.y,d.z*q.z))*.8,ra*.12,ra*.04,m,rng,-.08,3,None,2)
@tree('OldHorseChestnut',122,.80,5.0)
def old_chestnut(w,l,f,rng):
    w.tube([(0,0,-.5),(0,0,1.0),(.10,.05,2.8),(0,.1,5.6)],[.92,.68,.58,.50],'BarkChestnut',9); flare(w,1.2,.66,'BarkChestnut',7,rng)
    c=Crown(dome(rng,17,10.6,5.9,6.9,2.35),rng,.14); N=['ChestnutDark','ChestnutMid','ChestnutLight']; old_wood(w,(0,.1,5.2),c,'BarkChestnut',rng,.27); c.build(l,N,rng); leaves(l,c,'chestnut',rng,300,.95,N,.75)
    for p,n in c.spots(rng,22,-.8,.1,1.3): conker(f,p+n*.03,rng)
@tree('OldOak',133,1.0,4.6)
def old_oak(w,l,f,rng):
    w.tube([(0,0,-.5),(0,0,.9),(-.12,.08,2.4),(.08,0,4.6)],[1.25,.90,.76,.78],'BarkOak',9); flare(w,1.2,.88,'BarkOak',8,rng)
    c=Crown(dome(rng,19,9.0,7.6,5.2,2.45,.9),rng,.22); N=['OakDark','OakMid','OakLight']; old_wood(w,(.05,0,4.3),c,'BarkOak',rng,.36); c.build(l,N,rng); leaves(l,c,'oak',rng,420,.85,N,.62)
    for p,n in c.spots(rng,24,-.8,.2,1.2): acorn(f,p+n*.04,rng)
@tree('OldMaple',144,.74,5.0)
def old_maple(w,l,f,rng):
    w.tube([(0,0,-.5),(0,0,1.0),(.08,0,3),(0,.06,5.8)],[.82,.58,.48,.42],'BarkMaple',9); flare(w,1.1,.56,'BarkMaple',6,rng)
    c=Crown(dome(rng,19,11.4,5.2,7.6,2.1),rng,.17); N=['MapleDark','MapleMid','MapleLight']; old_wood(w,(0,.06,5.4),c,'BarkMaple',rng,.24); c.build(l,N,rng); leaves(l,c,'maple',rng,400,.85,N,.62)
    for p,n in c.spots(rng,24,-.8,.2,1.1): keys(f,p+n*.06,rng)

FILES={'OldPine':'old_pine','OldHorseChestnut':'old_horse_chestnut','OldOak':'old_oak','OldMaple':'old_maple','BalsamFir':'balsam_fir','PineTree':'pine_tree','HorseChestnut':'horse_chestnut','OakTree':'oak_tree','MapleTree':'maple_tree','MountainAsh':'mountain_ash','BirchTree':'birch_tree'}
print('STAT name height width  wood leaves fruit  total')
for n,(c,obs,k) in TREES.items():
    h=max(v.co.z for o in obs for v in o.data.vertices); wd=max(abs(v.co.x) for o in obs for v in o.data.vertices); t=[len(o.data.polygons) for o in obs]
    low=min(v.co.z for v in obs[1].data.vertices); print('STAT',n,round(h,2),round(2*wd,2),t,sum(t),'leaves from',round(low,2))
    bpy.ops.object.select_all(action='DESELECT')
    lc=bpy.context.view_layer.layer_collection.children[c.name]; bpy.context.view_layer.active_layer_collection=lc
    bpy.ops.collection.exporter_add(name='IO_FH_gltf2'); e=c.exporters[-1].export_properties
    e.filepath='//../../bin/models/'+FILES[n]+'.glb'; e.export_format='GLB'; e.export_yup=True; e.export_apply=True; e.export_draco_mesh_compression_enable=False; e.export_animations=False
OUT=sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else []
if 'export' in OUT:
    bpy.ops.wm.save_as_mainfile(filepath=ROOT+'art/props/trees.blend')
    for n,(c,_,_) in TREES.items():
        bpy.context.view_layer.active_layer_collection=bpy.context.view_layer.layer_collection.children[n]; bpy.ops.collection.export_all()
    # Side by side to work on; the origins stay with each tree
# --- pictures
S=ROOT+'build/blender/'
for i,(n,(c,obs,k)) in enumerate(TREES.items()):
    for o in obs: o.location=(i*4.5,0,0)
me=bpy.data.meshes.new('ref'); b=bmesh.new(); bmesh.ops.create_uvsphere(b,u_segments=24,v_segments=16,radius=.45,matrix=Matrix.Translation((-1.3,-1.6,.45))); b.to_mesh(me); b.free(); mat('Ref',(.6,.02,.02)); me.materials.append(MATS['Ref']); sc.collection.objects.link(bpy.data.objects.new('ref',me))
mat('Ground',(.10,.17,.04)); me=bpy.data.meshes.new('g'); me.from_pydata([(-160,-160,0),(260,-160,0),(260,300,0),(-160,300,0)],[],[(0,1,2,3)]); me.materials.append(MATS['Ground']); sc.collection.objects.link(bpy.data.objects.new('g',me))
su=bpy.data.lights.new('s','SUN'); su.energy=3.6; su.angle=.02; so=bpy.data.objects.new('s',su); so.rotation_euler=(math.radians(50),0,math.radians(-35)); sc.collection.objects.link(so)
wd=bpy.data.worlds.new('w'); sc.world=wd; wd.use_nodes=True; wd.node_tree.nodes['Background'].inputs[0].default_value=(.45,.62,.9,1); wd.node_tree.nodes['Background'].inputs[1].default_value=.8
cam=bpy.data.cameras.new('c'); co=bpy.data.objects.new('c',cam); sc.collection.objects.link(co); sc.camera=co
sc.render.engine='BLENDER_EEVEE'; sc.view_settings.view_transform='Standard'; sc.eevee.taa_render_samples=16
def shot(name,at,frm,lens,w,h):
    cam.lens=lens; co.location=frm; co.rotation_euler=(V(at)-V(frm)).to_track_quat('-Z','Y').to_euler(); sc.render.resolution_x,sc.render.resolution_y=w,h; sc.render.filepath=S+name; bpy.ops.render.render(write_still=True)
for n,(c,obs,k) in TREES.items(): print('STAT',n,'mid',len(SIMPLER[n,1].data.polygons),'far',len(SIMPLER[n,2].data.polygons),'tiny',len(SIMPLER[n,3].data.polygons))
X={n:(i*4.5 if i<7 else 40+(i-7)*16) for i,n in enumerate(TREES)}
for n,(c,obs,k) in TREES.items():
    for o in obs: o.location=(X[n],0,0)
for (n,d),o in SIMPLER.items(): o.location=(X[n],60*d,0); o.hide_set(False); o.hide_render=False
for d in(0,1,2,3): shot('old%d.png'%d,(50,60*d,9),(50,60*d-58,6),27,1900,640)
shot('old_under.png',(43,0,6),(52,-13,1.7),24,950,700); shot('old_oak.png',(72,0,6),(66,-19,1.7),24,950,700)
if 'lod' in OUT:
    for d in(0,1,2,3): shot('lod%d.png'%d,(13.5,60*d,2.8),(13.5,60*d-14,3.6),16,1800,420)
if 'seasons' not in OUT: sys.exit()
# A first idea of autumn and winter, in the colours of the materials
for (n,d),o in SIMPLER.items(): o.hide_render=True
for i,(n,(c,obs,k)) in enumerate(TREES.items()):
    for o in obs: o.location=(i*4.5 if i<7 else 60+(i-7)*16,0,0)
AUT={'Chestnut':((.16,.05,.008),(.36,.13,.012),(.60,.27,.02)),'Oak':((.10,.035,.010),(.24,.085,.015),(.40,.17,.025)),'Maple':((.24,.012,.006),(.58,.045,.008),(.85,.16,.012)),'Rowan':((.20,.020,.010),(.42,.055,.012),(.62,.15,.020)),'Birch':((.38,.20,.010),(.66,.40,.015),(.88,.62,.040))}
keep={}
for k,v in AUT.items():
    for x,c in zip(('Dark','Mid','Light'),v): MATS[k+x].node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value=(*c,1)
shot('autumn.png',(9.6,0,2.55),(9.6,-34,4.2),38,2000,480)
for i,n in enumerate(TREES):
    if n not in('PineTree','BalsamFir'): TREES[n][1][1].hide_render=True
    if n not in('PineTree','MountainAsh','BalsamFir'): TREES[n][1][2].hide_render=True
shot('winter.png',(9.6,0,2.55),(9.6,-34,4.2),38,2000,480)
