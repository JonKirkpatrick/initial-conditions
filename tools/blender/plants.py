"""Models the bushes, grasses and flowers, with the helpers of trees.py. See tools/README.md."""
import os, sys
src=open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'trees.py')).read()
exec(src[:src.index('TREES={}')])
for n,c in {'BlueberryDark':(.022,.075,.030),'BlueberryMid':(.050,.150,.050),'BlueberryLight':(.120,.260,.080),'Blueberry':(.035,.070,.330),'BlueberryUnripe':(.330,.090,.200),
 'PartridgeDark':(.012,.052,.018),'PartridgeMid':(.026,.105,.026),'PartridgeLight':(.070,.190,.040),'Partridgeberry':(.560,.012,.020),
 'HollyDark':(.008,.050,.022),'HollyMid':(.016,.100,.035),'HollyLight':(.040,.180,.055),'HollyBerry':(.740,.020,.012),'BarkHolly':(.110,.095,.080),
 'GrassDark':(.070,.120,.022),'GrassMid':(.150,.210,.040),'GrassLight':(.290,.320,.080),'GrassSeed':(.420,.310,.130),
 'RushDark':(.030,.090,.028),'RushLight':(.085,.190,.045),'RushHead':(.120,.045,.018),'RushTip':(.400,.290,.120),
 'PitcherGreen':(.100,.200,.035),'PitcherRed':(.300,.022,.028),'PitcherInside':(.050,.006,.010),'PitcherFlower':(.420,.015,.030)}.items(): mat(n,c,.45 if 'berry' in n and n[:4]!='Blue' or n=='HollyBerry' else .8)
LEAF['holly']=mirror([(0,0),(.10,.10),(.30,.16),(.18,.32),(.33,.46),(.17,.60),(.24,.76),(0,1.0)])
LEAF['oval']=mirror([(0,0),(.27,.45),(0,1.0)])
P={}
def plant(name,seed):
    def deco(fn):
        rng=random.Random(seed); noise.seed_set(seed+1); c=bpy.data.collections.new(name); sc.collection.children.link(c); parts=[Part(name+x) for x in('Stems','Leaves','Fruit')]
        fn(*parts,rng); obs=[]
        for p in parts:
            if len(p.bm.faces): obs.append(p.done(c))
            else: p.bm.free()
        simpler(name,fn,seed,c,(2,)); P[name]=(c,obs); return fn
    return deco
def simpler(name,fn,seed,c,which):
    global DET,SIMPLE,KEEP
    DET=2; KEEP=0; SIMPLE=Part('far_'+name); rng=random.Random(seed); noise.seed_set(seed+1); fn(SIMPLE,SIMPLE,Part('x',True),rng) if name not in('LongGrass','Bulrushes','PitcherPlant') else fn(SIMPLE,SIMPLE,SIMPLE,rng); o=SIMPLE.done(c); o.hide_render=True; o.hide_set(True); SIMPLER[name]=o; DET=0
SIMPLER={}; KEEP=0
def ground(c): # Leaves out what is well below the ground
    f=c.faces; c.faces=lambda:(x for x in f() if max(q.z for q in x[1])>-.12); return c
def cover(l,c,kind,rng,count,size,names):
    if DET: return
    # Small leaves anywhere on the lumps, standing up
    a=[(t,n) for i,t,m,n in c.faces() if n.z>-.2 and m.z>.0 and not c.inside(m,i,1.0)]; w=[(t[1]-t[0]).cross(t[2]-t[0]).length for t,_ in a]
    for t,n in rng.choices(a,w,k=count):
        u,v=rng.random(),rng.random()
        if u+v>1: u,v=1-u,1-v
        q=t[0]+(t[1]-t[0])*u+(t[2]-t[0])*v; d=(n*.7+V((rng.uniform(-.8,.8),rng.uniform(-.8,.8),.45))).normalized(); x=d.cross(V((rng.random(),rng.random(),rng.random()))).normalized(); o=q-n*.02; z=size*rng.uniform(.75,1.25)
        l.face([o+(x*g+d*h)*z for g,h in LEAF[kind]],names[min(2,c.shade(q,n,rng)+(rng.random()<.5))])
