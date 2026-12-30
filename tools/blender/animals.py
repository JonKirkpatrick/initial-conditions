"""Models the animals from parts that move, with the helpers of trees.py. See tools/README.md.

Forward is +Y, which the export turns into the game's -Z. Metres, on the scale of the characters.
Each part has its origin at the joint it turns about, and pose() places all of them for a moment in a hop.

    blender -b --factory-startup --python tools/blender/animals.py                pictures, in build/blender
    blender -b --factory-startup --python tools/blender/animals.py -- hop         also a film of the hop
    blender -b --factory-startup --python tools/blender/animals.py -- check       only whether the feet sink or slide
    blender -b --factory-startup --python tools/blender/animals.py -- export      only art/props/animals.blend and bin/models

The game moves the hare with the rules in src/environment/Hare.cpp, which grew out of pose() here.
"""
import os, sys
src=open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'trees.py')).read()
exec(src[:src.index('\nTREES={}')])
OUT=ROOT+'build/blender/'; os.makedirs(OUT,exist_ok=True)
for n,c in {'HareDark':(.165,.095,.048),'HareMid':(.270,.165,.082),'HareLight':(.390,.255,.135),'HareCream':(.760,.680,.560),
 'HareEarInner':(.640,.300,.250),'HareEarTip':(.030,.024,.022)}.items(): mat(n,c,.9)
for n,c in {'HareNose':(.560,.170,.160),'EyeWhite':(.86,.85,.82),'HareIris':(.300,.430,.560),'Pupil':(.004,.004,.004)}.items(): mat(n,c,.25)

# ---- Shapes ----

def loft(part,rings,sides,colour,spin=0):
    """Rings of (centre, half width, half height, tilt) closed at both ends. Colour gets the middle of a face and its normal."""
    if DET: rings=rings[::2] if len(rings)>4 else [rings[0],rings[-1]] if len(rings)==3 else [rings[0],rings[1],rings[-1]]; sides=4
    R=[]
    for i,(c,w,h,tilt) in enumerate(rings):
        o=math.pi/sides*(i%2)+spin; t=math.radians(tilt)
        R.append([V(c)+V((w*math.cos(a),-h*math.sin(a)*math.sin(t),h*math.sin(a)*math.cos(t))) for a in[o+math.tau*k/sides for k in range(sides)]])
    inside=sum((V(c) for c,_,_,_ in rings),V())/len(rings); T=[]
    for i in range(len(R)-1): # Rings are half a step apart, so that no edge runs along the body
        a,b=R[i],R[i+1]
        for k in range(sides):
            n=(k+1)%sides
            T+=[(a[k],a[n],b[k]),(a[n],b[n],b[k])] if i%2==0 else [(a[k],b[n],b[k]),(a[k],a[n],b[n])]
    for r in(R[0],R[-1]):
        m=sum(r,V())/sides; T+=[(r[k],r[(k+1)%sides],m) for k in range(sides)]
    for t in T:
        n=(t[1]-t[0]).cross(t[2]-t[0])
        if n.length<1e-9: continue
        m=(t[0]+t[1]+t[2])/3; j=min(range(len(rings)),key=lambda q:(V(rings[q][0])-m).length)
        if n.dot(m-V(rings[j][0]))<0 and j not in(0,len(rings)-1) or j in(0,len(rings)-1) and n.dot(m-inside)<0: t=(t[0],t[2],t[1]); n=-n
        part.face(t,colour(m,n.normalized()))
def lump(part,c,r,colour,sub=2,rough=.05,seed=0,squash=None):
    """A ball, a bit uneven, that may be squashed by a function"""
    v,f=ICO[1 if DET else sub]; P=[]
    for x in v:
        k=(1.08 if DET else 1)+rough*2*noise.noise((V((abs(x.x),x.y,x.z)) if c[0]==0 else x)*1.5+V((seed*3.1,7,seed))); p=V((x.x*r[0],x.y*r[1],x.z*r[2]))*k
        P.append(V(c)+(squash(p) if squash else p))
    for g in f:
        t=[P[i] for i in g]; part.face(t,colour(sum(t,V())/3,(t[1]-t[0]).cross(t[2]-t[0]).normalized()))
