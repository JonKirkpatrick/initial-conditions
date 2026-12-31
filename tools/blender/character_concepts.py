"""Concept art only: ideas for the three characters as meshes with arms, hands, legs and feet. Nothing here goes into the game.

    blender -b --factory-startup --python tools/blender/character_concepts.py               all pictures, in build/blender/characters
    blender -b --factory-startup --python tools/blender/character_concepts.py -- a_front    only those whose names contain this

Forward is +Y. Metres. Designs: 'now' (the orbs of today), 'a' (orbs with limbs), 'b' (explorers), 'c' (creatures),
'd' (those of 'a' as sporty mascots, with few enough triangles for the game, and their special moves).
"""
import bpy, bmesh, math, os, sys
from mathutils import Vector as V, Matrix, noise
from mathutils.bvhtree import BVHTree
ROOT=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))+'/'
OUT=ROOT+'build/blender/characters/'; os.makedirs(OUT,exist_ok=True)
ONLY=sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else []
WHO=('Tomo','Yaro','Ojo')

# ---- Colours ----
def lin(h): return tuple((c/12.92 if c<=.04045 else ((c+.055)/1.055)**2.4) for c in (int(h[i:i+2],16)/255 for i in(0,2,4)))
COL={'yellow':'F5C22B','yellowlight':'FBDD7A','blue':'2340C8','bluedark':'172A85','bluelight':'4C72E6','white':'F7F5EE','iris':'2B49D6','pupil':'0B0B12',
 'cream':'E9D3AC','creamdark':'C9AC7E','red':'CE2F22','reddark':'94201A','spot':'F0A53A','spotpale':'F6E7C8','orange':'D9622B','leather':'7A4526','leatherdark':'4B2A19',
 'steel':'6E7480','brass':'C89A3C','paint':'AEA58C','moss':'65794A','mossdark':'475736','slate':'3C4658','teal':'1F8C8C','sole':'2A2522','glass':'9FD4DE','gill':'E3C08D',
 'ground':'8FA07C','sky':'B9CAD6','rose':'D8577A','jade':'12A08C','jadedark':'0B5C55','jadelight':'63D6C0','wing':'E8F6F2','path':'FFFFFF','spore':'F6C65A'}
MATS={}
def mat(n):
    if n not in MATS:
        m=bpy.data.materials.new(n); m.use_nodes=True; b=m.node_tree.nodes['Principled BSDF']; b.inputs['Base Color'].default_value=(*lin(COL[n]),1)
        b.inputs['Roughness'].default_value=.12 if n in('white','iris','pupil','glass') else .35 if n in('brass','steel') else .48 if n in('blue','bluedark') else .62
        b.inputs['Metallic'].default_value=.8 if n in('brass','steel') else 0
        if n in('wing','spore'): b.inputs['Alpha'].default_value=.42 if n=='wing' else .55
        MATS[n]=m
    return MATS[n]

# ---- Shapes. All go into the list PARTS as (vertices, faces, material, smooth) ----
PARTS=[]; FLAT=False; LOW=False # LOW: as few triangles as the game would get. 2: as few as it needs from afar
def add(vs,fs,m,smooth=None): PARTS.append(([V(v) for v in vs],fs,m,(not FLAT) if smooth is None else smooth))
def turn(z,y=(0,1,0)):
    """A rotation whose z axis is z, and whose y is as near to y as it can be"""
    z=V(z).normalized(); y=V(y); y=y-z*y.dot(z)
    if y.length<1e-4: y=V((1,0,0))-z*z.x
    y.normalize(); x=y.cross(z); return Matrix((x,y,z)).transposed()