def blade(l,at,ang,lean,h,w,m,tip=None,seg=3):
    d=V((math.cos(ang),math.sin(ang),0)); s=V((-d.y,d.x,0)); prev=None
    for i in range(seg+1):
        t=i/seg; c=V(at)+d*lean*h*t*t+V((0,0,h*(t-.28*lean*t*t))); k=w*(1-t)**.6 if i else w*.75
        cur=(c-s*k,c+s*k)
        if prev:
            q=(tip if tip and i==seg else m)
            l.face((prev[0],prev[1],cur[1],cur[0]) if i<seg else (prev[0],prev[1],c),q)
        prev=cur

def rooted(l,at,ang,lean,h,w,m,tip,seg,deep):
    global KEEP
    if DET: # Fewer and wider
        KEEP+=1; w*=1.9; seg=2
        if KEEP%5 not in(1,3): return
    # With a joint at the ground, so that wind bends only what is above
    s=V((-math.sin(ang),math.cos(ang),0))*w*.75; o=V(at); d=V((0,0,-deep)); l.face((o-s+d,o+s+d,o+s,o-s),m); blade(l,at,ang,lean,h,w,m,tip,seg)
@plant('BlueberryBush',101)
def blueberry(w,l,f,rng):
    c=ground(Crown([((0,0,.10),(.46,.44,.28)),((.42,.12,.06),(.34,.32,.23)),((-.40,.18,.06),(.36,.34,.24)),((.08,-.42,.05),(.36,.32,.22)),((-.05,.46,.05),(.32,.30,.20))],rng,.22))
    N=['BlueberryDark','BlueberryMid','BlueberryLight']; c.build(l,N,rng); cover(l,c,'oval',rng,230,.15,N)
    for p,n in c.spots(rng,17,-.1,.95,.17):
        if p.z<.06: continue
        for k in range(3):
            a=k*2.1+rng.random(); bud(f,p+n*.045+V((.036*math.cos(a),.036*math.sin(a),rng.uniform(-.01,.02))),.036,'BlueberryUnripe' if rng.random()<.12 else 'Blueberry')
@plant('PartridgeberryPatch',102)
def partridge(w,l,f,rng):
    c=ground(Crown([((0,0,.0),(.50,.46,.13)),((.48,.16,.0),(.36,.34,.10)),((-.44,.26,.0),(.38,.34,.11)),((.12,-.46,.0),(.40,.32,.10)),((-.42,-.30,.0),(.32,.30,.09))],rng,.2))
    N=['PartridgeDark','PartridgeMid','PartridgeLight']; c.build(l,N,rng); cover(l,c,'oval',rng,260,.115,N)
    for p,n in c.spots(rng,24,.3,1,.15):
        if p.z<.02: continue
        for k in range(2): bud(f,p+n*.04+V((rng.uniform(-.04,.04),rng.uniform(-.04,.04),0)),.032,'Partridgeberry')
@plant('HollyBush',103)
def holly(w,l,f,rng):
    L=[((0,0,.78),(.50,.48,.50)),((.40,.14,.60),(.36,.34,.36)),((-.38,.16,.64),(.38,.36,.38)),((.06,-.40,.58),(.38,.34,.34)),((-.08,.05,1.22),(.33,.33,.34)),((.10,.42,.56),(.34,.32,.32))]
    c=Crown(L,rng,.18); N=['HollyDark','HollyMid','HollyLight']
    for p,r,_,_ in c.l:
        q=limb(w,(p.x*.18,p.y*.18,-.15),p+V((0,0,r.z*.3)),.035,.014,'BarkHolly',rng,-.05,4)
        for _ in range(3): d=V((rng.uniform(-1,1),rng.uniform(-1,1),rng.uniform(0,1))).normalized(); limb(w,q[2],q[2]+d*r.x*.9,.012,.005,'BarkHolly',rng,-.08,3,None,2)
    c.build(l,N,rng); leaves(l,c,'holly',rng,120,.21,N,.145)
    for p,n in c.spots(rng,20,-.5,.9,.22):
        q=min((x[0] for x in c.l),key=lambda q:(q-p).length); limb(w,q,p+n*.03,.008,.004,'BarkHolly',rng,-.05,3,None,1)
        for k in range(4): a=k*1.7; bud(f,p+n*.055+V((.038*math.cos(a),.038*math.sin(a),rng.uniform(-.03,.03))),.034,'HollyBerry')