def fur(cream=None,seed=0,dark=0):
    """Darker along the back and lighter below, in patches. Cream says where the coat is pale."""
    def c(m,n):
        if cream and cream(m,n): return 'HareCream'
        k=.55*n.z+.9*noise.noise(V((abs(m.x),m.y,m.z))*4.2+V((seed,3,1)))+dark # Alike on both sides
        return 'HareDark' if k>.42 else 'HareMid' if k>-.18 else 'HareLight'
    return c
only=lambda name:lambda m,n:name

# ---- The hare ----

HARE={}; SIMPLE_HARE=[]
JOINT={'Rump':(0,-.06,.40),'Chest':(0,-.04,.42),'Head':(0,.27,.56),'Tail':(0,-.47,.42)}
# These are for the right, and mirrored for the left
SIDE={'Ear':(.085,.33,.80),'Thigh':(.205,-.22,.37),'Shin':(.235,-.03,.25),'Foot':(.225,-.27,.085),'Arm':(.125,.17,.35),'Hand':(.140,.09,.20)}
TOE=V((0,.355,-.085)); PAW=V((0,.12,-.17))   # From the heel to the tip of the toes, and from the elbow to the front paw
def part(name,build):
    global DET
    at=JOINT.get(name) or SIDE[name[:-1]]
    if name[-1]=='L' and name not in JOINT: at=(-at[0],at[1],at[2])
    for DET in(1,0): # The simpler one is for the distance
        p=Part(('mid_' if DET else '')+name); build(p); o=p.done(HAREC)
        o.data.transform(Matrix.Translation(-V(at))); o.location=at; o.rotation_mode='QUATERNION'
        if DET: o.hide_render=True; o.hide_set(True); SIMPLE_HARE.append(o)
    HARE[name]=o
def both(name,build):
    for side,s in(('R',1),('L',-1)):
        def b(p):
            q=Part('q'); build(q)
            for f in q.bm.faces:
                pts=[V((v.co.x*s,v.co.y,v.co.z)) for v in f.verts]; p.face(pts if s>0 else pts[::-1],q.slots[f.material_index])
            q.bm.free()
        part(name+side,b)
HAREC=bpy.data.collections.new('Hare'); sc.collection.children.link(HAREC); noise.seed_set(5)
belly=lambda z:lambda m,n:m.z<z and n.z<-.25
part('Rump',lambda p:lump(p,(0,-.20,.40),(.300,.315,.290),fur(belly(.27),1),2,.05,1))
part('Chest',lambda p:lump(p,(0,.10,.42),(.245,.285,.245),fur(lambda m,n:m.z<.33 and (n.z<-.2 or n.y>.45),2),2,.05,2))
part('Tail',lambda p:lump(p,(0,-.53,.45),(.100,.105,.115),only('HareCream'),1,.10,3))
EYE=(.158,.455,.700); EYER=.082
def head(p):
    face=lambda m,n:(m.y>.42 and m.z<.60) or (V((abs(m.x),m.y,m.z))-V(EYE)).length<EYER+.028 or (n.z<-.5)
    lump(p,(0,.40,.655),(.198,.215,.188),fur(face,4,-.05),2,.03,4,lambda q:V((q.x*(1-.30*max(0,q.y/.215)),q.y,q.z-.05*max(0,q.y/.215))))
    if DET: return
    for s in(-1,1): lump(p,(s*.052,.585,.575),(.070,.062,.056),only('HareCream'),1,.03,5) # Whisker pads
    lump(p,(0,.560,.522),(.055,.055,.040),only('HareCream'),1,.02,6)
    lump(p,(0,.634,.618),(.034,.024,.023),only('HareNose'),1,0)
