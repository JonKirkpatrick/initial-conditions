"""Builds one four-legged critter from its recipe, measures it and takes pictures of it. critter.py runs this in Blender.

    blender -b --factory-startup --python tools/critters/build.py -- recipe.json folder [pictures]

critter.py has checked the recipe by now, and filled in what it leaves out. A recipe is only data: nothing in it is run.
Writes the model (.glb), measured.json and, if asked, the pictures. Forward is +Y here, as in tools/blender.
"""
import json, os, sys
HERE=os.path.dirname(os.path.abspath(__file__))
ARGS=sys.argv[sys.argv.index('--')+1:]; RECIPE=json.load(open(ARGS[0])); FOLDER=os.path.abspath(ARGS[1])+'/'
__file__=os.path.join(HERE,'..','blender','quadrupeds.py') # The helpers look for each other next to their own file
helpers=open(__file__).read(); exec(helpers[:helpers.index('\n# ---- Deer ----')])
from mathutils.bvhtree import BVHTree
OUT=FOLDER

def linear(colour): return tuple((int(colour[i:i+2],16)/255)**2.2 for i in(1,3,5))
NAME=RECIPE['name']; eye=RECIPE['eye']
for n,c in RECIPE['colours'].items(): # The game shares materials of the same name between models, so each critter has its own
    mat(NAME+'_'+n,linear(c),.9); MATS[n]=MATS[NAME+'_'+n]
mat(NAME+'Iris',linear(eye['iris']),.25); mat(NAME+'Lid',linear(RECIPE['colours'][eye['lid']]),.9)

# ---- Paint ----

def paint(spec):
    """From what the recipe says, a function of the middle of a face and its normal"""
    if isinstance(spec,str): return only(spec)
    base=spec['base']
    if isinstance(base,str): ground_=only(base)
    else:
        dark,mid,light=base['coat']; shift=base.get('shift',0); seed=base.get('seed',0); size=base.get('patches',2.6)
        def ground_(m,n):
            k=.55*n.z+.9*noise.noise(V((abs(m.x),m.y,m.z))*size+V((seed,3,1)))+shift
            return dark if k>.40 else mid if k>-.20 else light
    rules=spec.get('rules',[])
    def met(w,m,n):
        for key,value in (('up',n.z),('front',n.y),('side',abs(n.x)),('x',abs(m.x)),('y',m.y),('z',m.z)):
            if key in w and not w[key][0]<=value<=w[key][1]: return False
        if 'spots' in w:
            s=w['spots']; k=1/s['size']
            if noise.noise(V((abs(m.x)*k,m.y*k,m.z*k+s.get('seed',0))))<=s.get('over',.25): return False
        if 'stripes' in w:
            s=w['stripes']; at={'x':abs(m.x),'y':m.y,'z':m.z}[s['along']]
            at+=s.get('wobble',0)*noise.noise(V((abs(m.x),m.y,m.z))*6)
            if ((at-s.get('start',0))/s['every'])%1>=s.get('share',.5): return False
        return True
    def c(m,n):
        for r in rules:
            if met(r['where'],m,n): return r['colour']
        return ground_(m,n)
    return c

# ---- Shapes ----