@plant('LongGrass',104)
def grass(w,l,f,rng):
    for k in range(64):
        r=.62*math.sqrt(rng.random()); a=rng.uniform(0,math.tau); h=rng.uniform(.38,.80)*(1.08-.45*r)
        rooted(l,(r*math.cos(a),r*math.sin(a),0),a+rng.uniform(-1.1,1.1),rng.uniform(.25,.75),h,rng.uniform(.020,.032),rng.choice(['GrassDark','GrassMid','GrassMid','GrassLight']),'GrassLight',3,.12)
    for k in range(3 if DET else 7):
        r=.4*math.sqrt(rng.random()); a=rng.uniform(0,math.tau); b=V((r*math.cos(a),r*math.sin(a),-.1)); t=b+V((.16*math.cos(a),.16*math.sin(a),rng.uniform(.85,1.05)))
        w.tube([b,b.lerp(t,.1/(t.z-b.z)),b.lerp(t,.4)+V((0,0,.02)),b.lerp(t,.7)+V((0,0,.02)),t],[.009,.009,.008,.007,.005],'GrassMid',3,False); lathe(f,frame(t-V((0,0,.05)),(math.cos(a)*.35,math.sin(a)*.35,1)),[(0,0),(.022,.06),(.016,.15),(0,.22)],'GrassSeed',4)
@plant('Bulrushes',105)
def rushes(w,l,f,rng):
    for k in range(26):
        r=.42*math.sqrt(rng.random()); a=rng.uniform(0,math.tau); rooted(l,(r*math.cos(a),r*math.sin(a),0),a+rng.uniform(-.8,.8),rng.uniform(.10,.38),rng.uniform(.95,1.6),rng.uniform(.026,.038),rng.choice(['RushDark','RushDark','RushLight']),'RushLight',4,.3)
    for k in range(9):
        r=.34*math.sqrt((k+.5)/9); a=k*2.4; b=V((r*math.cos(a),r*math.sin(a),-.3)); d=V((math.cos(a)*.10,math.sin(a)*.10,1)).normalized(); h=rng.uniform(1.55,2.15); t=b+d*h
        w.tube([b]+[b+d*(.3/d.z+(h-.3/d.z)*q) for q in(0,.25,.5,.75,1)],[.016,.016,.015,.014,.013,.012],'RushLight',3,False); at=frame(t,d); lathe(f,at,[(0,-.02),(.042,.01),(.046,.12),(.042,.27),(0,.30)],'RushHead',6); DET or lathe(f,at,[(.010,.29),(.012,.38),(0,.46)],'RushTip',3)