part('Head',head)
def ear(p):
    # A leaf that is hollow in front. Along is up the ear, and wide is its half width there
    base=V(SIDE['Ear'])-V((0,0,.05)); up=V((.16,-.16,1)).normalized(); out=V((1,-.30,0)); out=(out-up*out.dot(up)).normalized(); front=out.cross(up); front=front if front.y>0 else -front
    prof=[(0,.040,.034),(.12,.066,.036),(.27,.082,.032),(.41,.064,.024),(.51,.028,.012)]; ring=[]
    if DET: prof=[prof[0],prof[2],prof[3]]
    for a,w,d in prof:
        c=base+up*a-front*(.10*a*a); ring.append([c-out*w+front*d*.55,c-out*w*.55-front*d,c+out*w*.55-front*d,c+out*w+front*d*.55,c+out*w*.62+front*d*.45,c+front*(-d*.35),c-out*w*.62+front*d*.45])
    tip=base+up*.565-front*.040; flip=out.cross(up).dot(front)>0
    def f(q,m): p.face(q if flip else q[::-1],m)
    for i in range(len(ring)-1):
        a,b=ring[i],ring[i+1]
        for k in range(7):
            n=(k+1)%7; inner=k in(4,5); m='HareEarTip' if i==(1 if DET else 3) and not inner else 'HareEarInner' if inner else fur(None,8,.05)((a[k]+b[n])/2,V((0,0,.2)))
            f([a[n],a[k],b[k]],m); f([a[n],b[k],b[n]],m)
    for k in range(7): f([ring[-1][(k+1)%7],ring[-1][k],tip],'HareEarTip')
both('Ear',ear)
both('Thigh',lambda p:lump(p,(.215,-.155,.315),(.115,.200,.185),fur(None,9),2,.05,9))
both('Shin',lambda p:loft(p,[((.235,-.01,.265),.052,.060,70),((.232,-.10,.200),.058,.062,60),((.228,-.21,.120),.044,.048,45),((.226,-.285,.075),.036,.040,30)],6,fur(None,10)))
both('Foot',lambda p:loft(p,[((.225,-.325,.066),.040,.040,90),((.225,-.25,.060),.060,.060,90),((.226,-.10,.056),.070,.056,90),((.228,.02,.058),.082,.058,90),((.228,.085,.046),.058,.042,90)],6,only('HareCream')))
both('Arm',lambda p:loft(p,[((.120,.20,.385),.062,.070,130),((.130,.15,.300),.066,.075,140),((.140,.09,.190),.046,.050,150)],6,fur(None,11)))
both('Hand',lambda p:loft(p,[((.140,.075,.225),.042,.046,130),((.140,.14,.125),.040,.042,125),((.140,.19,.055),.046,.046,110),((.140,.255,.036),.044,.034,90),((.140,.285,.030),.030,.022,90)],6,lambda m,n:'HareCream' if m.z<.12 else fur(None,12)(m,n)))

# The game draws the eyes itself, like those of the characters. These are for the pictures
EYES=[]; EYEC=bpy.data.collections.new('HareEyes'); sc.collection.children.link(EYEC)
def smooth_ball(name,at,r,m,cut=None):
    b=bmesh.new(); bmesh.ops.create_uvsphere(b,u_segments=32,v_segments=20,radius=r)
    if cut: bmesh.ops.bisect_plane(b,geom=b.verts[:]+b.edges[:]+b.faces[:],plane_co=cut[0],plane_no=cut[1],clear_inner=True)
    me=bpy.data.meshes.new(name); b.to_mesh(me); b.free(); me.materials.append(MATS[m]); [setattr(q,'use_smooth',True) for q in me.polygons]
    o=bpy.data.objects.new(name,me); EYEC.objects.link(o); o.parent=HARE['Head']; o.location=V(at)-V(JOINT['Head']); EYES.append(o); return o