def ell(c,r,m,rot=None,floor=None,flat=None,only=None):
    """An ellipsoid. floor: nothing goes below that, in its own axes. only: which part to keep"""
    rot=rot or Matrix.Identity(3); f=FLAT if flat is None else flat; b=bmesh.new()
    if f: bmesh.ops.create_icosphere(b,subdivisions=2,radius=1)
    else: big=max(r); u=40 if not LOW else 32 if big>.2 else 12 if big>.05 else 10; u=u if LOW<2 else max(u*2//5,6); bmesh.ops.create_uvsphere(b,u_segments=u,v_segments=u*3//5,radius=1)
    if only: bmesh.ops.bisect_plane(b,geom=b.verts[:]+b.edges[:]+b.faces[:],plane_co=only[0],plane_no=only[1],clear_inner=True)
    b.verts.index_update(); vs=[]
    for v in b.verts:
        p=V((v.co.x*r[0],v.co.y*r[1],v.co.z*r[2]))
        if f: p*=1+.035*noise.noise(V((abs(v.co.x),v.co.y,v.co.z))*3+V(c)*7)
        if floor is not None: p.z=max(p.z,floor)
        vs.append(V(c)+rot@p)
    add(vs,[[v.index for v in q.verts] for q in b.faces],m,not f); b.free()
def patch(c,r,way,angle,m,lift=1.015,rot=None,flat=None,above=None):
    """Lies on an ellipsoid like a sticker, round the direction way"""
    f=FLAT if flat is None else flat; rot=rot or Matrix.Identity(3); w=turn(way); n=7 if f else 36 if not LOW else 20 if LOW<2 else 10; k=2 if f else 9 if not LOW else 4 if LOW<2 else 2; lift+=.012*(LOW and max(r)>.2); vs=[V((0,0,1))]; fs=[]
    for i in range(1,k+1):
        a=math.radians(angle)*i/k
        vs+=[V((math.sin(a)*math.cos(t),math.sin(a)*math.sin(t),math.cos(a))) for t in(2*math.pi*j/n for j in range(n))]
    out=[]
    for i,v in enumerate(vs):
        d=w@v; l=lift-(.02 if i>=1+n*(k-1) else 0); p=V((d.x*r[0],d.y*r[1],d.z*r[2]))*l
        if above is not None: p.z=max(p.z,above)
        out.append(V(c)+rot@p)
    fs=[[0,1+j,1+(j+1)%n] for j in range(n)]+[[1+n*(i-1)+j,1+n*i+j,1+n*i+(j+1)%n,1+n*(i-1)+(j+1)%n] for i in range(1,k) for j in range(n)]
    add(out,fs,m,not f)
def cat(P,n):
    """More points along the same way, on a smooth curve"""
    if n<2 or len(P)<3: return P
    Q=[P[0]*2-P[1]]+P+[P[-1]*2-P[-2]]; o=[]
    for i in range(1,len(Q)-2):
        a,b,c,d=Q[i-1:i+3]
        for j in range(n):
            t=j/n; o.append(.5*((2*b)+(c-a)*t+(2*a-5*b+4*c-d)*t*t+(3*b-a-3*c+d)*t**3))
    return o+[P[-1]]
def tube(pts,rad,m,sides=None,flat=None,wide=1,up=None):
    """Round along points, with round ends"""
    f=FLAT if flat is None else flat; P=cat([V((*V(p),r)) for p,r in zip(pts,rad)],1 if f else 7 if not LOW else 2 if LOW<2 else 1); C=[p.xyz for p in P]; R=[p[3] for p in P]; sides=(7 if f else 20) if not sides else sides
    if LOW: sides=(6 if max(rad)<.024 else 10) if LOW<2 else 5
    T=[(C[min(i+1,len(C)-1)]-C[max(i-1,0)]).normalized() for i in range(len(C))]
    n=V(up) if up else V((1,0,0)); n=(n-T[0]*n.dot(T[0])); n=n.normalized() if n.length>.05 else (V((0,1,0))-T[0]*T[0].y).normalized(); rings=[]
    ends=[] if f else [.35,.7,.92]
    def ring(c,t,r):
        s=t.cross(n); rings.append([c+(n*math.cos(a)*wide+s*math.sin(a))*r for a in(2*math.pi*j/sides for j in range(sides))])
    for e in([.6] if f else [.25,.6,.88] if not LOW else [.4,.85] if LOW<2 and max(rad)>.024 else [.7]): ring(C[0]-T[0]*R[0]*math.sqrt(1-e*e)*(.6 if f else 1),T[0],R[0]*e)
    for c,t,r in zip(C,T,R): n=(n-t*n.dot(t)).normalized(); ring(c,t,r)
    for e in([.6] if f else [.88,.6,.25] if not LOW else [.85,.4] if LOW<2 and max(rad)>.024 else [.7]): ring(C[-1]+T[-1]*R[-1]*math.sqrt(1-e*e)*(.6 if f else 1),T[-1],R[-1]*e)
    vs=[v for q in rings for v in q]; k=len(rings)
    fs=[[i*sides+j,(i+1)*sides+j,(i+1)*sides+(j+1)%sides,i*sides+(j+1)%sides] for i in range(k-1) for j in range(sides)]+[list(range(sides)),[(k-1)*sides+j for j in range(sides)]]
    add(vs,fs,m,not f)
def lathe(prof,m,M=None,squash=1,flat=None,sides=None,wave=None):
    """Turned round the z axis. prof: (radius, height). m: a material, or one for each step of the profile"""
    f=FLAT if flat is None else flat; sides=sides or (10 if f else 48 if not LOW else 32); k=1 if f or isinstance(m,list) else 6 if not LOW else 2
    P=[(p.x,p.y) for p in cat([V((r,z,0)) for r,z in prof],k)]; M=M or Matrix.Identity(4); vs=[]
    for i,(r,z) in enumerate(P):
        for j in range(sides):
            a=2*math.pi*(j+(.5 if f else 0))/sides; w=wave(a,i/(len(P)-1)) if wave else 0
            vs.append(M@V((max(r+w,0)*math.cos(a),max(r+w,0)*math.sin(a)*squash,z)))
    for i in range(len(P)-1):
        fs=[[j,sides+j,sides+(j+1)%sides,(j+1)%sides] for j in range(sides)] if not(f and i%2) else [[j,sides+j,sides+(j+1)%sides,(j+1)%sides] for j in range(sides)]
        if f: fs=[t for j,q in enumerate(fs) for t in(((q[0],q[1],q[2]),(q[0],q[2],q[3])) if (j+i)%2 else ((q[0],q[1],q[3]),(q[1],q[2],q[3])))]
        ring=vs[i*sides:(i+2)*sides]
        if callable(m): # A colour for every face
            for q in fs: add([ring[x] for x in q],[list(range(len(q)))],m(sum((ring[x] for x in q),V())/len(q)),not f)
        else: add(ring,[list(q) for q in fs],m if isinstance(m,str) else m[i],not f)
def ringof(c,R,r,m,way=(0,0,1),squash=1):
    rot=turn(way); n=14 if FLAT else 40 if not LOW else 12 if LOW<2 else 8; q=6 if FLAT else 12 if not LOW else 5 if r>.013 and LOW<2 else 4 if LOW<2 else 3; vs=[]
    for i in range(n):
        a=2*math.pi*i/n
        for j in range(q):
            b=2*math.pi*j/q; vs.append(V(c)+rot@V(((R+r*math.cos(b))*math.cos(a),(R+r*math.cos(b))*math.sin(a)*squash,r*math.sin(b))))
    add(vs,[[i*q+j,((i+1)%n)*q+j,((i+1)%n)*q+(j+1)%q,i*q+(j+1)%q] for i in range(n) for j in range(q)],m)
def box(c,s,m,rot=None,soft=.012):
    b=bmesh.new(); bmesh.ops.create_cube(b,size=1)
    for v in b.verts: v.co=V((v.co.x*s[0],v.co.y*s[1],v.co.z*s[2]))
    bmesh.ops.bevel(b,geom=b.edges[:],offset=soft,segments=1 if FLAT else 3,affect='EDGES',profile=.5); b.verts.index_update()
    add([V(c)+(rot@v.co if rot else v.co) for v in b.verts],[[v.index for v in f.verts] for f in b.faces],m,False); b.free()

# ---- Limbs ----
def bend(a,b,l1,l2,hint):
    """Where the elbow or the knee goes, and where the end really gets to"""
    d=b-a; L=max(d.length,1e-5); top=(l1+l2)*.995; u=d/L
    if L>top: b=a+u*top; L=top
    x=max(min((l1*l1-l2*l2+L*L)/(2*L),l1),-l1); h=V(hint); h=h-u*h.dot(u); h=h.normalized() if h.length>1e-4 else V((0,1,0))
    return a+u*x+h*math.sqrt(max(l1*l1-x*x,0)),b
def hand(w,d,n,k,s,m,curl=.35,fingers=3,glove=None,thumb=False):
    """At the wrist w, pointing along d, its palm towards n. k: 1 right, -1 left"""
    d=V(d).normalized(); n=V(n); n=(n-d*n.dot(d)).normalized(); t=d.cross(n)*k; m=glove or m
    if glove: tube([w-d*.045*s,w-d*.005*s],[.040*s,.046*s],glove)
    ell(w+d*.045*s,(.052*s,.030*s,.052*s),m,Matrix((t,n,d)).transposed() if t.cross(n).dot(d)>0 else Matrix((-t,n,d)).transposed(),flat=False)
    for i in range(fingers):
        o=(i-(fingers-1)/2)*.034*s; a=w+d*.075*s+t*o; ang=curl*1.9; l=.036*s*(1.12 if i==1 else 1)
        e=a+(d*math.cos(ang*.45)+n*math.sin(ang*.45)+t*o*2)*l; g=e+(d*math.cos(ang*1.3)+n*math.sin(ang*1.3)+t*o*1.2)*l
        tube([a,e,g],[.0185*s,.018*s,.0155*s],m,10 if not FLAT else 5)
    a=w+d*.028*s+t*.040*s; e=a+(t*.8+d*.5+n*.25).normalized()*.036*s; g=e+(d*.9+t*.25+n*(.2+curl)).normalized()*.030*s
    if thumb: e=a+(t+d*.15).normalized()*.030*s; g=e+(t-d*.20).normalized()*.028*s
    tube([a,e,g],[.020*s,.022*s,.0205*s],m,10 if not FLAT else 5)
def boot(a,f,u,s,m,sole='sole',shaft=.07,cuff=None,toe=None):
    """From the ankle a. f: where the toes point, u: up the leg"""
    f=V(f).normalized(); u=V(u); u=(u-f*u.dot(f)).normalized(); r=turn(u,f); at=lambda x,y,z:V(a)+r@V((x,y,z))*s
    ell(at(0,.045,-.022),(.058*s,.105*s,.060*s),m,r,floor=-.030*s,flat=False if not FLAT else None)
    if toe: patch(at(0,.045,-.022),(.058*s,.105*s,.060*s),(0,1,.18),48,toe,1.03,r,above=-.022*s)
    ell(at(0,.045,-.054),(.064*s,.112*s,.030*s),sole,r,floor=-.012*s,flat=False if not FLAT else None)
    tube([at(0,-.012,-.01),at(0,-.012,shaft)],[.050*s,.050*s],m)
    if cuff: ringof(at(0,-.012,shaft+.008),.046*s,.015*s,cuff,u)
def bare(a,f,u,s,m,toes=3,claw=None):
    f=V(f).normalized(); u=V(u); u=(u-f*u.dot(f)).normalized(); r=turn(u,f); at=lambda x,y,z:V(a)+r@V((x,y,z))*s
    ell(at(0,.035,-.028),(.056*s,.088*s,.050*s),m,r,floor=-.034*s,flat=False if not FLAT else None)
    for i in range(toes):
        x=(i-(toes-1)/2)*.044; tube([at(x*.8,.085,-.040),at(x*1.35,.135-.25*abs(x),-.043)],[.026*s,.021*s],claw or m,8 if not FLAT else 6)

# ---- Eyes: as in the game, white balls with a blue iris that can look about, and lids ----
def eyes(M,at,r,look,lid,lids=52,brow=0,flat_ok=False,stalk=None):
    """M: where the head is. lids: how far down they come, brow: slanted in (angry) or out (kind)"""
    global LOW
    R=M.to_3x3(); was,LOW,first=LOW,False,len(PARTS)
    for k in(-1,1):
        c=M@V((at[0]*k,at[1],at[2])); L=V(look).normalized(); L=(L+R@V((.10*k,0,0))).normalized()
        ell(c,(r,r,r),'white',flat=False); patch(c,(r,r,r),L,36,'iris',1.012,flat=False); patch(c,(r,r,r),L,19,'pupil',1.026,flat=False)
        patch(c,(r,r,r),L+V((.20,-.02,.30)),6,'white',1.040,flat=False)
        patch(c,(r,r,r),R@V((brow*k,-.35,1)),lids,lid,1.07,flat=False)
    LOW=was; eyes.count=sum(len(q)-2 for p in PARTS[first:] for q in p[1])

# ---- The designs. Each gives its joints, and a function that builds what is not a limb, for a body moved by M ----
LEAN=lambda a,p:Matrix.Translation(p)@Matrix.Rotation(-math.radians(a),4,'X')@Matrix.Translation(-V(p))
def moved(M,build):
    """Whatever build adds, moved by M"""
    n=len(PARTS); build()
    for i in range(n,len(PARTS)): v,f,m,s=PARTS[i]; PARTS[i]=([M@p for p in v],f,m,s)
def capof(c,a,b,m,spots,spot,under,tilt=0,size=1,ang=15):
    """A mushroom's cap: a dome with a rolled rim, gills below, and round spots"""
    T=Matrix.Translation(c)@Matrix.Rotation(math.radians(tilt),4,'X')
    def go():
        arc=[(a*math.cos(math.radians(t)),b*math.sin(math.radians(t))) for t in((90,72,54,36,18,0) if FLAT else (90,80,70,60,50,40,30,20,10,0))]
        lathe(arc+[(a*.985,-b*.10),(a*.90,-b*.13)],m); lathe([(a*.91,-b*.13),(a*.62,-b*.02),(a*.30,b*.05)],under)
        for x,z,g in spots: patch((0,0,0),(a,a,b),(math.sin(math.radians(x))*math.cos(math.radians(z)),math.cos(math.radians(x))*math.cos(math.radians(z)),math.sin(math.radians(z))),ang*g,spot,1.018,above=.0)
    moved(T,go)
SPOTS=[(0,42,1.15),(62,34,1.0),(122,40,1.1),(180,36,1.0),(238,40,1.1),(298,34,1.0),(30,8,.62),(92,8,.70),(150,9,.62),(212,8,.7),(268,9,.62),(330,8,.7),(20,86,1.05)]

def spec(design,who):
    """hip and shoulder: right side, at rest. leg and arm: lengths of their two halves. seat: how high the body's underside is"""
    if design=='a':
        r=.265 if who=='Tomo' else .295; z=.225+r
        return dict(hip=(.115,0,z-r*.86),shoulder=(r*.93,.02,z-.015),leg=(.105,.105),arm=(.155,.150),seat=z-r,hs=1.18,fs=1.12,r=r,z=z,ankle=.075)
    if design=='d':
        r=.250 if who=='Tomo' else .272; z=.325+r
        return dict(hip=(.108,0,z-r*.80),shoulder=(r*.93,.02,z+.005),leg=(.158,.152),arm=(.160,.150),seat=z-r,hs=1.28,fs=1.30,r=r,z=z,ankle=.082)
    if design=='b':
        return dict(hip=(.066,0,.285),shoulder=(.130,0,.455),leg=(.120,.115),arm=(.135,.130),seat=.235,hs=.92,fs=.92,ankle=.066)
    if design=='c':
        q={'Tomo':dict(hip=(.080,0,.235),shoulder=(.125,.02,.470),leg=(.100,.100),arm=(.150,.150),seat=.185,hs=1.05,fs=1.12),
           'Yaro':dict(hip=(.085,0,.300),shoulder=(.150,.0,.560),leg=(.135,.135),arm=(.200,.195),seat=.240,hs=1.25,fs=1.25),
           'Ojo':dict(hip=(.080,0,.275),shoulder=(.160,.05,.500),leg=(.120,.120),arm=(.155,.150),seat=.215,hs=.98,fs=1.02)}[who]; q['ankle']=.070*q['fs']; return q

def wingcases(C,r,wide):
    """Ojō's shell: two halves that lie closed on her back, or swing up (wide: 0 to 1) with thin wings spread below"""
    w=V((0,-.80,.60)); top=V((0,.60,.80))
    for k in(-1,1):
        b=bmesh.new(); n=(40,24) if not LOW else (28,16) if LOW<2 else (14,8); bmesh.ops.create_uvsphere(b,u_segments=n[0],v_segments=n[1],radius=1)
        for co,no in((w*.16,w),(V((.012*k,0,0)),V((k,0,0)))): bmesh.ops.bisect_plane(b,geom=b.verts[:]+b.edges[:]+b.faces[:],plane_co=co,plane_no=no,clear_inner=True)
        b.verts.index_update(); hinge=C+(top*.86+w*.48+V((.16*k,0,0)))*r
        R=Matrix.Rotation(k*math.radians(54*wide),3,w)@Matrix.Rotation(-math.radians(30*wide),3,'X') if wide else Matrix.Identity(3)
        at=lambda p:hinge+R@(p-hinge)+(top*.02+w*.05)*r*wide; fs=[[v.index for v in f.verts] for f in b.faces]
        add([at(C+v.co*1.10*r) for v in b.verts],fs,'jade'); add([at(C+v.co*1.055*r) for v in b.verts],[f[::-1] for f in fs],'jadedark')
        rim=[V((math.cos(a)*k,0,0))*math.sqrt(1-.16**2)+top*math.sin(a)*math.sqrt(1-.16**2)+w*.16 for a in(math.radians(q) for q in(-88,-60,-30,0,30,60,88))]
        tube([at(C+p*1.078*r) for p in rim],[.011]*7,'jadedark')
        for d,g in(((.55,-.80,.36),12),((.40,-.72,-.42),8)):
            n=len(PARTS); patch(C,(1.10*r,)*3,(d[0]*k,d[1],d[2]),g,'jadelight',1.012)
            v,f,m,sm=PARTS[n]; PARTS[n]=([at(p) for p in v],f,m,sm)
        b.free()
        if wide: # Wings: a long one in front, a short one behind it
            root=C+(w*.92+top*.30+V((.20*k,0,0)))*r
            for along,back,L,W in((V((.93*k,-.06,.30)),V((.10*k,-1,-.10)),.66,.27),(V((.80*k,-.62,-.02)),V((-.25*k,-.80,-.25)),.42,.22)):
                along.normalize(); back=(back-along*back.dot(along)).normalized(); at2=lambda x,y:root+along*L*x+back*W*y+V((0,0,.05*math.sin(x*2.6)))
                edge=[(0,-.05),(.25,-.16),(.55,-.20),(.85,-.10),(1,.16),(.96,.48),(.78,.78),(.52,.90),(.26,.70),(.06,.28)]; pts=cat([V((*e,0)) for e in edge+[edge[0]]],4)[:-1]
                add([at2(.45,.28)]+[at2(p.x,p.y) for p in pts],[[0,1+i,1+(i+1)%len(pts)] for i in range(len(pts))],'wing')
                tube([at2(*e) for e in edge[:5]],[.010,.009,.008,.006,.004],'jadelight')
                for e in((.92,.50),(.72,.76),(.45,.84)): tube([at2(.04,.02),at2(e[0]*.5,e[1]*.38),at2(*e)],[.006,.005,.003],'jadelight')
    if True: # Feelers
        for k in(-1,1): tube([C+V((.20*k,.46,.86))*r,C+V((.33*k,.62,1.22))*r,C+V((.56*k,.72,1.42))*r],[.014,.012,.011],'jadedark'); ell(C+V((.59*k,.74,1.45))*r,(.030,)*3,'jade')

def body(design,who,s,M,look,mood):
    R=M.to_3x3(); lids,brow=mood
    if design=='a':
        r=s['r']; C=V((0,0,s['z'])); skin='cream' if who=='Tomo' else 'yellow'
        def go():
            ell(C,(r,r,r),skin)
            if who=='Yaro': ell(C+V((0,-.25*r,.36*r)),(.21*r,1.10*r,1.02*r),'blue')
            if who=='Ojo':
                w=V((0,-.80,.60)); ell(C,(1.09*r,)*3,'blue',only=(w*.18,w)); ringof(C+w*.18*r,1.055*r,.030*r,'bluedark',w) # A shell all over her back, in two halves
                tube([C+(w*math.cos(a)+V((0,.60,.80))*math.sin(a))*1.085*r for a in(-1.25,-.8,-.4,0,.4,.8,1.25)],[.010]*7,'bluedark',10)
                for k in(-1,1): patch(C,(1.09*r,)*3,(.55*k,-.78,.42),13,'bluelight',1.012)
                for k in(-1,1): tube([C+V((.20*r*k,.42*r,.90*r)),C+V((.34*r*k,.60*r,1.22*r)),C+V((.56*r*k,.80*r,1.38*r))],[.013,.010,.010],'bluedark'); ell(C+V((.58*r*k,.83*r,1.39*r)),(.026,.026,.026),'blue')
            if who=='Tomo': capof(C+V((0,-.10*r,.42*r)),1.32*r,1.14*r,'red',SPOTS,'spot','gill',tilt=5)
        moved(M,go); eyes(M,(r*.3333,r*.80,s['z']+(.0 if who=='Tomo' else .06)*r),r*.25,look,skin,lids,brow)
    if design=='d':
        r=s['r']; C=V((0,0,s['z'])); pose=figure.pose; skin='cream' if who=='Tomo' else 'yellow'
        def go():
            ell(C,(r,r,r),skin)
            if who=='Yaro' and pose.get('flat'): # Rolling: the hair lies down along the body
                for x in(-.042,0,.042): tube([C+V((x,math.sin(q)*r,math.cos(q)*r)) for q in(.62,.25,-.15,-.60,-1.05,-1.5)],[.022,.030,.032,.030,.024,.006],'blue')
            elif who=='Yaro':
                # A crest of thick locks that sweep back, the tallest near the front, on a ridge down to the neck
                tube([C+V((0,math.sin(a),math.cos(a)))*r*.985 for a in(.62,.25,-.15,-.55,-.95)],[.022,.036,.040,.036,.018],'blue',wide=.85,up=(1,0,0))
                for a,l,w in((30,.140,.050),(6,.185,.060),(-20,.170,.058),(-46,.125,.050)):
                    a=math.radians(a); d=V((0,math.sin(a),math.cos(a))); b=V((0,-d.z,d.y)); o=C+d*r*.95
                    tube([o,o+d*l*.55+b*l*.06,o+d*l*.95+b*l*.42,o+d*l*1.02+b*l*.95],[w,w*.92,w*.60,w*.10],'blue',wide=.62,up=(1,0,0))
            if who=='Tomo':
                q=pose.get('squash',1); capof(C+V((0,-.08*r,.44*r)),1.34*r/math.sqrt(q),1.16*r*q,'red',SPOTS,'spot','gill',tilt=4)
            if who=='Ojo': wingcases(C,r,pose.get('wings',0))
        moved(M,go); eyes(M,(r*.3333,r*.80,s['z']+(-.04 if who=='Tomo' else .05)*r),r*.27,look,skin,lids,brow)
    if design=='b':
        skin='cream' if who=='Tomo' else 'yellow'; H=V((0,.015,.690)); r=.200 if who!='Tomo' else .185
        if who=='Tomo': H.z=.655
        coat={'Tomo':'moss','Yaro':'orange','Ojo':'paint'}[who]; trousers={'Tomo':'leather','Yaro':'slate','Ojo':'paint'}[who]
        def go():
            lathe([(.02,.222),(.085,.228),(.120,.265),(.122,.310)],trousers,squash=.84); ringof((0,0,.306),.116,.013,'leatherdark',squash=.84); box((0,.106,.306),(.040,.016,.030),'brass',soft=.004)
            lathe([(.126,.296),(.128,.330),(.130,.390),(.122,.445),(.085,.490),(.055,.505)],coat,squash=.84)
            ell(H,(r,r*.97,r*.94),skin)
            if who=='Yaro':
                for i in range(7): # A crest of tufts, from the brow down the neck
                    a=math.radians(38-i*27); d=V((0,math.sin(a),math.cos(a))); l=(.080,.115,.135,.130,.110,.085,.055)[i]; o=H+V((0,d.y*r*.93,d.z*r*.90)); b=V((0,-.45,.18))
                    tube([o,o+d*l*.55+b*l*.15,o+d*l+b*l*.55],[.056,.046,.010],'blue' if i%2==0 else 'bluelight',12,wide=.62,up=(1,0,0))
                ringof((0,0,.488),.078,.030,'blue',squash=.9); tube([(-.05,-.075,.480),(-.075,-.15,.430),(-.060,-.19,.350)],[.026,.030,.012],'blue',wide=1.5) # His scarf
                for k in(-1,1): box((.066*k,.105,.385),(.048,.018,.040),'orange',soft=.005); box((.066*k,.114,.400),(.050,.010,.010),'leatherdark',soft=.003)
                box((0,.108,.395),(.012,.012,.150),'brass',soft=.003)
            if who=='Ojo': # Goggles, pushed up
                g=H+V((0,0,.085)); ringof(g,r*.925,.011,'leatherdark',(0,-.25,1),.98)
                for k in(-1,1): e=H+V((.062*k,r*.82,.118)); w=V((.25*k,1,.62)); ringof(e+w.normalized()*.012,.040,.011,'brass',w); ell(e+w.normalized()*.004,(.038,.038,.016),'glass',turn(w))
            if who=='Ojo':
                for k in(-1,1): # Wing cases on her back, which could open
                    ell((.056*k,-.112,.385),(.080,.060,.150),'blue',turn((.10*k,.18,1))); ell((.062*k,-.165,.420),(.018,.012,.030),'bluelight',turn((.10*k,.18,1)))
                    tube([H+V((.055*k,.03,r*.88)),H+V((.090*k,.05,r*1.28)),H+V((.150*k,.085,r*1.46))],[.011,.009,.009],'bluedark'); ell(H+V((.156*k,.088,r*1.48)),(.024,.024,.024),'blue')
                ell(H+V((0,-.045,.022)),(r*1.05,r*.98,r*.97),'blue',only=(V((0,-.10,.10)),V((0,-.80,.42)))) # A hood of shell
                lathe([(.085,.486),(.106,.500),(.090,.522),(.060,.515)],'rose',squash=.9); box((0,.110,.395),(.012,.010,.150),'brass',soft=.003)
                for k in(-1,1): tube([(.105*k,.030,.475),(.088*k,.092,.410),(.095*k,.088,.330)],[.012,.012,.012],'leatherdark')
            if who=='Tomo':
                capof(H+V((0,-.012,.060)),.300,.225,'red',SPOTS,'spotpale','gill',tilt=6)
                lathe([(.060,.512),(.105,.490),(.150,.430),(.182,.352),(.176,.350),(.10,.42)],'moss',squash=.92,wave=lambda a,t:.008*t*math.sin(9*a)); lathe([(.060,.520),(.092,.508),(.086,.480)],'mossdark'); ell((0,.092,.482),(.018,.010,.018),'brass')
                tube([(-.080,.055,.500),(-.02,.140,.445),(.075,.160,.385),(.180,.070,.330)],[.010]*4,'leatherdark'); box((.186,.0,.290),(.055,.120,.095),'leather',soft=.012); box((.218,.0,.310),(.010,.110,.052),'leatherdark',soft=.004); ell((.224,0,.290),(.006,.010,.010),'brass')
        moved(M,go); eyes(M,(r*.40,r*.80+.015,H.z-.012),r*.27,look,skin,lids,brow)
        def smile(): z=H.z-r*.50; tube([(-.034,.015+r*.835,z+.010),(0,.015+r*.865,z),(.034,.015+r*.835,z+.010)],[.0045,.0055,.0045],'leatherdark',8,flat=False)
        moved(M,smile)
    if design=='c':
        if who=='Tomo':
            def go():
                lathe([(.02,.175),(.105,.180),(.150,.225),(.150,.300),(.128,.400),(.122,.500),(.128,.600),(.150,.690)],'cream');
                lathe([(.118,.445),(.150,.425),(.196,.375),(.205,.350),(.190,.352),(.128,.42)],'spotpale',wave=lambda a,t:.014*t*math.sin(5*a),sides=15) # The ring that a real one has, worn like a skirt
                capof((0,-.015,.690),.335,.290,'red',SPOTS,'spotpale','gill',tilt=7)
            moved(M,go); eyes(M,(.062,.112,.570),.054,look,'cream',lids,brow); moved(M,lambda:tube([(-.030,.123,.497),(0,.130,.490),(.030,.123,.497)],[.004,.007,.004],'leatherdark',6))
        if who=='Yaro':
            def go():
                lathe([(.02,.225),(.115,.235),(.165,.300),(.168,.370),(.142,.470),(.138,.560),(.182,.650),(.192,.730),(.150,.815),(.080,.850),(.01,.858)],lambda c:'yellowlight' if c.y>.06 and c.z<.50 and abs(c.x)<.115 else 'yellow',squash=.92,sides=12)
                for i,(y,z,ay,az,l) in enumerate(((.115,.800,.55,.85,.12),(.050,.845,.22,1,.19),(-.030,.850,-.12,1,.23),(-.100,.800,-.50,.90,.22),(-.140,.710,-.80,.62,.19),(-.140,.600,-.95,.32,.15),(-.145,.490,-1,.05,.12),(-.165,.385,-1,-.12,.09))):
                    d=V((0,ay,az)).normalized(); q=V((0,-d.z,d.y)); o=V((0,y,z))-d*.03; w=.060; t=.030+.006*(i<5); m='blue' if i%2 else 'bluelight'
                    add([o+q*w,o-q*w,o+V((t,0,0)),o-V((t,0,0)),o+d*l+q*.030],[[0,2,4],[2,1,4],[1,3,4],[3,0,4],[0,3,1,2]],m,False)
                tube([(0,-.130,.290),(0,-.230,.250),(0,-.300,.290)],[.060,.036,.010],'yellow')
            moved(M,go); eyes(M,(.076,.152,.725),.064,look,'yellow',lids,brow); moved(M,lambda:tube([(-.075,.150,.632),(-.030,.176,.612),(.040,.174,.612),(.085,.146,.642)],[.005,.008,.008,.005],'leatherdark',6))
        if who=='Ojo':
            def go():
                lathe([(.02,.205),(.120,.215),(.168,.290),(.176,.390),(.150,.490),(.090,.550)],'yellow',squash=.88)
                ell((0,.045,.665),(.172,.150,.150),'yellow')
                for z in(.290,.355,.420): tube([(-.105,.118 if z<.4 else .112,z+.012),(0,.158 if z<.4 else .148,z),(.105,.118 if z<.4 else .112,z+.012)],[.008,.011,.008],'spot',5)
                for k in(-1,1):
                    ell((.082*k,-.100,.385),(.135,.115,.235),'blue',turn((.10*k,.14,1))); ell((.105*k,-.196,.440),(.035,.020,.060),'bluelight',turn((.10*k,.14,1))); ell((.085*k,-.190,.310),(.024,.024,.032),'bluelight',turn((.10*k,.14,1)))
                ell((0,-.020,.690),(.200,.165,.170),'bluedark',only=(V((0,.10,.25)),V((0,-.72,.55))))
                for k in(-1,1): tube([(.060*k,.090,.800),(.105*k,.150,.880),(.175*k,.190,.915),(.235*k,.195,.890)],[.014,.011,.010,.012],'bluedark',5); [ell((.235*k+.022*j*k,.195,.885-.018*j),(.020,.013,.026),'spot') for j in(0,1,2)]
            moved(M,go); eyes(M,(.078,.160,.690),.062,look,'yellow',lids,brow); moved(M,lambda:tube([(-.036,.178,.596),(0,.190,.584),(.036,.178,.596)],[.005,.007,.005],'leatherdark',6))

LIMB={'a':{'Tomo':('cream','cream','leather','creamdark'),'Yaro':('yellow','yellow','orange','white'),'Ojo':('yellow','yellow','teal','white')},
 'b':{'Tomo':('moss','leather','leatherdark','leather'),'Yaro':('orange','slate','leather','leatherdark'),'Ojo':('paint','paint','leather','rose')}}
MOODS={'calm':(50,0),'keen':(38,0),'cool':(60,-.30),'kind':(46,.12),'brave':(56,-.45)}

def settle(who,place=Matrix.Identity(4)):
    """Turns PARTS into objects, one for each colour"""
    made=[]
    vs,groups=[],{}
    for v,f,m,sm in PARTS:
        g=groups.setdefault((m,sm),([],[])); o=len(g[0]); g[0].extend(v); g[1].extend([[i+o for i in q] for q in f])
    for (m,sm),(v,f) in groups.items():
        me=bpy.data.meshes.new(who); me.from_pydata(v,[],f); b=bmesh.new(); b.from_mesh(me); bmesh.ops.remove_doubles(b,verts=b.verts,dist=1e-5); bmesh.ops.recalc_face_normals(b,faces=b.faces); b.to_mesh(me); b.free()
        me.materials.append(mat(m)); me.polygons.foreach_set('use_smooth',[sm]*len(me.polygons)); o=bpy.data.objects.new(who,me); o.matrix_world=place; bpy.context.scene.collection.objects.link(o); made.append(o)
    return made

def figure(design,who,pose,place=Matrix.Identity(4),look=None):
    """Builds one, and gives the names of its legs' and body's parts for the checks"""
    global FLAT,LOW,PARTS
    figure.pose=pose; PARTS=[]; LOW=design=='d'; FLAT=design=='c'; made=[]
    if design=='now':
        FLAT=False; q={'Tomo':1.625,'Yaro':1.3333,'Ojo':1.42}[who]; r=1/(1+q); C=V((0,0,r)); skin='cream' if who=='Tomo' else 'yellow'
        if pose.get('sit'): C.z=r
        ell(C,(r,r,r),skin)
        if who=='Yaro': ell(C+V((0,-.25*r,.3333*r)),(.25*r,1.125*r,r),'blue')
        if who=='Ojo': ell(C+V((0,-.3333*r,.3333*r)),(1.125*r,1.125*r,.25*r),'blue',turn((0,-.7,.7)))
        if who=='Tomo': capof(C+V((0,-.25*r,.625*r)),1.25*r,r,'red',SPOTS,'spot','gill')
        eyes(Matrix.Translation(C),(r*.3333,.8*r,.025*r),.25*r,look or (0,1,0),skin,40)
    else:
        s=spec(design,who); W3=place.to_3x3().normalized(); sit=pose.get('sit'); lean=pose.get('lean',0); drop=pose.get('drop',0)
        hip=V((0,0,s['hip'][2])); base=Matrix.Translation((0,pose.get('shift',0),(-s['seat']+pose['up'] if sit else drop)))
        M=base@LEAN(lean,hip)
        if pose.get('roll'): M=base@Matrix.Translation(hip)@Matrix.Rotation(math.radians(pose['roll']),4,'Y')@Matrix.Translation(-hip)@LEAN(lean,hip)
        body(design,who,s,M,look or pose.get('look',(0,1,0)),MOODS[pose.get('mood',{'Tomo':'kind','Yaro':'cool','Ojo':'keen'}[who])]); n=len(PARTS)
        arm,thigh,shoe,cuff=LIMB.get(design,{}).get(who,('','','','')); la,ll=sum(s['arm']),sum(s['leg'])
        for k,side in((1,'R'),(-1,'L')):
            flip=lambda v:V((v[0]*k,v[1],v[2]))
            sh=M@flip(s['shoulder']); hp=M@flip(s['hip'])
            h=pose['hand'+side]; f=pose['foot'+side]
            wrist=V(h['at']) if h.get('world') else sh+flip(h['at'])*la
            if h.get('world'): wrist=wrist-V(h['d']).normalized()*.06*s['hs']
            elbow,wrist=bend(sh,wrist,*s['arm'],flip(h.get('hint',(.5,-1,-.3))))
            if h.get('world'): figure.short=(wrist-(V(h['at'])-V(h['d']).normalized()*.06*s['hs'])).length
            if h.get('world') and (wrist-(V(h['at'])-V(h['d']).normalized()*.06*s['hs'])).length>.01: print('REACH',design,who,side,'short by',round((wrist-(V(h['at'])-V(h['d']).normalized()*.06*s['hs'])).length,3))
            d=flip(h['d']) if not h.get('world') else V(h['d']); nn=flip(h['n']) if not h.get('world') else V(h['n'])
            if sit: ankle=V((hp.x*f[0]+f[3]*k if len(f)>3 else hp.x*f[0],hp.y+f[1]*ll,f[2]+s['ankle']))
            else: ankle=V((hp.x*f[0],hp.y+f[1]*ll,s['ankle']+f[2]*ll))
            knee,ankle=bend(hp,ankle,*s['leg'],flip(pose.get('knee',(.25,1,.1))))
            tip=pose.get('tip'+side,0); toes=V((.18*k,math.cos(math.radians(tip)),math.sin(math.radians(tip)))); up=V((0,-math.sin(math.radians(tip)),math.cos(math.radians(tip))))
            if design=='a':
                tube([sh,elbow,wrist],[.040,.034,.033],arm); hand(wrist,d,nn,k,s['hs'],arm,h.get('curl',.3))
                tube([hp,knee,ankle],[.050,.043,.040],thigh); boot(ankle,toes,up,s['fs'],shoe,cuff=cuff,shaft=.045)
            if design=='d': # Hair, cap or shell, gloves, pads and shoes all in one colour
                main,dark,pale,skin={'Yaro':('blue','bluedark','white','yellow'),'Ojo':('jade','jadedark','white','yellow'),'Tomo':('red','reddark','spotpale','cream')}[who]
                tube([sh,elbow,wrist],[.038,.034,.033],skin); hand(wrist,d,nn,k,s['hs'],main,h.get('curl',.3),thumb=h.get('thumb'))
                q=(wrist-elbow).normalized(); [ringof(wrist-q*x,.035,.0155,m,q) for x,m in((-.012,pale),(.014,main),(.040,pale))]
                tube([hp,knee,ankle],[.047,.042,.040],skin)
                q=(ankle-hp).normalized(); front=(knee-(hp+ankle)/2); front=(V((0,1,.15))*.05+front); front=(front-q*front.dot(q)).normalized()
                ell(knee+front*.026,(.047,.054,.030),main,turn(front,q)); ringof(knee,.042,.011,dark,q)
                boot(ankle,toes,up,s['fs'],main,sole=pale,shaft=.040,cuff=pale,toe=pale)
                f1=toes.normalized(); u1=(up-f1*up.dot(f1)).normalized(); side=f1.cross(u1); S=s['fs']
                for x in(.052,.080): c=ankle+(f1*x+u1*(.040-.32*(x-.045)))*S; tube([c-side*.030*S-u1*.010*S,c,c+side*.030*S-u1*.010*S],[.0075*S]*3,pale)
            if design=='b':
                tube([sh,elbow,wrist],[.050,.043,.036],arm); hand(wrist,d,nn,k,s['hs'],'leather',h.get('curl',.3),glove='leather' if who!='Tomo' else 'cream')
                tube([hp,knee,ankle+up*.03],[.064,.056,.046],thigh); boot(ankle,toes,up,s['fs'],shoe,cuff=cuff,shaft=.075)
                if who=='Yaro': ell(knee+V((0,.030,.0)),(.038,.026,.042),'leather')
            if design=='c':
                a,l,ht,ft={'Tomo':('cream','cream','cream','creamdark'),'Yaro':('yellow','yellow','yellowlight','yellowlight'),'Ojo':('bluedark','bluedark','yellow','bluedark')}[who]; t={'Tomo':1.1,'Yaro':1.0,'Ojo':.88}[who]
                tube([sh,elbow,wrist],[.048*t,.036*t,.040*t],a); hand(wrist,d,nn,k,s['hs'],ht,h.get('curl',.3))
                tube([hp,knee,ankle],[.066*t,.046*t,.040*t],l); bare(ankle,toes,up,s['fs'],ft)
    made+=settle(who,place)
    low=min((v.z for p in PARTS for v in p[0]),default=0); high=max(v.z for p in PARTS for v in p[0]); wide=max(abs(v.x) for p in PARTS for v in p[0])
    print('SIZE',design,who,sum(len(q)-2 for p in PARTS for q in p[1]),'triangles, of them in the eyes',eyes.count,'low %.3f high %.3f half width %.3f'%(low,high,wide)); figure.verts=[place@v for p in PARTS for v in p[0]]
    return made

# ---- Poses. Hands from the shoulder in arm lengths, mirrored on the left; feet: (hips apart, forward, up) in leg lengths ----
def H(at,d,n=(-1,0,0),curl=.3,hint=(.5,-1,-.3)): return dict(at=at,d=d,n=n,curl=curl,hint=hint)
REST=H((.30,.06,-.90),(.12,.10,-1)); HIP=H((.42,.16,-.72),(-.75,.35,-.35),(-.3,-1,0),.5,(1,-.4,0)); WAVE=H((.55,.20,.72),(.18,.05,1),(0,1,0),.05,(1,-.3,-.6)); THUMB=dict(H((.62,.62,-.02),(-.35,.80,.12),(-1,-.1,0),1.0,(1,-.3,-.9)),thumb=True); FIST=H((.50,.10,-.72),(.10,.35,-1),(-1,0,0),1.0,(1,-.8,0))
STAND=dict(handR=REST,handL=REST,footR=(1.15,0,0),footL=(1.15,0,0))
P={'stand':STAND,'wave':{**STAND,'handR':WAVE,'mood':'kind'},'hips':{**STAND,'handR':HIP,'handL':HIP,'footR':(1.35,0,0),'footL':(1.35,0,0),'drop':-.004},
 'one':{**STAND,'handR':HIP,'handL':REST},
 'sporty':{**STAND,'handR':THUMB,'handL':FIST,'footR':(1.45,-.05,0),'footL':(1.45,.18,0),'drop':-.006,'mood':'brave'},
 'roll':dict(flat=True,handR=H((-.50,.92,-.22),(-1,.25,-.3),(0,-1,0),.6,(1,.3,-.2)),handL=H((-.50,.92,-.22),(-1,.25,-.3),(0,-1,0),.6,(1,.3,-.2)),footR=(1.0,.92,1.15),footL=(1.0,.92,1.15),tipR=78,tipL=78,knee=(.6,.6,-1),mood='brave'),
 'glide':dict(wings=1,lean=32,handR=H((.92,.30,.02),(1,.25,.05),(0,0,-1),.05,(0,-1,-.4)),handL=H((.92,.30,.02),(1,.25,.05),(0,0,-1),.05,(0,-1,-.4)),footR=(1.1,-.80,.62),footL=(1.0,-.66,.40),tipR=-62,tipL=-55,knee=(.1,.3,-1),mood='keen'),
 'flip':dict(squash=.62,handR=H((.85,.10,.30),(.9,.1,.4),(0,1,0),.05,(1,-.3,-.5)),handL=H((.85,.10,.30),(.9,.1,.4),(0,1,0),.05,(1,-.3,-.5)),footR=(1.5,.10,.30),footL=(1.5,.10,.30),tipR=10,tipL=10,mood='keen'),
 'walk':dict(handR=H((.22,.55,-.70),(0,.65,-.75)),handL=H((.22,-.55,-.72),(0,-.45,-.9)),footR=(.9,-.52,.28),footL=(.9,.50,.0),tipR=-32,tipL=12,lean=5,drop=-.018),
 'run':dict(handR=H((.30,.60,-.22),(-.15,.75,.60),(-1,0,0),.9,(.5,-.5,-1)),handL=H((.25,-.72,-.30),(0,.25,-1),(-1,0,0),.9,(.4,-1,.4)),footR=(.8,-.88,.46),footL=(.8,.62,.22),tipR=-75,tipL=18,lean=20,drop=.035,mood='keen'),
 'jump':dict(handR=H((.55,.25,.78),(.3,.1,1),(0,1,0),.1,(1,-.4,-.4)),handL=H((.75,.20,.55),(.5,.1,1),(0,1,0),.1,(1,-.4,-.4)),footR=(1.2,-.30,1.55),footL=(1.0,.50,2.0),tipR=-35,tipL=5,lean=-6,drop=.33,mood='keen'),
 'tuck':dict(handR=H((-.05,.80,-.45),(-.8,.35,-.5),(0,-1,0),.7,(1,.2,.1)),handL=H((-.05,.80,-.45),(-.8,.35,-.5),(0,-1,0),.7,(1,.2,.1)),footR=(1.05,.62,.55),footL=(1.05,.62,.55),tipR=20,tipL=20,lean=38,drop=-.02,knee=(.1,1,.8),mood='brave')}

# ---- Vehicles ----
def vehicle(name):
    before=set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=ROOT+'bin/models/%s.glb'%name); bpy.context.view_layer.update(); new=[o for o in bpy.data.objects if o not in before]; at={}
    for o in new:
        n=o.name.split('.')[0]
        if n.startswith('col_'): o.hide_render=True
        elif o.type=='EMPTY': at[n]=o.matrix_world.translation.copy()
        if o.type=='MESH' and n.startswith('Glass'):
            for m in o.data.materials: b=m.node_tree.nodes['Principled BSDF']; b.inputs['Alpha'].default_value=.10; b.inputs['Roughness'].default_value=.05
    return new,at