WIDE=[]     # Of the skull and muzzle from the eyes on, without horns or a frill
SHAPES=[]   # Of the detailed version: (part, what it is, triangles), to see whether they hang together
def spikes(p,s):
    """All over a ball, pointing out and back"""
    c=s['spikes']; r=s['size']; n=s['count']; long=s['length']; tones=s['colour']; tones=[tones,tones] if isinstance(tones,str) else tones
    if DET: n=max(n//4,1); long*=1.05
    for i in range(n):
        z=1-(i+.5)/n*(1-s.get('lowest',-.15)); a=i*2.39996; q=math.sqrt(max(1-z*z,0)); d=V((q*math.cos(a),q*math.sin(a),z))
        if d.y>.72: continue
        o=V(c)+V((d.x*r[0],d.y*r[1],d.z*r[2]))*.93; w=(V((d.x,d.y,d.z*.8))*(1-s.get('back',.5))*2+V((0,-1.9*s.get('back',.5),.10))).normalized(); l=long*(.8+.4*(i*7%5)/4)
        t=s.get('thick',.0075)*(2.6 if DET else 1); u=w.cross(V((0,0,1))); u=(u if u.length>.1 else V((1,0,0))).normalized(); v=w.cross(u); tip=o+w*l; mid=o+w*l*.62
        P=[o+u*t,o-u*t*.5+v*t*.87,o-u*t*.5-v*t*.87]; Q=[mid+(x-o)*.75 for x in P]
        for j in range(3):
            h=(j+1)%3
            if DET: p.face([P[h],P[j],tip],tones[1])
            else: p.face([P[h],P[j],Q[j],Q[h]],tones[0]); p.face([Q[h],Q[j],tip],tones[1])
def shape(p,s,i):
    if 'ball' in s:
        t=math.radians(s.get('tilt',0)); turn=(lambda q:V((q.x,q.y*math.cos(t)-q.z*math.sin(t),q.y*math.sin(t)+q.z*math.cos(t)))) if t else None
        taper=s.get('taper',0); r=s['size']
        squash=lambda q:(turn or (lambda x:x))(V((q.x*(1-taper*max(0,q.y/r[1])),q.y,q.z*(1-taper*.5*max(0,q.y/r[1])))))
        lump(p,s['ball'],r,paint(s['colour']),{'low':1,'normal':2,'high':3}[s.get('detail','normal')],s.get('rough',.04),i,squash)
    elif 'loft' in s:
        R=[(q[:3],q[3],q[4]) for q in s['loft']]
        if DET and len(R)>4 and len(R)%2==0: del R[-2] # The simple version takes every other ring, and needs the last
        along(p,R,s.get('sides',7),paint(s['colour']))
    elif 'tube' in s: # Closed at both ends
        P=[V(q[:3]) for q in s['tube']]; R=[q[3] for q in s['tube']]; P.insert(0,P[0]-(P[1]-P[0]).normalized()*.002); R.insert(0,.001)
        p.tube(P,R,s['colour'],3 if DET else s.get('sides',5))
    else: spikes(p,s)
def emit(p,part,i,s,flip=False):
    """One shape, and its mirror image if it has one. Flip is for the parts on the left."""
    if DET and s.get('near_only'): return
    q=Part('q'); shape(q,s,i)
    for k in((1,-1) if s.get('mirror') else(1,)):
        tris=[]
        for f in q.bm.faces:
            pts=[V((v.co.x*k,v.co.y,v.co.z)) for v in f.verts]; p.face(pts if k>0 else pts[::-1],q.slots[f.material_index])
            tris+=[(pts[0],pts[a],pts[a+1]) for a in range(1,len(pts)-1)]
        if not DET and part=='Head' and not s.get('mirror') and ('ball' in s or 'loft' in s): WIDE.extend(q.x for t in tris for q in t if q.y>RECIPE['eye']['at'][1]-2*RECIPE['eye']['radius'])
        if not DET: SHAPES.append((part,i,s.get('note') or next(x for x in('ball','loft','tube','spikes') if x in s),tris))
    q.bm.free()
def shapes(part,which): return lambda p:[emit(p,part,i,s) for i,s in enumerate(which)]

# ---- Legs, from their joints ----

def mix(a,b,t): return V(a).lerp(V(b),t)
def leg_shapes(leg,feet,hind):
    a,b,c=(V(leg[k]) for k in(('hip','knee','hock') if hind else('shoulder','elbow','wrist'))); toe=V((*leg['toe'],0)); R,r=leg['thick'],leg['thin']; f=feet['size']
    row=lambda at,w,h:[*at,w,h]
    top=[{'ball':list(mix(a,b,.36)),'size':leg['muscle'],'colour':leg['upper'],'rough':.05}]
    down=(c-b)
    mid=[{'loft':[row(b-down*.14,R*.95,R*1.25),row(b+down*.30,R*.85,R*1.10),row(b+down*.72,r*1.10,r*1.30),row(c+down*.06,r,r*1.12)],'sides':6,'colour':leg['middle']}]
    kind=feet['kind']; length=feet['length']; x=toe.x
    if kind=='hooves': ankle=V((x,toe.y-.010,f*2.5))
    elif kind=='paws': ankle=V((x,toe.y-.50*length,f*1.15))
    else: ankle=V((x,toe.y-.80*length,f*.85))
    d=ankle-c; low=[{'loft':[row(c-d*.10,r*1.04,r*1.25),row(c+d*.45,r*.90,r*1.0),row(ankle,r*1.12,r*1.18)],'sides':6,'colour':leg['lower']}]
    g=feet['colour']
    if kind=='hooves': low+=[{'loft':[row((x,toe.y-.01,f*2.8),f*.80,f*.80),row((x,toe.y+f*.4,f*1.4),f,f*1.15),row((x,toe.y+f*.8,0),f*1.15,f*1.45)],'sides':6,'colour':g}]
    else:
        front=toe.y+(.15*length if kind=='paws' else 0); h=min(f*.80,length*.30); at=lambda t:front-length*(1-t)
        low+=[{'loft':[row((x,at(0),h*.86),f*.76,h*.86),row((x,at(.40),h),f*.95,h),row((x,at(.78),h*.90),f,h*.90),row((x,at(1),h*.60),f*.74,h*.60)],'sides':7,'colour':g}]
        if feet.get('claws'):
            k=feet['claw_length']
            low+=[{'tube':[(x+j*f*.52,at(.96),h*.70,k*.17),(x+j*f*.56,at(1)+k*.65,h*.42,k*.13),(x+j*f*.56,at(1)+k,.004+k*.01,k*.02)],'colour':feet['claws'],'sides':4,'near_only':True} for j in(-1,0,1)]
    return top,mid,low

# ---- All of it ----

j=RECIPE['joints']; hind,front,feet=RECIPE['legs']['hind'],RECIPE['legs']['front'],RECIPE['legs']['feet']; ear=RECIPE['ears']
b=Beast(NAME,{k:tuple(j[k]) for k in('Rump','Chest','Neck','Head','Tail')},
 {'Ear':tuple(ear['joint']),'Thigh':tuple(hind['hip']),'Shin':tuple(hind['knee']),'Foot':tuple(hind['hock']),'Arm':tuple(front['shoulder']),'Fore':tuple(front['elbow']),'Hand':tuple(front['wrist'])},
 (*hind['toe'],0),(*front['toe'],0),eye['at'],eye['radius'],NAME+'Lid')
for n in('Rump','Chest','Neck','Head','Tail'): b.part(n,shapes(n,RECIPE['body'][n]))
if 'shapes' in ear: b.both('Ear',shapes('Ear',ear['shapes']))
else:
    l=ear['leaf']; b.ear(l['length'],l['width'],l['lean'],l['outside'],l['inside'],l.get('tip'),l.get('cup',.28),l.get('pointed',False))
    o=b.o['EarR']; M=[V(v.co)+o.location for v in o.data.vertices]; SHAPES.append(('Ear',0,'leaf',[tuple(M[i] for i in f.vertices) for f in o.data.polygons]))
for names,leg,back in((('Thigh','Shin','Foot'),hind,True),(('Arm','Fore','Hand'),front,False)):
    for n,s in zip(names,leg_shapes(leg,feet,back)): b.both(n,shapes(n,s))
b.empties()

# ---- Measures ----

def tree(tris): return BVHTree.FromPolygons([q for t in tris for q in t],[(i,i+1,i+2) for i in range(0,3*len(tris),3)])
def within(t,q):
    """Whether a point is inside a closed shape"""
    hits=0; at=V(q); way=V((.0137,.0291,1)).normalized()
    for _ in range(60):
        h=t.ray_cast(at,way)
        if h[0] is None: break
        hits+=1; at=h[0]+way*1e-5
    return hits%2==1
size=max((o.location+v.co).z for o in b.o.values() for v in o.data.vertices)
S=[]
for part,i,what,tris in SHAPES:
    if what=='spikes': continue # They start inside the ball that they are given
    if tris: S.append((part,i,what,tris,tree(tris)))
def near(a,c,gap):
    if a[4].overlap(c[4]): return 0
    small,big=(a,c) if len(a[3])<len(c[3]) else(c,a); q=small[3][0][0]
    if within(big[4],q) or within(small[4],big[3][0][0]): return 0
    return min(big[4].find_nearest(v)[3] for t in small[3] for v in t)
# Each part has to touch the one that it turns on, and each shape something of its own part or of that one
UPON={'Chest':'Rump','Rump':'Chest','Neck':'Chest','Head':'Neck','Tail':'Rump','Ear':'Head','Thigh':'Rump','Shin':'Thigh','Foot':'Shin','Arm':'Chest','Fore':'Arm','Hand':'Fore'}
loose=[]
for part in UPON:
    own=[s for s in S if s[0]==part]; seen=[s for s in own if any(near(s,o,0)<=.004*size for o in S if o[0]==UPON[part])]
    if own and not seen: loose.append({'part':part,'gap':min(near(s,o,0) for s in own for o in S if o[0]==UPON[part]),'from':UPON[part]}); continue
    more=True
    while more:
        new=[s for s in own if not any(s is q for q in seen) and any(near(s,o,0)<=.004*size for o in seen)]; seen+=new; more=bool(new)
    loose+=[{'part':part,'shape':s[1],'what':s[2],'gap':min(near(s,o,0) for o in S if o is not s and o[0] in(part,UPON[part])),'middle':[round(x,3) for x in sum((q for t in s[3] for q in t),V())/(3*len(s[3]))]} for s in own if not any(s is q for q in seen)]

points={n:[o.location+v.co for v in o.data.vertices] for n,o in b.o.items()}
tris=lambda o:sum(len(p.vertices)-2 for p in o.data.polygons)
area={}
for o in b.o.values():
    for f in o.data.polygons: n=o.data.materials[f.material_index].name.removeprefix(NAME+'_'); area[n]=area.get(n,0)+f.area
whole=sum(area.values())
# How much of the outer half of the eye shows, and whether it can see
E=V(eye['at']); r=eye['radius']; gaze=V((eye['outward'],1,0)).normalized(); solid=[s for s in S if s[0] in('Head','Neck')]
dirs=[V((math.sqrt(1-z*z)*math.cos(a),math.sqrt(1-z*z)*math.sin(a),z)) for i in range(200) for z in[1-(2*i+1)/200] for a in[i*2.39996]]
shows=lambda D:sum(not any(within(s[4],E+d*r) for s in solid) for d in D)/max(len(D),1)
G=V((eye['outward'],1,.0)).normalized()
def reach(neck,head):
    """Height of the lowest part of the head, with the neck turned down by one angle and the face by another"""
    N,H=V(j['Neck']),V(j['Head']); t=lambda q,a:V((q.x,q.y*math.cos(a)+q.z*math.sin(a),-q.y*math.sin(a)+q.z*math.cos(a)))
    at=N+t(H-N,neck); return min((at+t(q-H,head)).z for q in points['Head'])
body=[q for n in('Rump','Chest') for q in points[n]]
measured={
 'height':size,'top':max(q.z for n in points for q in points[n]),'length':max(q.y for n in points for q in points[n])-min(q.y for n in points if n!='Tail' for q in points[n]),
 'width':2*max(q.x for q in body),'body':[min(q.y for q in body),max(q.y for q in body)],'belly':min(q.z for q in body),
 'lowest':{n:min(q.z for q in points[n]) for n in points},'triangles':sum(tris(o) for o in b.o.values()),'simple':sum(tris(o) for o in b.simple),
 'per_part':{n:tris(o) for n,o in b.o.items()},'share':{n:a/whole for n,a in area.items()},'loose':loose,
 'eye_shows':shows([d for d in dirs if d.dot(G)>0]),'eye_sees':shows([d for d in dirs if d.dot(G)>.86]),'eye_hidden_back':1-shows([d for d in dirs if d.dot(G)<-.3]),
 'head_width':2*max(WIDE or [q.x for q in points['Head']]),
 'bad':sum(not all(math.isfinite(x) for x in q) for n in points for q in points[n])}
g=RECIPE['moves']; down=g.get('neckDown'); face=g['headDown']
if down is None: # As little as brings its mouth to the ground, or nearly as close as it gets
    tries={a/100:reach(a/100,face) for a in range(20,236,3)}; low=max(.02*size,min(tries.values())+.05*size); down=next(a for a in tries if tries[a]<=low)
measured['neckDown']=down; measured['grazes_at']=reach(down,face)
json.dump(measured,open(FOLDER+'measured.json','w'),indent=1)

for o in b.c.objects: o['was']=o.name; o.name=o['part']; o.hide_set(False); o.select_set(True)
bpy.ops.export_scene.gltf(filepath=FOLDER+NAME.lower()+'.glb',export_format='GLB',use_selection=True,export_yup=True,export_apply=True,export_draco_mesh_compression_enable=False,export_animations=False)
for o in b.c.objects: o.name=o['was']; o.hide_set('_mid_' in o.name)

# ---- Pictures ----

if 'pictures' in ARGS:
    exec(mine[mine.index('\n# ---- Pictures ----'):mine.index("\nif __name__=='__main__':")])
    setup(); ground(); EYES.clear(); b.eyes()
    # On the processor: a game that is running has the graphics card, and both at once have hung its driver
    sc.render.engine='CYCLES'; sc.cycles.device='CPU'; sc.cycles.samples=12; sc.cycles.use_denoising=False; sc.cycles.max_bounces=2; sc.render.use_persistent_data=True
    every=[q for n in points for q in points[n]]; low,high=min(q.y for q in every),max(q.y for q in every); mid=(low+high)/2
    long=max(high-low,size*1.15)*.62; look=(0,mid,.50*size)
    l=bpy.data.lights.new('Fill','SUN'); l.energy=.9; o=bpy.data.objects.new('Fill',l); o.rotation_euler=(math.radians(55),0,math.radians(-35)); l.use_shadow=False; sc.collection.objects.link(o)
    pole=Part('Pole'); mat('Pole',(.75,.12,.05)); mat('PoleB',(.85,.85,.80))
    for k in range(4): pole.tube([(0,0,k*.25),(0,0,(k+1)*.25)],[.012*max(size,.6)]*2,'PoleB' if k%2 else 'Pole',6)
    P=pole.done(sc.collection)
    def view(name,angle,up=.35,close=1.,at=look):
        a=math.radians(angle); away=3.5*long*close; P.location=V((-math.cos(a)*long*1.15,mid+math.sin(a)*long*1.15,0))
        shot(name,at,(at[0]+away*math.sin(a),at[1]+away*math.cos(a),at[2]+away*up),50,520,420)
    view('view_front.png',28); view('view_side.png',90,.10); view('view_back.png',215)
    h=V(points['Head'][0]); H=sum(points['Head'],V())/len(points['Head']); span=max((q-H).length for q in points['Head'])
    E3=V((0,E.y,E.z)); near_=min(max(6.5*r,.6*2*max(WIDE or [span])),span*1.5); view('view_face.png',0,.08,max(near_,.05)/long,tuple(E3))
    # Grazing, by the same turns as in Quadruped::pose
    neck,head=b.o['Neck'],b.o['Head']; turn=lambda o,a:(setattr(o,'rotation_mode','XYZ'),setattr(o,'rotation_euler',(-a,0,0)))
    t=lambda q,a:V((q.x,q.y*math.cos(a)+q.z*math.sin(a),-q.y*math.sin(a)+q.z*math.cos(a)))
    was=V(head.location); new=V(neck.location)+t(was-V(neck.location),down)
    for o in [head,b.o['EarL'],b.o['EarR'],*EYES]: o.location=new+t(V(o.location)-was,face); turn(o,face)
    turn(neck,down); view('view_grazing.png',75,.12)
    for o in(*EYES,): o.hide_render=True
    for o in b.o.values(): o.hide_render=True
    for o in b.simple: o.hide_set(False); o.hide_render=False
    view('view_far.png',40,.2)