for s in(-1,1):
    e=V((EYE[0]*s,EYE[1],EYE[2])); g=V((s*.62,1,.06)).normalized()
    smooth_ball('Eye',e,EYER,'EyeWhite'); smooth_ball('Iris',e,EYER*1.012,'HareIris',(g*EYER*.62,g)); smooth_ball('Pupil',e,EYER*1.024,'Pupil',(g*EYER*.88,g))
    smooth_ball('Lid',e,EYER*1.07,'HareCream',(V((0,0,EYER*.50)),V((0,-.25,1)).normalized()))

# What the game needs to know besides the joints: the right eye, and where that side touches the ground
for n,at in(('eye',EYE),('toe',V(SIDE['Foot'])+TOE),('paw',V(SIDE['Hand'])+PAW)):
    e=bpy.data.objects.new(n,None); e.location=at; e.empty_display_size=.05; HAREC.objects.link(e)
if 'export' in sys.argv:
    print('STAT Hare',sum(len(o.data.polygons) for o in HARE.values()),'triangles, from afar',sum(len(o.data.polygons) for o in SIMPLE_HARE))
    bpy.context.view_layer.active_layer_collection=bpy.context.view_layer.layer_collection.children['Hare']; bpy.ops.collection.exporter_add(name='IO_FH_gltf2'); e=HAREC.exporters[-1].export_properties
    e.filepath='//../../bin/models/hare.glb'; e.export_format='GLB'; e.export_yup=True; e.export_apply=True; e.export_draco_mesh_compression_enable=False; e.export_animations=False
    bpy.ops.wm.save_as_mainfile(filepath=ROOT+'art/props/animals.blend'); bpy.ops.collection.export_all(); sys.exit()

# ---- Moving ----

X=V((1,0,0))
def turn(deg): return Quaternion(X,math.radians(deg))            # Nose up
def ease(t): t=max(0,min(1,t)); return t*t*(3-2*t)
def wave(u,at): return math.cos(math.tau*(u-at))
def bend(a,b,p,q,ahead):
    """Where the joint between lengths a and b goes, from p to q. Ahead is the side it sticks out to."""
    d=q-p; l=min(max(d.length,abs(a-b)+1e-4),(a+b)*.999); d=d.normalized(); k=(a*a-b*b+l*l)/(2*l); h=math.sqrt(max(a*a-k*k,0))
    side=V((0,-d.z,d.y)); side=side.normalized(); side=side if side.y*ahead>0 else -side
    return p+d*k+side*h, p+d*l
def aim(old,new):
    """The turn about X from one direction to another"""
    return Quaternion(X,math.atan2(new.z,new.y)-math.atan2(old.z,old.y))
STRIDE,TIME=1.55,.56             # Metres and seconds for a whole hop
HIND,FORE=.30,.16                # Shares of it that the feet are down
def step(u,down,front,lift,tilt):
    """How a foot goes: ahead, up and its slope. It is down first, going back as fast as the ground."""
    u%=1; back=front-STRIDE*down
    if u<down: t=u/down; return front-STRIDE*u, 0, -tilt*ease((t-.35)/.65)
    t=(u-down)/(1-down); return back+(front-back)*ease(t), lift*math.sin(math.pi*min(1,t*1.05))**1.0, -tilt*(1-ease(t*1.9))+16*math.sin(math.pi*ease((t-.4)/.6))