GRIPS={'buggy':((.115,.50,.44),(0,.55,.55)),'watercraft':((.115,.56,.36),(0,.8,.2)),'biplane':((.030,.545,.40),(0,.8,.1)),'walker':((.33,.36,.44),(.1,.9,-.35))} # From the seat
def sitting(design,who,v,nearer=0):
    """Knees up and feet in front, inside the bowl of the seat"""
    g,d=GRIPS[v]; hand=lambda k:dict(world=True,at=(g[0]*k,g[1],g[2]),d=(d[0]*k,d[1],d[2]),n=(-.4*k,.2,-1),curl=.95,hint=(1,-.5,-.6))
    f={'a':(1.05,1.05,.030),'d':(1.05,.85,.030),'b':(1.25,.95,.030),'c':(1.35,.95,.030)}[design]
    f=(f[0],f[1]-nearer/sum(spec(design,who)['leg'])*.8,f[2])
    return dict(sit=True,up={'a':.150,'d':.265,'b':.110,'c':.120}[design],handR=hand(1),handL=hand(-1),footR=f,footL=f,tipR=22,tipL=22,knee=(.35,.5,1),lean=4+nearer*50,shift={'a':.07,'d':.07,'b':.13,'c':.09}[design]+nearer,mood={'Tomo':'kind','Yaro':'brave','Ojo':'keen'}[who])