@plant('PitcherPlant',106)
def pitcher(w,l,f,rng):
    for k in range(8):
        a=math.tau*k/8+rng.uniform(-.2,.2); s=rng.uniform(.8,1.15); d=V((math.cos(a),math.sin(a),0)); z=V((0,0,1)); x=V((-d.y,d.x,0))
        path=[(.03,-.06,.022),(.15,.03,.045),(.25,.14,.074),(.30,.27,.082),(.315,.36,.066),(.325,.39,.092)]; n=7; R=[]
        if DET: n=4; path=[path[0],path[2],path[4],path[5]]
        for i,(u,v,r) in enumerate(path):
            p0,p1=path[max(i-1,0)],path[min(i+1,len(path)-1)]; t=(d*(p1[0]-p0[0])+z*(p1[1]-p0[1])).normalized(); up=x.cross(t); c=d*u+z*v
            R.append([(c+(x*math.cos(math.tau*j/n)+up*math.sin(math.tau*j/n))*r)*s for j in range(n)])
        for i in range(len(R)-1):
            for j in range(n): l.face((R[i][j],R[i][(j+1)%n],R[i+1][(j+1)%n],R[i+1][j]),'PitcherRed' if i>=(1 if DET else 3) or (i==2 and j%2) else 'PitcherGreen')
        l.face(R[-2],'PitcherInside')
        # The hood stands up behind the opening
        o=(d*.375+z*.385)*s; pts=[(-.070,0),(-.115,.09),(-.075,.17),(0,.14),(.075,.17),(.115,.09),(.070,0)]; q=[o+(x*u+(z*.93+d*.36)*v)*s for u,v in pts]; m=o+(z*.09+d*.075)*s
        for i in range(len(q)-1): l.face((q[i],q[i+1],m),'PitcherRed' if i%2 else 'PitcherGreen')
        l.face((q[0],m,q[-1]),'PitcherGreen')
    for a,h in((.5,1.0),(2.9,.84)):
        t=V((.05*math.cos(a),.05*math.sin(a),h)); e=t+V((.10*math.cos(a),.10*math.sin(a),-.03)); w.tube([(0,0,-.05),t*.6+V((0,0,.02)),t,e],[.014,.012,.011,.010],'PitcherRed',4)
        for k in range(5):
            b=math.tau*k/5; d=V((math.cos(b),math.sin(b),0)); x=V((-d.y,d.x,0)); f.face((e,e+d*.09+x*.055-V((0,0,.02)),e+d*.12-V((0,0,.12)),e+d*.09-x*.055-V((0,0,.02))),'PitcherFlower')
        bud(f,e-V((0,0,.05)),.045,'PitcherGreen')
FILES={'BlueberryBush':'blueberry_bush','PartridgeberryPatch':'partridgeberry_patch','HollyBush':'holly_bush','LongGrass':'long_grass','Bulrushes':'bulrushes','PitcherPlant':'pitcher_plant'}
for n,(c,obs) in P.items():
    print('STAT',n,'height',round(max(v.co.z for o in obs for v in o.data.vertices),2),'width',round(2*max(abs(v.co.x) for o in obs for v in o.data.vertices),2),[len(o.data.polygons) for o in obs],sum(len(o.data.polygons) for o in obs))
    bpy.context.view_layer.active_layer_collection=bpy.context.view_layer.layer_collection.children[c.name]; bpy.ops.collection.exporter_add(name='IO_FH_gltf2'); e=c.exporters[-1].export_properties
    e.filepath='//../../bin/models/'+FILES[n]+'.glb'; e.export_format='GLB'; e.export_yup=True; e.export_apply=True; e.export_draco_mesh_compression_enable=False; e.export_animations=False
if 'export' in sys.argv:
    bpy.ops.wm.save_as_mainfile(filepath=ROOT+'art/props/plants.blend')
    for n in P: bpy.context.view_layer.active_layer_collection=bpy.context.view_layer.layer_collection.children[n]; bpy.ops.collection.export_all()
S=ROOT+'build/blender/'
for i,(n,(c,obs)) in enumerate(P.items()):
    for o in obs: o.location=(i*1.75,0,0)
tail=src[src.index("me=bpy.data.meshes.new('ref')"):src.index("for n,(c,obs,k) in TREES.items(): print('STAT',n,'mid'")]
exec(tail.replace('Translation((-1.3,-1.6,.45))','Translation((-1.25,-.2,.45))'))
shot('plants.png',(3.8,0,.85),(3.8,-14,2.6),46,2000,620)
for n in P: print('STAT',n,'far',len(SIMPLER[n].data.polygons))
for n,o in SIMPLER.items(): o.location=(list(P).index(n)*1.75,8,0); o.hide_set(False); o.hide_render=False
for d in(0,1): shot('plod%d.png'%d,(4.4,8*d,.9),(4.4,8*d-5.5,1.7),18,1800,420)