def pose(u=None):
    """Places every part. Without a moment in the hop, it sits."""
    M={}; hop=u is not None
    if hop:
        rise=.055+.085*wave(u,.36); pitch=11*wave(u,.24); curl=15*wave(u,.98)
    else: rise,pitch,curl=.02,15,4
    body=V((0,-.05,.41+rise)); at=lambda q,r,p:body+turn(r)@(V(p)-V((0,-.05,.41)))
    front,rear=pitch-curl*.45,pitch+curl*.75
    M['Chest']=(at(0,front,JOINT['Chest']),turn(front)); M['Rump']=(at(0,rear,JOINT['Rump']),turn(rear))
    neck=at(0,front,JOINT['Head']); nod=(-.15 if hop else .1)*pitch+(4*wave(u,.80) if hop else 0); M['Head']=(neck,turn(nod))
    M['Tail']=(at(0,rear,JOINT['Tail']),turn(rear+(14*wave(u,.55) if hop else 0)))
    for s,n in((1,'R'),(-1,'L')):
        on=lambda k:V((SIDE[k][0]*s,SIDE[k][1],SIDE[k][2]))
        back=(26+17*wave(u,.62) if hop else 0)
        M['Ear'+n]=(neck+turn(nod)@(on('Ear')-V(JOINT['Head'])),turn(nod+back)@Quaternion(V((0,1,0)),math.radians(0 if hop else 0)))
        # Hind legs push off together
        hip=at(0,rear,on('Thigh')); toe=on('Foot')+TOE; slope=0
        if hop: ahead,up,slope=step(u+.02*(s<0),HIND,.245,.15,62); toe=V((toe.x,ahead,up))
        else: toe.z=0
        heel=toe-turn(slope)@TOE; a=(V(SIDE['Shin'])-V(SIDE['Thigh'])); b=(V(SIDE['Foot'])-V(SIDE['Shin'])); a.x=b.x=0
        h=V((0,hip.y,hip.z)); knee,heel2=bend(a.length,b.length,h,V((0,heel.y,heel.z)),1)
        x=lambda k,q:V((SIDE[k][0]*s,q.y,q.z))
        M['Thigh'+n]=(hip,aim(a,knee-h)); M['Shin'+n]=(x('Shin',knee),aim(b,heel2-knee)); M['Foot'+n]=(x('Foot',heel2),turn(slope))
        # Front paws land one after the other
        sh=at(0,front,on('Arm')); a=V(SIDE['Hand'])-V(SIDE['Arm']); a.x=0; b=PAW.copy(); paw=V((0,SIDE['Hand'][1]+PAW.y,.03))
        if hop: ahead,up,_=step(u-.58-.07*(s<0),FORE,.335,.17,0); paw=V((0,ahead,up+.022))
        h=V((0,sh.y,sh.z)); el,paw2=bend(a.length,b.length,h,paw,-1)
        M['Arm'+n]=(sh,aim(a,el-h)); M['Hand'+n]=(x('Hand',el),aim(b,paw2-el))
    for n,(p,q) in M.items(): HARE[n].location=p; HARE[n].rotation_quaternion=q
    return M

# ---- Pictures ----

def setup():
    for e in('BLENDER_EEVEE','BLENDER_EEVEE_NEXT'):
        try: sc.render.engine=e; break
        except TypeError: pass
    sc.view_settings.view_transform='Standard'; sc.eevee.taa_render_samples=16
    w=bpy.data.worlds.new('Sky'); sc.world=w; w.use_nodes=True; w.node_tree.nodes['Background'].inputs[0].default_value=(.42,.56,.74,1); w.node_tree.nodes['Background'].inputs[1].default_value=.75
    l=bpy.data.lights.new('Sun','SUN'); l.energy=3.1; l.color=(1,.95,.86); l.angle=.02; o=bpy.data.objects.new('Sun',l); o.rotation_euler=(math.radians(48),0,math.radians(145)); sc.collection.objects.link(o)
    mat('Ground',(.105,.150,.035),.95); mat('Stripe',(.085,.125,.028),.95)