# ---- Pictures ----
sc=bpy.context.scene
def fresh(ground=True):
    MATS.clear(); bpy.ops.wm.read_factory_settings(use_empty=True); s=bpy.context.scene
    s.render.engine='CYCLES'; s.cycles.samples=64; s.cycles.use_denoising=True;
    try: # On the graphics card where there is one. Never while the engine tests run
        g=bpy.context.preferences.addons['cycles'].preferences; g.compute_device_type='OPTIX'; g.get_devices(); [setattr(d,'use',d.type=='OPTIX') for d in g.devices]; s.cycles.device='GPU'
    except Exception as e: print('On the processor:',e)
    s.view_settings.view_transform='Standard'; s.render.film_transparent=False
    w=bpy.data.worlds.new('W'); s.world=w; w.use_nodes=True; w.node_tree.nodes['Background'].inputs[0].default_value=(*lin(COL['sky']),1); w.node_tree.nodes['Background'].inputs[1].default_value=.75
    fresh.suns=[]
    for e,rot,ang,c in((3.3,(46,0,-36),6,(1,.95,.87)),(1.1,(62,0,48),40,(.82,.90,1)),(1.0,(-50,0,20),20,(1,.95,.9))):
        l=bpy.data.lights.new('L','SUN'); l.energy=e; l.angle=math.radians(ang); l.color=c; o=bpy.data.objects.new('L',l); o.rotation_euler=[math.radians(x) for x in rot]; s.collection.objects.link(o); fresh.suns.append((o,o.rotation_euler.z))
    if ground:
        me=bpy.data.meshes.new('G'); n=48; prof=[(-40,0),(3.5,0)]+[(3.5+3*math.sin(math.radians(t)),3-3*math.cos(math.radians(t))) for t in range(6,91,6)]+[(6.5,30)]
        ground.__class__; me.from_pydata([(x,y,z) for y,z in prof for x in(-60,60)],[],[[2*i,2*i+1,2*i+3,2*i+2] for i in range(len(prof)-1)]); me.materials.append(mat('ground')); [setattr(p,'use_smooth',True) for p in me.polygons]
        fresh.g=bpy.data.objects.new('G',me); s.collection.objects.link(fresh.g)
    return s
def shoot(name,eye,to,lens,size,yaw=0):
    """The ground curves up behind whatever the camera looks at"""
    s=bpy.context.scene; c=bpy.data.cameras.new('C'); c.lens=lens; o=bpy.data.objects.new('C',c); s.collection.objects.link(o); eye,to=V(eye),V(to); o.location=eye; o.rotation_euler=(to-eye).to_track_quat('-Z','Y').to_euler(); s.camera=o
    d=to-eye; turned=math.atan2(d.y,d.x)-math.pi/2; fresh.g.rotation_euler=(0,0,turned) # The light comes over the camera's shoulder
    for l,z in fresh.suns: l.rotation_euler.z=z+turned
    s.render.resolution_x,s.render.resolution_y=size; s.render.filepath=OUT+name+'.png'; bpy.ops.render.render(write_still=True); print('MADE',name)
def wanted(n): return not ONLY or any(o in n for o in ONLY)
AT=lambda x,y=0,a=0:Matrix.Translation((x,y,0))@Matrix.Rotation(math.radians(a),4,'Z')

CREW={'d':{'walker':'Tomo','buggy':'Yaro','watercraft':'Ojo','biplane':'Tomo'},'a':{'walker':'Yaro','buggy':'Ojo','watercraft':'Tomo','biplane':'Yaro'},'b':{'walker':'Ojo','buggy':'Yaro','watercraft':'Tomo','biplane':'Ojo'},'c':{'walker':'Tomo','buggy':'Yaro','watercraft':'Ojo','biplane':'Tomo'}}
VIEW={'walker':((1.9,3.0,2.0),(0,.05,1.02),50),'buggy':((2.1,3.1,1.9),(0,.05,.72),46),'watercraft':((2.2,3.3,1.7),(0,-.05,.52),46),'biplane':((1.50,1.20,2.02),(0,.10,1.47),29)}
def shift(objs,by): [setattr(o,'location',o.location+V(by)) for o in objs]
def dots(pts,size=.022):
    """The way somebody went"""
    global PARTS,FLAT,LOW
    PARTS=[]; FLAT=LOW=False; [ell(p,(size,)*3,'path') for p in pts]; settle('Path')