def ground(stripes=False):
    p=Part('Ground')
    if not stripes: p.face([(-60,-60,0),(60,-60,0),(60,60,0),(-60,60,0)],'Ground')
    else:
        w=STRIDE/4
        for i in range(-60,60): p.face([(-30,i*w,0),(30,i*w,0),(30,(i+1)*w,0),(-30,(i+1)*w,0)],'Stripe' if i%2 else 'Ground')
    return p.done(sc.collection)
CAM=None
def shot(name,look,eye,lens,w,h,animate=None):
    global CAM
    if not CAM: CAM=bpy.data.objects.new('Cam',bpy.data.cameras.new('Cam')); sc.collection.objects.link(CAM); sc.camera=CAM
    CAM.location=eye; CAM.rotation_euler=(V(look)-V(eye)).to_track_quat('-Z','Y').to_euler(); CAM.data.lens=lens
    sc.render.resolution_x,sc.render.resolution_y=w,h; sc.render.filepath=OUT+name; bpy.ops.render.render(write_still=True)
if __name__=='__main__':
    print('STAT Hare',len(HARE),'parts',sum(len(o.data.polygons) for o in HARE.values()),'triangles',{n:len(o.data.polygons) for n,o in HARE.items()})
    low={}; slide={}; last={}
    for i in range(201): # No foot may sink into the ground, or slide while it is down
        u=i/200; pose(u)
        for n in('FootL','FootR','HandL','HandR'):
            o=HARE[n]; P=[o.location+o.rotation_quaternion@v.co for v in o.data.vertices]; low[n]=min(low.get(n,9),min(p.z for p in P))
            toe=o.location+o.rotation_quaternion@(TOE if n[0]=='F' else PAW); w=toe.y+u*STRIDE; down=(u%1<HIND-.03) if n[0]=='F' else (.59+.07*(n=='HandL')<u<.57+FORE+.07*(n=='HandL'))
            if down and n in last: slide[n]=slide.get(n,0)+abs(w-last[n])
            last[n]=w if down else None
            if not down: del last[n]
    print('STAT Hare lowest',{n:round(z,3) for n,z in low.items()},'slides',{n:round(z,3) for n,z in slide.items()})
    if 'check' in sys.argv: sys.exit()
    setup(); g=ground(); pose()
    for n,a in(('front',18),('side',90),('back',215),('three',50)):
        a=math.radians(a); shot('hare_%s.png'%n,(0,.02,.62),(2.95*math.sin(a),2.95*math.cos(a),1.1),50,800,700)
    seen=set(bpy.data.objects)
    for file,at,k in(('erratic_round',(-1.9,-1.6,0),.7),('blueberry_bush',(1.5,-1.0,0),1),('long_grass',(-1.1,-.5,0),1),('long_grass',(1.9,.1,0),.9),('spruce',(2.6,-5.5,0),1),('pine',(-3.4,-6.5,0),1)):
        path=ROOT+'bin/models/%s.glb'%file
        if not os.path.exists(path): continue
        bpy.ops.import_scene.gltf(filepath=path)
        for o in set(bpy.data.objects)-seen:
            seen.add(o)
            if o.name.startswith(('mid_','far_','tiny_','col_','hull_')): o.hide_render=True
            if not o.parent: o.location=V(o.location)*k+V(at); o.scale=[k*q for q in o.scale]
    shot('hare_world.png',(0,-.1,.62),(1.15,3.3,.85),38,1600,900)
    for o in seen:
        if o.type=='MESH': o.hide_render=True
    g.hide_render=True; g=ground(True)
    for i in range(8):
        u=i/8; pose(u); g.location.y=-(u*STRIDE)%(STRIDE/2); shot('hop_%d.png'%i,(0,.03,.55),(3.6,.5,.75),50,560,440)
    if 'hop' in sys.argv:
        N=round(TIME*50)
        for i in range(N):
            u=i/N; pose(u); g.location.y=-(u*STRIDE)%(STRIDE/2); shot('film/hop_%03d.png'%i,(0,.03,.62),(2.8,2.1,1.0),45,800,600)