def specials():
    global PARTS,FLAT,LOW
    if wanted('d_roll'): # Down a hill: he runs, tucks in, and is a ball
        fresh(); a=math.radians(17); down=V((-math.cos(a),0,-math.sin(a))); up=V((-math.sin(a),0,math.cos(a))); PARTS=[]; FLAT=LOW=False
        q=[V((0,0,.95))+down*x+V((0,y,0)) for x in(-9,2.9,4.2,9) for y in(-14,14)]; q[4].z=q[5].z=q[2].z-.14; q[6].z=q[7].z=q[4].z-.01
        add(q,[[0,1,3,2],[2,3,5,4],[4,5,7,6]],'ground',False); settle('Hill'); fresh.g.location.z=-4
        for x,p,spin in((-1.95,'run',0),(-.75,'tuck',18),(.42,'roll',80),(1.38,'roll',200),(2.55,'roll',330)):
            o=figure('d','Yaro',P[p],Matrix.Rotation(math.radians(90),4,'Z') if p!='roll' else Matrix.Rotation(math.radians(90),4,'Z')@Matrix.Rotation(-math.radians(spin),4,'X')); v=figure.verts
            low=min(z.dot(up) for z in v); mid=sum((z for z in v),V())/len(v) if p=='roll' else V(); shift(o,V((0,0,.95))+down*x-up*low-(mid-up*mid.dot(up)))
        shoot('d_roll',(-.1,7.4,2.3),(.22,0,1.32),40,(1800,820))
    if wanted('d_glide'):
        fresh()
        figure('d','Ojo',P['glide'],Matrix.Translation((.95,.2,.75))@Matrix.Rotation(math.radians(-22),4,'Z')); figure('d','Ojo',P['glide'],Matrix.Translation((-1.0,-.2,1.0))@Matrix.Rotation(math.radians(152),4,'Z'))
        shoot('d_glide',(0,7.0,1.75),(0,0,1.36),62,(1800,820))
    if wanted('d_tomo_bounce'):
        fresh(); o=figure('d','Tomo',P['flip'],Matrix.Translation((.62,0,0))@Matrix.Rotation(math.pi,4,'Y')@Matrix.Rotation(math.radians(14),4,'Z')); shift(o,(0,0,-min(v.z for v in figure.verts)))
        figure('d','Tomo',P['jump'],Matrix.Translation((-.62,0,.55))@Matrix.Rotation(math.radians(8),4,'Z')); dots([V((.62-1.05*x,-.35,.2+2.9*x-1.75*x*x)) for x in(.30,.42,.54,.66,.78)])
        shoot('d_tomo_bounce',(0,6.4,1.2),(0,0,.86),70,(1000,960))
    if wanted('d_tomo_steps'):
        fresh()
        for x,y,h,w in((1.0,.05,.34,.36),(.12,-.05,.68,.44),(-.85,-.1,1.05,.52)):
            PARTS=[]; FLAT=False; LOW=True; lathe([(.02,0),(w*.42,.01),(w*.30,h*.25),(w*.25,h*.6),(w*.32,h)],'cream',Matrix.Translation((x,y,0))); capof((x,y,h-.03),w,.17,'red',SPOTS,'spot','gill'); settle('Step')
        figure('d','Tomo',{**P['jump'],'drop':.30},Matrix.Translation((-.10,.10,.92))@Matrix.Rotation(math.radians(58),4,'Z'))
        shoot('d_tomo_steps',(0,6.8,1.5),(0,0,1.0),66,(1000,960))
    if wanted('d_tomo_spores'):
        fresh(); figure('d','Tomo',P['flex'] if 'flex' in P else {**P['sporty'],'handR':HIP,'handL':HIP,'squash':.9},Matrix.Rotation(math.radians(-6),4,'Z')); PARTS=[]; FLAT=LOW=False; noise.seed_set(5)
        for i in range(170):
            n=noise.random_unit_vector(); q=.62+.55*noise.random(); g=.012+.055*noise.random()**2; z=.62+n.z*q*.62
            if z>.05 and not(n.y>.45 and abs(n.x)<.55): ell((n.x*q*1.15,n.y*q,z),(g,)*3,'spore')
        settle('Spores'); shoot('d_tomo_spores',(0,6.0,1.1),(0,0,.66),62,(1000,960))
if __name__=='__main__':
    specials()
    for d in('now','a','b','c','d'):
        cast=dict(zip(WHO,('wave','sporty' if d=='d' else 'hips','one'))) if d!='now' else dict.fromkeys(WHO,'stand')
        for view in('front','back'):
            n='%s_%s'%(d,view)
            if not wanted(n): continue
            fresh()
            for i,w in enumerate(WHO): figure(d,w,P[cast[w]],AT((1-i)*.92,0,(-1+i)*9-(14 if d=='d' and w=='Yaro' else 0)))
            shoot(n,(0,5.2,1.15) if view=='front' else (0,-5.2,1.75),(0,0,.52 if view=='front' else .47),62,(1500,720))
        if d=='now': continue
        n=d+'_moves'
        if wanted(n):
            fresh(); star={'a':'Yaro','b':'Yaro','c':'Yaro','d':'Yaro'}[d]
            for i,p in enumerate(('walk','run','jump','tuck')): figure(d,star if d!='d' else ('Tomo','Yaro','Ojo','Yaro')[i],P[p],AT(1.95-i*1.30,0,48),look=None)
            shoot(n,(0,7.6,1.3),(0,0,.66),50,(1800,620))
        for v,w in CREW[d].items():
            n='%s_in_%s'%(d,v)
            if not wanted(n) : continue
            fresh(); new,at=vehicle(v); seat=at['seat']; near=0
            for go in range(5): # Leans and moves up until the hands reach
                made=figure(d,w,sitting(d,w,v,near),Matrix.Translation(seat))
                if figure.short<.012 or near>.16 or go==4: break
                near=min(near+figure.short*.8,.17); [bpy.data.objects.remove(o) for o in made]
            own=figure.verts; print('HANDS',n,'moved up %.3f, short %.3f'%(near,figure.short))
            vs,fs=[],[] # Does anything stick out below?
            for o in new:
                if o.type=='MESH' and not o.hide_render: k=len(vs); vs+=[o.matrix_world@q.co for q in o.data.vertices]; fs+=[[k+i for i in q.vertices] for q in o.data.polygons]
            b=BVHTree.FromPolygons(vs,fs); under=sum(1 for q in own if q.z<seat.z+.44 and b.ray_cast(q,V((0,0,-1)))[0] is None); lowest=min(q.z for q in own)-seat.z
            print('SEATED',n,w,'lowest %.3f from the seat; points with nothing of the vehicle below: %d of %d'%(lowest,under,len(own)))
            if v=='watercraft': fresh.g.location.z=-.38
            e,t,l=VIEW[v]; shoot(n,e,t,l,(1000,860))
            if v=='buggy': # Cut open, to see the legs
                for o in new:
                    if o.type!='MESH' or o.hide_render: continue
                    c=bmesh.new(); c.from_mesh(o.data); c.transform(o.matrix_world); bmesh.ops.bisect_plane(c,geom=c.verts[:]+c.edges[:]+c.faces[:],plane_co=(.03,0,0),plane_no=(1,0,0),clear_outer=True); c.transform(o.matrix_world.inverted()); o.data=o.data.copy(); c.to_mesh(o.data); c.free()
                shoot(n+'_cut',(3.6,.55,1.35),(0,.10,.72),62,(1000,860))
            if v=='walker': shoot(n+'_below',(1.1,2.2,.25),(0,0,1.0),50,(1000,860))
