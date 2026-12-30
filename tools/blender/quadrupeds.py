"""Models the four-legged animals from parts that move, with the helpers of animals.py. See tools/README.md.

Forward is +Y, which the export turns into the game's -Z. Metres. Each part has its origin at the joint it turns about.

    blender -b --factory-startup --python tools/blender/quadrupeds.py                pictures, in build/blender
    blender -b --factory-startup --python tools/blender/quadrupeds.py -- export      only art/props/quadrupeds.blend and bin/models

The game makes them walk, with the rules in src/environment/Quadruped.cpp.
"""
import os, sys
mine=open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'animals.py')).read()
exec(mine[:mine.index('\n# ---- The hare ----')])
for n,c in {'WolfDark':(.060,.062,.068),'WolfMid':(.170,.165,.160),'WolfLight':(.330,.310,.285),'WolfPale':(.640,.600,.540),
 'BearDark':(.040,.022,.013),'BearMid':(.095,.050,.026),'BearLight':(.175,.098,.050),'BearPale':(.330,.205,.115),
 'DeerDark':(.150,.068,.028),'DeerMid':(.270,.125,.050),'DeerLight':(.400,.210,.092),'DeerPale':(.780,.690,.560),
 'BisonDark':(.026,.015,.010),'BisonMid':(.070,.038,.021),'BisonLight':(.210,.118,.056),'BisonPale':(.330,.200,.100),
 'Antler':(.420,.310,.190),'Horn':(.070,.062,.055),'HornTip':(.350,.320,.270),'Hoof':(.030,.026,.024),'Claw':(.110,.095,.080),'EarPink':(.420,.230,.180),
 'MooseDark':(.034,.020,.013),'MooseMid':(.078,.045,.026),'MooseLight':(.140,.084,.048),'MoosePale':(.330,.265,.200),
 'CaribouDark':(.085,.058,.040),'CaribouMid':(.175,.125,.088),'CaribouLight':(.330,.265,.205),'CaribouPale':(.720,.680,.600),
 'FoxDark':(.330,.088,.018),'FoxMid':(.500,.150,.028),'FoxLight':(.600,.230,.055),'FoxPale':(.790,.750,.680),'FoxSock':(.028,.020,.018),
 'PumaDark':(.260,.140,.066),'PumaMid':(.400,.230,.112),'PumaLight':(.490,.310,.170),'PumaPale':(.740,.650,.530),'PumaTip':(.050,.034,.026),
 'BobcatDark':(.075,.045,.028),'BobcatMid':(.290,.185,.108),'BobcatLight':(.400,.280,.178),'BobcatPale':(.740,.680,.580),
 'CoyoteDark':(.105,.082,.062),'CoyoteMid':(.260,.200,.145),'CoyoteLight':(.400,.290,.190),'CoyotePale':(.680,.600,.490),'CoyoteRust':(.380,.190,.090),
 'SkunkBlack':(.018,.016,.018),'SkunkDark':(.032,.029,.032),'SkunkWhite':(.800,.790,.760),
 'PorcupineDark':(.034,.026,.022),'PorcupineMid':(.070,.052,.041),'PorcupineLight':(.120,.090,.068),'Quill':(.680,.610,.470),'QuillDark':(.055,.042,.035),
 'ElkDark':(.090,.045,.024),'ElkMid':(.310,.185,.098),'ElkLight':(.440,.290,.165),'ElkPale':(.700,.590,.430)}.items(): mat(n,c,.9)
for n,c in {'NoseBlack':(.012,.011,.011),'WolfIris':(.486,.549,.588),'BearIris':(.612,.420,.188),'DeerIris':(.776,.525,.259),'BisonIris':(.231,.145,.086),
 'MooseIris':(.300,.190,.110),'CaribouIris':(.420,.280,.150),'FoxIris':(.820,.560,.200),'PumaIris':(.700,.600,.300),'BobcatIris':(.780,.650,.260),'CoyoteIris':(.760,.560,.240),
 'SkunkIris':(.200,.140,.100),'PorcupineIris':(.220,.150,.110),'ElkIris':(.360,.230,.130)}.items(): mat(n,tuple(x**2.2 for x in c) if 'Iris' in n else c,.25)

def along(p,rings,sides,colour):
    """A loft whose rings (centre, half width, half thickness) stand across the way it goes"""
    R=[]
    for i,(c,w,h) in enumerate(rings):
        d=V(rings[min(i+1,len(rings)-1)][0])-V(rings[max(i-1,0)][0]); R.append((c,w,h,math.degrees(math.atan2(d.z,d.y))))
    loft(p,R,sides,colour)
def coat(name,pale=None,seed=0,dark=0):
    """Darker along the back and lighter below, in patches, alike on both sides"""
    def c(m,n):
        if pale and pale(m,n): return name+'Pale'
        k=.55*n.z+.9*noise.noise(V((abs(m.x),m.y,m.z))*2.6+V((seed,3,1)))+dark
        return name+('Dark' if k>.40 else 'Mid' if k>-.20 else 'Light')
    return c

class Beast:
    def __init__(s,name,joints,sides,toe,paw,eye,eyer,lid):
        s.name=name; s.j=joints; s.s=sides; s.toe=V(toe); s.paw=V(paw) if paw else None; s.eye=V(eye); s.eyer=eyer; s.lid=lid; s.o={}; s.simple=[]
        s.c=bpy.data.collections.new(name); sc.collection.children.link(s.c)
    def part(s,name,build):
        global DET
        at=s.j.get(name) or s.s[name[:-1]]
        if name not in s.j and name[-1]=='L': at=(-at[0],at[1],at[2])
        for DET in(1,0):
            p=Part(('mid_' if DET else '')+name); build(p); o=p.done(s.c); o.name=s.name+('_mid_' if DET else '_')+name
            o.data.transform(Matrix.Translation(-V(at))); o.location=at
            o['part']=('mid_' if DET else '')+name
            if DET: o.hide_render=True; o.hide_set(True); s.simple.append(o)
            else: s.o[name]=o
    def both(s,name,build):
        for side,k in(('R',1),('L',-1)):
            def b(p):
                q=Part('q'); build(q)
                for f in q.bm.faces:
                    pts=[V((v.co.x*k,v.co.y,v.co.z)) for v in f.verts]; p.face(pts if k>0 else pts[::-1],q.slots[f.material_index])
                q.bm.free()
            s.part(name+side,b)
    def ear(s,length,width,lean,tone,inner,tip=None,cup=.30,pointed=False):
        """A leaf that is hollow in front, from its joint outwards"""
        base=V(s.s['Ear'])
        def b(p):
            up=V(lean).normalized(); front=V((.25,1,.1)); front=(front-up*front.dot(up)).normalized(); out=up.cross(front); out=out if out.x>0 else -out
            f=lambda q,m:p.face(q if out.cross(up).dot(front)>0 else q[::-1],m); rows=([(-.10,.95),(.15,1),(.60,.52)] if pointed else [(-.08,.45),(.35,1),(.72,.72)]) if not DET else [(-.08,.6),(.5 if not pointed else .15,1)]
            R=[[base+up*length*a-out*width*w, base+up*length*a-front*width*cup*w*1.6, base+up*length*a+out*width*w, base+up*length*a-front*width*cup*w*.5] for a,w in rows]
            for a,c in zip(R,R[1:]):
                for k in range(4): n=(k+1)%4; f([a[n],a[k],c[k],c[n]],inner if k in(2,3) else tone)
            e=base+up*length
            for k in range(4): f([R[-1][(k+1)%4],R[-1][k],e],inner if k in(2,3) and not tip else tip or tone)
        s.both('Ear',b)
    def empties(s):
        for n,at in(('eye',s.eye),('toe',s.toe),('paw',s.paw)):
            if at is None: continue # Birds have no front paws
            e=bpy.data.objects.new(s.name+'_'+n,None); e['part']=n; e.location=at; e.empty_display_size=.05; s.c.objects.link(e)
    def eyes(s):
        """Only for the pictures. The game draws its own"""
        for k in(-1,1):
            e=V((s.eye.x*k,s.eye.y,s.eye.z)); g=V((k*.62,1,.02)).normalized(); r=s.eyer
            for m,q,cut in(('EyeWhite',1,None),(s.name+'Iris',1.012,(g*r*.62,g)),('Pupil',1.024,(g*r*.90,g)),(s.lid,1.07,(V((0,0,r*.42)),V((0,-.25,1)).normalized()))):
                b=bmesh.new(); bmesh.ops.create_uvsphere(b,u_segments=28,v_segments=18,radius=r*q)
                if cut: bmesh.ops.bisect_plane(b,geom=b.verts[:]+b.edges[:]+b.faces[:],plane_co=cut[0],plane_no=cut[1],clear_inner=True)
                me=bpy.data.meshes.new('Eye'); b.to_mesh(me); b.free(); me.materials.append(MATS[m]); [setattr(f,'use_smooth',True) for f in me.polygons]
                o=bpy.data.objects.new('Eye',me); sc.collection.objects.link(o); o.location=e; EYES.append(o); o['of']=s.name
EYES=[]; BEASTS=[]; noise.seed_set(7)
def hoof(p,x,y,w): # Two toes, seen as one
    loft(p,[((x,y-.01,.10),w*.80,w*.80,90),((x,y+.015,.05),w,w*1.15,90),((x,y+.03,.0),w*1.15,w*1.45,90)],6,only('Hoof'))

def finish(blend):
    """Says how big they are, and on export writes a model of each, and the .blend"""
    for b in BEASTS: print('STAT',b.name,sum(len(o.data.polygons) for o in b.o.values()),'triangles, from afar',sum(len(o.data.polygons) for o in b.simple),'lowest',round(min((o.location+v.co).z for o in b.o.values() for v in o.data.vertices),3))
    if 'export' not in sys.argv: return
    # The parts of every animal have the same names in the game, so each goes out while it alone has them
    for b in BEASTS:
        for o in b.c.objects: o['was']=o.name; o.name=o['part']
        bpy.ops.object.select_all(action='DESELECT')
        for o in b.c.objects: o.hide_set(False); o.select_set(True)
        bpy.ops.export_scene.gltf(filepath=ROOT+'bin/models/%s.glb'%b.name.lower(),export_format='GLB',use_selection=True,export_yup=True,export_apply=True,export_draco_mesh_compression_enable=False,export_animations=False)
        for o in b.c.objects: o.name=o['was']; o.hide_set('_mid_' in o.name)
    bpy.ops.wm.save_as_mainfile(filepath=ROOT+'art/props/%s.blend'%blend); sys.exit()

# ---- Deer ----

def deer():
    b=Beast('Deer',{'Rump':(0,-.16,1.06),'Chest':(0,-.08,1.06),'Neck':(0,.33,1.07),'Head':(0,.72,1.58),'Tail':(0,-.74,1.16)},
     {'Ear':(.090,.70,1.72),'Thigh':(.125,-.48,1.00),'Shin':(.145,-.30,.70),'Foot':(.135,-.64,.45),'Arm':(.120,.32,.94),'Fore':(.130,.20,.70),'Hand':(.125,.26,.38)},
     (.135,-.55,0),(.125,.28,0),(.118,.86,1.655),.066,'DeerLight')
    white=lambda m,n:n.z<-.45
    b.part('Rump',lambda p:lump(p,(0,-.42,1.06),(.225,.37,.255),coat('Deer',lambda m,n:white(m,n) or m.y<-.66 and abs(m.x)<.14,1),2,.05,1))
    def chest(p): lump(p,(0,.16,1.05),(.225,.42,.285),coat('Deer',white,2),2,.05,2); lump(p,(0,-.14,1.045),(.205,.36,.235),coat('Deer',white,12),1 if DET else 2,.04,12)
    b.part('Chest',chest)
    b.part('Tail',lambda p:along(p,[((0,-.72,1.17),.045,.045),((0,-.80,1.10),.060,.045),((0,-.84,.98),.030,.026)],5,lambda m,n:'DeerPale' if n.y>-.2 else 'DeerDark'))
    b.part('Neck',lambda p:along(p,[((0,.31,1.05),.125,.150),((0,.44,1.18),.120,.165),((0,.60,1.38),.092,.120),((0,.71,1.56),.082,.098),((0,.74,1.64),.060,.070)],8,coat('Deer',lambda m,n:n.y>.62 and m.z>1.30,3)))
    def head(p):
        lump(p,(0,.80,1.66),(.112,.150,.110),coat('Deer',None,4,.10),2,.03,4)
        along(p,[((0,.84,1.645),.088,.082),((0,.96,1.600),.066,.062),((0,1.07,1.562),.054,.050),((0,1.115,1.548),.034,.034)],7,lambda m,n:'DeerPale' if n.z<-.15 or m.y>1.06 and n.z<.5 else 'DeerMid')
        lump(p,(0,1.118,1.575),(.034,.026,.024),only('NoseBlack'),1,0)
        for k in(-1,1): # Antlers sweep back, out and forward again
            A=[(k*.050,.74,1.74),(k*.120,.66,1.88),(k*.235,.62,2.02),(k*.300,.70,2.17),(k*.265,.84,2.27)]
            p.tube(A,[.024,.021,.018,.014,.004],'Antler',4 if DET else 5)
            for at,to in((1,(k*.110,.86,1.95)),(2,(k*.225,.80,2.13)),(3,(k*.385,.68,2.31))): p.tube([A[at],V(A[at]).lerp(V(to),.55)+V((0,0,-.012)),to],[.017,.013,.003],'Antler',3 if DET else 4)
    b.part('Head',head); b.ear(.235,.062,(1,-.10,.50),'DeerMid','EarPink')
    b.both('Thigh',lambda p:lump(p,(.120,-.45,.92),(.098,.185,.225),coat('Deer',None,5),2,.04,5))
    b.both('Shin',lambda p:along(p,[((.140,-.32,.76),.062,.090),((.143,-.42,.62),.052,.070),((.137,-.55,.51),.036,.046),((.135,-.645,.44),.034,.042)],6,coat('Deer',None,6)))
    def foot(p): along(p,[((.135,-.655,.475),.034,.045),((.135,-.62,.32),.026,.030),((.135,-.575,.14),.025,.028),((.135,-.56,.09),.032,.034)],6,coat('Deer',None,7,-.2)); hoof(p,.135,-.555,.036)
    b.both('Foot',foot)
    b.both('Arm',lambda p:lump(p,(.122,.27,.82),(.078,.125,.185),coat('Deer',None,8),2,.04,8))
    b.both('Fore',lambda p:along(p,[((.130,.20,.74),.048,.062),((.128,.225,.56),.036,.044),((.125,.26,.38),.032,.036)],6,coat('Deer',None,9)))
    def hand(p): along(p,[((.125,.262,.41),.035,.038),((.125,.26,.25),.025,.027),((.125,.26,.09),.031,.032)],6,coat('Deer',None,10,-.2)); hoof(p,.125,.265,.036)
    b.both('Hand',hand); return b

# ---- Wolf ----

def wolf():
    b=Beast('Wolf',{'Rump':(0,-.12,.80),'Chest':(0,-.06,.80),'Neck':(0,.26,.85),'Head':(0,.60,1.06),'Tail':(0,-.60,.86)},
     {'Ear':(.088,.62,1.235),'Thigh':(.110,-.40,.74),'Shin':(.125,-.25,.50),'Foot':(.120,-.53,.27),'Arm':(.110,.26,.70),'Fore':(.120,.14,.51),'Hand':(.120,.21,.22)},
     (.120,-.40,0),(.120,.28,0),(.104,.775,1.150),.058,'WolfLight')
    low=lambda m,n:n.z<-.40
    b.part('Rump',lambda p:lump(p,(0,-.33,.79),(.165,.31,.185),coat('Wolf',low,1),2,.06,1))
    def chest(p): lump(p,(0,.14,.78),(.185,.35,.235),coat('Wolf',lambda m,n:low(m,n) or n.y>.75,2),2,.06,2); lump(p,(0,-.12,.80),(.158,.32,.182),coat('Wolf',low,12),1 if DET else 2,.05,12)
    b.part('Chest',chest)
    b.part('Neck',lambda p:along(p,[((0,.24,.84),.150,.180),((0,.36,.92),.178,.205),((0,.50,1.02),.150,.172),((0,.60,1.09),.115,.125)],8,coat('Wolf',lambda m,n:n.z<-.05 and n.y>-.3,3,.05)))
    def head(p):
        lump(p,(0,.68,1.130),(.152,.162,.130),coat('Wolf',lambda m,n:abs(m.x)>.085 and m.z<1.10,4,.10),2,.03,4)
        along(p,[((0,.74,1.095),.102,.084),((0,.845,1.066),.070,.062),((0,.925,1.052),.056,.050),((0,.960,1.046),.036,.034)],7,lambda m,n:'WolfPale' if n.z<.25 else 'WolfMid')
        lump(p,(0,.962,1.082),(.033,.026,.025),only('NoseBlack'),1,0)
        if not DET:
            for k in(-1,1): lump(p,(k*.135,.61,1.050),(.068,.085,.110),only('WolfPale'),1,.08,5) # Whiskers
    b.part('Head',head); b.ear(.165,.068,(.24,-.10,1),'WolfMid','EarPink','WolfDark',pointed=True)
    b.part('Tail',lambda p:along(p,[((0,-.57,.87),.045,.045),((0,-.68,.78),.075,.078),((0,-.77,.62),.082,.082),((0,-.82,.47),.055,.055),((0,-.835,.38),.018,.018)],7,lambda m,n:'WolfDark' if m.z<.46 else coat('Wolf',low,6)(m,n)))
    b.both('Thigh',lambda p:lump(p,(.108,-.38,.67),(.080,.155,.185),coat('Wolf',None,5),2,.05,5))
    b.both('Shin',lambda p:along(p,[((.122,-.27,.54),.052,.072),((.124,-.36,.43),.042,.054),((.120,-.46,.32),.031,.038),((.120,-.535,.26),.029,.036)],6,coat('Wolf',None,7)))
    def foot(p): along(p,[((.120,-.545,.29),.029,.038),((.120,-.52,.17),.028,.030),((.120,-.485,.07),.032,.034)],6,lambda m,n:'WolfPale' if m.z<.13 else 'WolfLight'); along(p,[((.120,-.52,.034),.040,.034),((.120,-.45,.040),.052,.040),((.120,-.39,.028),.040,.028)],6,only('WolfPale'))
    b.both('Foot',foot)
    b.both('Arm',lambda p:lump(p,(.112,.21,.61),(.066,.108,.155),coat('Wolf',None,8),2,.05,8))
    b.both('Fore',lambda p:along(p,[((.120,.14,.55),.042,.056),((.120,.175,.38),.033,.038),((.120,.21,.22),.030,.033)],6,coat('Wolf',None,9)))
    def hand(p): along(p,[((.120,.21,.24),.031,.034),((.120,.215,.13),.028,.029),((.120,.225,.055),.034,.034)],6,lambda m,n:'WolfPale' if m.z<.13 else 'WolfLight'); along(p,[((.120,.195,.034),.040,.034),((.120,.255,.042),.054,.042),((.120,.315,.030),.042,.030)],6,only('WolfPale'))
    b.both('Hand',hand); return b

# ---- Bear ----

def bear():
    b=Beast('Bear',{'Rump':(0,-.20,.92),'Chest':(0,-.10,.94),'Neck':(0,.38,1.00),'Head':(0,.80,1.10),'Tail':(0,-.88,.98)},
     {'Ear':(.155,.86,1.33),'Thigh':(.225,-.50,.80),'Shin':(.265,-.38,.45),'Foot':(.265,-.56,.13),'Arm':(.235,.38,.86),'Fore':(.265,.20,.56),'Hand':(.265,.30,.15)},
     (.265,-.20,0),(.265,.46,0),(.128,1.075,1.215),.062,'BearLight')
    b.part('Rump',lambda p:lump(p,(0,-.40,.92),(.365,.50,.370),coat('Bear',None,1),2,.06,1))
    def chest(p): lump(p,(0,.18,.94),(.360,.52,.385),coat('Bear',None,2),2,.06,2); lump(p,(0,.30,1.10),(.270,.42,.280),coat('Bear',None,3),1 if DET else 2,.05,3); lump(p,(0,-.12,.90),(.345,.46,.345),coat('Bear',None,12),1 if DET else 2,.05,12) # With the hump
    b.part('Chest',chest)
    b.part('Tail',lambda p:lump(p,(0,-.90,.97),(.075,.075,.085),only('BearDark'),1,.08,3))
    b.part('Neck',lambda p:along(p,[((0,.36,.99),.290,.315),((0,.56,1.05),.275,.285),((0,.76,1.11),.235,.235),((0,.86,1.13),.190,.190)],8,coat('Bear',None,4)))
    def head(p):
        lump(p,(0,.94,1.165),(.215,.225,.195),coat('Bear',None,5),2,.03,4)
        along(p,[((0,1.05,1.120),.142,.122),((0,1.16,1.092),.116,.100),((0,1.245,1.076),.098,.082),((0,1.285,1.070),.066,.058)],7,lambda m,n:'BearPale' if m.y>1.08 else 'BearLight')
        lump(p,(0,1.285,1.128),(.054,.036,.038),only('NoseBlack'),1,0)
        if not DET:
            for k in(-1,1): lump(p,(k*.155,.95,1.075),(.085,.115,.110),coat('Bear',None,6,-.1),1,.05,5)
    b.part('Head',head); b.ear(.120,.075,(.35,-.05,1),'BearMid','BearPale',None,.22)
    b.both('Thigh',lambda p:lump(p,(.225,-.48,.69),(.160,.240,.270),coat('Bear',None,7),2,.05,5))
    b.both('Shin',lambda p:along(p,[((.258,-.38,.56),.120,.155),((.266,-.45,.35),.100,.122),((.265,-.54,.19),.082,.094),((.265,-.565,.10),.070,.078)],7,coat('Bear',None,8)))
    def foot(p,y=-.57,x=.265):
        along(p,[((x,y,.070),.070,.068),((x,y+.12,.075),.092,.075),((x,y+.27,.062),.105,.062),((x,y+.36,.045),.085,.045)],7,only('BearDark'))
        if not DET:
            for k in(-1,0,1): p.tube([(x+k*.055,y+.345,.050),(x+k*.060,y+.405,.034),(x+k*.060,y+.430,.008)],[.015,.012,.002],'Claw',4)
    b.both('Foot',foot)
    b.both('Arm',lambda p:lump(p,(.240,.31,.72),(.130,.190,.250),coat('Bear',None,9),2,.05,8))
    b.both('Fore',lambda p:along(p,[((.262,.20,.62),.098,.125),((.266,.23,.40),.086,.100),((.265,.29,.20),.076,.084),((.265,.30,.12),.068,.072)],7,coat('Bear',None,10)))
    b.both('Hand',lambda p:foot(p,.205)); return b

# ---- Bison ----

def bison():
    b=Beast('Bison',{'Rump':(0,-.34,1.14),'Chest':(0,-.20,1.16),'Neck':(0,.34,1.24),'Head':(0,.92,1.22),'Tail':(0,-1.18,1.30)},
     {'Ear':(.225,.94,1.28),'Thigh':(.200,-.86,1.02),'Shin':(.235,-.66,.72),'Foot':(.225,-1.00,.45),'Arm':(.235,.40,.98),'Fore':(.260,.24,.72),'Hand':(.255,.32,.36)},
     (.225,-.90,0),(.255,.34,0),(.212,1.115,1.170),.066,'BisonMid')
    b.part('Rump',lambda p:lump(p,(0,-.66,1.10),(.325,.60,.375),coat('Bison',None,1,-.42),2,.05,1))
    def chest(p):
        lump(p,(0,.16,1.18),(.395,.64,.500),coat('Bison',None,2,-.30),2,.05,2)
        lump(p,(0,.24,1.42),(.300,.66,.500),coat('Bison',None,3,-.10),1 if DET else 2,.05,3); lump(p,(0,-.30,1.12),(.335,.50,.390),coat('Bison',None,12,-.38),1 if DET else 2,.05,12) # The hump
    b.part('Chest',chest)
    b.part('Tail',lambda p:(p.tube([(0,-1.17,1.32),(0,-1.28,1.18),(0,-1.31,.92),(0,-1.31,.78)],[.036,.026,.018,.020],'BisonMid',4 if DET else 5),along(p,[((0,-1.31,.84),.026,.026),((0,-1.31,.72),.052,.052),((0,-1.31,.56),.012,.012)],5,only('BisonDark'))))
    b.part('Neck',lambda p:along(p,[((0,.36,1.26),.330,.440),((0,.60,1.24),.320,.400),((0,.82,1.22),.280,.330),((0,.95,1.20),.215,.250)],8,coat('Bison',None,4,.30)))
    def head(p):
        lump(p,(0,1.02,1.20),(.225,.215,.250),coat('Bison',None,5,.45),2,.05,4)
        lump(p,(0,1.02,1.42),(.185,.180,.115),only('BisonDark'),1 if DET else 2,.10,6) # Woolly crown
        along(p,[((0,1.08,1.12),.165,.150),((0,1.17,.97),.128,.120),((0,1.25,.84),.112,.100),((0,1.27,.78),.080,.070)],7,lambda m,n:'BisonMid' if m.z>.90 else 'BisonDark')
        lump(p,(0,1.315,.850),(.075,.045,.050),only('NoseBlack'),1,0)
        along(p,[((0,1.02,1.00),.120,.130),((0,1.05,.84),.095,.095),((0,1.07,.68),.050,.050),((0,1.08,.58),.010,.010)],6,only('BisonDark')) # Beard
        for k in(-1,1): p.tube([(k*.185,1.00,1.38),(k*.300,1.01,1.39),(k*.365,1.02,1.47),(k*.350,1.03,1.60)],[.050,.042,.030,.004],'Horn',4 if DET else 6,pick=lambda i,k:'HornTip' if i==2 else 'Horn')
    b.part('Head',head); b.ear(.150,.050,(1,-.25,-.15),'BisonDark','BisonMid')
    b.both('Thigh',lambda p:lump(p,(.200,-.82,.93),(.135,.250,.255),coat('Bison',None,7,-.35),2,.05,5))
    b.both('Shin',lambda p:along(p,[((.230,-.68,.78),.085,.120),((.234,-.78,.63),.070,.092),((.228,-.91,.51),.050,.062),((.225,-1.005,.44),.047,.056)],6,coat('Bison',None,8,-.1)))
    def foot(p): along(p,[((.225,-1.015,.48),.048,.060),((.225,-.98,.32),.040,.044),((.225,-.93,.14),.041,.045),((.225,-.915,.09),.050,.052)],6,only('BisonDark')); hoof(p,.225,-.910,.058)
    b.both('Foot',foot)
    def arm(p): lump(p,(.235,.34,.86),(.130,.210,.240),coat('Bison',None,9,.15),2,.07,8)
    b.both('Arm',arm)
    b.both('Fore',lambda p:along(p,[((.258,.24,.78),.092,.120),((.260,.265,.58),.082,.100),((.256,.31,.42),.054,.060),((.255,.32,.35),.046,.050)],6,only('BisonDark')))
    def hand(p): along(p,[((.255,.322,.39),.048,.052),((.255,.32,.24),.039,.042),((.255,.32,.09),.049,.050)],6,only('BisonDark')); hoof(p,.255,.325,.058)
    b.both('Hand',hand); return b

# ---- Moose ----

def moose():
    b=Beast('Moose',{'Rump':(0,-.30,1.60),'Chest':(0,-.14,1.64),'Neck':(0,.50,1.72),'Head':(0,1.00,1.98),'Tail':(0,-1.10,1.70)},
     {'Ear':(.125,.98,2.12),'Thigh':(.190,-.78,1.46),'Shin':(.215,-.54,1.05),'Foot':(.205,-1.00,.68),'Arm':(.195,.46,1.40),'Fore':(.215,.28,1.05),'Hand':(.210,.37,.58)},
     (.205,-.88,0),(.210,.40,0),(.135,1.205,2.065),.062,'MooseMid')
    b.part('Rump',lambda p:lump(p,(0,-.62,1.57),(.295,.56,.350),coat('Moose',None,1),2,.05,1))
    def chest(p):
        lump(p,(0,.14,1.63),(.320,.58,.430),coat('Moose',None,2,.05),2,.05,2)
        lump(p,(0,.26,1.84),(.215,.50,.320),coat('Moose',None,3,-.05),1 if DET else 2,.05,3); lump(p,(0,-.24,1.59),(.300,.48,.365),coat('Moose',None,12),1 if DET else 2,.05,12) # High shoulders
    b.part('Chest',chest)
    b.part('Tail',lambda p:lump(p,(0,-1.14,1.67),(.050,.060,.095),only('MooseMid'),1,.08,3))
    b.part('Neck',lambda p:along(p,[((0,.46,1.70),.235,.310),((0,.68,1.82),.205,.260),((0,.90,1.94),.165,.200),((0,1.04,2.01),.125,.145)],8,coat('Moose',None,4,.12)))
    def head(p):
        lump(p,(0,1.10,2.02),(.150,.200,.155),coat('Moose',None,5),2,.03,4)
        along(p,[((0,1.17,1.990),.122,.125),((0,1.38,1.880),.094,.108),((0,1.55,1.775),.108,.122),((0,1.66,1.700),.098,.108),((0,1.71,1.655),.058,.062)],8,lambda m,n:'MooseLight' if m.y>1.46 else 'MooseMid') # The long nose hangs over
        if not DET:
            for k in(-1,1): lump(p,(k*.062,1.685,1.745),(.024,.030,.022),only('NoseBlack'),1,0)
        along(p,[((0,1.14,1.90),.050,.075),((0,1.17,1.76),.050,.055),((0,1.18,1.62),.032,.035),((0,1.18,1.52),.006,.006)],5,only('MooseDark')) # The bell under its chin
        for k in(-1,1): # Antlers like open hands
            stem=V((k*.36,1.00,2.20)); p.tube([(k*.075,1.02,2.14),(k*.22,1.02,2.155),stem],[.040,.034,.040],'Antler',4 if DET else 6)
            u=V((k*.80,-.10,.60)).normalized(); v=V((0,-1,.16)).normalized(); edge=[]; n=6 if DET else 15
            for i in range(n): # Points and dips in turn
                a=math.radians(-118+226*i/(n-1)); r=(.50 if i%2==0 else .345)*(1.08 if a>0 else .86)*(1 if not DET else .92)
                edge.append(stem+(u*math.cos(a)*r*.92+v*math.sin(a)*r+V((0,0,.05 if i%2==0 else 0))))
            low=stem-u*.03; w=u.cross(v).normalized()*.011; w=w if w.z>0 else -w
            for a,c in zip(edge,edge[1:]):
                for d,f in((w,1),(-w,-1)):
                    t=[low+d,a+d*.4,c+d*.4]; t=t if (t[1]-t[0]).cross(t[2]-t[0]).dot(d)>0 else [t[0],t[2],t[1]]; p.face(t,'Antler')
    b.part('Head',head); b.ear(.235,.060,(1,-.20,.45),'MooseMid','MoosePale')
    b.both('Thigh',lambda p:lump(p,(.185,-.74,1.34),(.130,.240,.300),coat('Moose',None,7),2,.05,5))
    leg=lambda seed:lambda m,n:'MoosePale' if m.z<.80 else coat('Moose',None,seed)(m,n)
    b.both('Shin',lambda p:along(p,[((.205,-.60,1.11),.060,.070),((.215,-.68,.96),.070,.090),((.208,-.88,.78),.050,.062),((.205,-1.005,.67),.047,.057)],6,leg(8)))
    def foot(p): along(p,[((.205,-1.015,.71),.047,.060),((.205,-.98,.48),.036,.042),((.205,-.92,.20),.036,.040),((.205,-.895,.10),.048,.050)],6,only('MoosePale')); hoof(p,.205,-.885,.056)
    b.both('Foot',foot)
    b.both('Arm',lambda p:lump(p,(.195,.40,1.24),(.115,.180,.260),coat('Moose',None,9),2,.05,8))
    b.both('Fore',lambda p:along(p,[((.213,.28,1.11),.072,.095),((.213,.315,.85),.055,.066),((.210,.365,.62),.046,.052),((.210,.37,.56),.044,.048)],6,leg(10)))
    def hand(p): along(p,[((.210,.372,.61),.047,.051),((.210,.375,.38),.036,.039),((.210,.38,.18),.036,.039),((.210,.385,.10),.047,.048)],6,only('MoosePale')); hoof(p,.210,.385,.056)
    b.both('Hand',hand); return b

# ---- Caribou ----

def caribou():
    b=Beast('Caribou',{'Rump':(0,-.16,1.06),'Chest':(0,-.08,1.07),'Neck':(0,.36,1.08),'Head':(0,.86,1.40),'Tail':(0,-.78,1.18)},
     {'Ear':(.100,.84,1.53),'Thigh':(.140,-.50,.98),'Shin':(.160,-.31,.70),'Foot':(.150,-.67,.44),'Arm':(.135,.34,.92),'Fore':(.145,.21,.69),'Hand':(.140,.28,.37)},
     (.150,-.58,0),(.140,.30,0),(.112,1.005,1.470),.062,'CaribouMid')
    low=lambda m,n:n.z<-.55
    b.part('Rump',lambda p:lump(p,(0,-.44,1.05),(.250,.39,.285),coat('Caribou',lambda m,n:low(m,n) or m.y<-.68 and abs(m.x)<.17,1),2,.05,1))
    def chest(p): lump(p,(0,.17,1.05),(.250,.44,.315),coat('Caribou',lambda m,n:low(m,n) or m.y>.42,2),2,.05,2); lump(p,(0,-.14,1.04),(.235,.38,.270),coat('Caribou',low,12),1 if DET else 2,.04,12)
    b.part('Chest',chest)
    b.part('Tail',lambda p:along(p,[((0,-.76,1.19),.048,.046),((0,-.84,1.12),.060,.044),((0,-.87,1.02),.026,.022)],5,only('CaribouPale')))
    def neck(p):
        along(p,[((0,.32,1.05),.165,.215),((0,.50,1.16),.150,.205),((0,.70,1.29),.120,.160),((0,.88,1.41),.092,.112),((0,.93,1.44),.070,.080)],8,lambda m,n:'CaribouPale' if n.z<.72 else 'CaribouLight')
        if not DET: # A mane under the throat
            for i in range(4): y=.42+.13*i; z=1.00+.075*i; along(p,[((0,y,z+.08),.070,.070),((0,y+.01,z-.04),.052,.052),((0,y+.02,z-.14+.02*i),.006,.006)],5,only('CaribouPale'))
    b.part('Neck',neck)
    def head(p):
        lump(p,(0,.94,1.475),(.118,.155,.115),coat('Caribou',None,4,.15),2,.03,4)
        along(p,[((0,.98,1.455),.092,.090),((0,1.12,1.400),.073,.076),((0,1.25,1.350),.072,.070),((0,1.31,1.325),.048,.048)],7,lambda m,n:'CaribouPale' if m.y>1.22 or n.z<-.4 else 'CaribouDark')
        lump(p,(0,1.312,1.355),(.040,.028,.026),only('NoseBlack'),1,0)
        s=3 if DET else 5
        for k in(-1,1): # A long beam back and up and forward again, and a shovel over the nose
            A=[V((k*.050,.88,1.56)),V((k*.140,.73,1.68)),V((k*.250,.62,1.84)),V((k*.320,.63,2.02)),V((k*.305,.75,2.17)),V((k*.250,.91,2.24))]
            p.tube(A,[.028,.025,.022,.020,.017,.006],'Antler',s)
            for at,to in((3,(k*.365,.47,2.11)),(4,(k*.335,.68,2.33)),(4,(k*.255,.92,2.10)),(5,(k*.230,.95,2.36))):
                if DET and at==5: continue
                p.tube([A[at],A[at].lerp(V(to),.55)+V((0,0,-.012)),to],[.018,.013,.003],'Antler',3 if DET else 4)
            p.tube([A[0]+V((k*.03,-.05,.06)),V((k*.120,1.00,1.72)),V((k*.105,1.14,1.80))],[.020,.017,.012],'Antler',3 if DET else 4)
            if not DET:
                for d in(-.035,.0,.035): p.tube([(k*.105,1.12,1.79),(k*.105+d,1.24,1.86+abs(d)*.3)],[.013,.003],'Antler',3)
        shovel=[(.040,1.02,1.60),(.052,1.16,1.62),(.050,1.30,1.68),(.046,1.33,1.78),(.044,1.20,1.74),(.040,1.06,1.68)]
        for x in((.007,1),(-.007,-1)): f=[V((c[0]+x[0],c[1],c[2])) for c in shovel]; p.face(f if x[1]>0 else f[::-1],'Antler')
        p.tube([(.045,.89,1.565),(.045,1.04,1.63)],[.020,.018],'Antler',3)
    b.part('Head',head); b.ear(.165,.050,(1,-.15,.35),'CaribouMid','CaribouPale')
    b.both('Thigh',lambda p:lump(p,(.135,-.47,.90),(.108,.200,.235),coat('Caribou',None,5),2,.04,5))
    b.both('Shin',lambda p:along(p,[((.152,-.36,.75),.050,.062),((.158,-.43,.62),.058,.078),((.152,-.57,.50),.042,.052),((.150,-.675,.43),.039,.047)],6,coat('Caribou',None,6,.25)))
    ring=lambda m,n:'CaribouPale' if m.z<.16 else 'CaribouDark'
    def foot(p): along(p,[((.150,-.685,.465),.039,.050),((.150,-.65,.31),.031,.035),((.150,-.605,.14),.032,.035),((.150,-.590,.09),.042,.043)],6,ring); hoof(p,.150,-.585,.048)
    b.both('Foot',foot)
    b.both('Arm',lambda p:lump(p,(.135,.29,.81),(.088,.138,.190),coat('Caribou',None,8),2,.04,8))
    b.both('Fore',lambda p:along(p,[((.143,.21,.73),.055,.070),((.141,.24,.55),.043,.050),((.140,.275,.37),.038,.042)],6,coat('Caribou',None,9,.25)))
    def hand(p): along(p,[((.140,.282,.40),.040,.043),((.140,.28,.25),.031,.033),((.140,.28,.09),.041,.042)],6,ring); hoof(p,.140,.285,.048)
    b.both('Hand',hand); return b

# ---- Fox ----

def fox():
    b=Beast('Fox',{'Rump':(0,-.08,.47),'Chest':(0,-.04,.47),'Neck':(0,.17,.50),'Head':(0,.36,.625),'Tail':(0,-.36,.50)},
     {'Ear':(.066,.375,.745),'Thigh':(.066,-.24,.43),'Shin':(.076,-.15,.29),'Foot':(.074,-.32,.155),'Arm':(.064,.16,.40),'Fore':(.070,.09,.295),'Hand':(.070,.135,.125)},
     (.074,-.245,0),(.070,.175,0),(.074,.480,.680),.042,'FoxMid')
    low=lambda m,n:n.z<-.50
    b.part('Rump',lambda p:lump(p,(0,-.19,.465),(.096,.190,.106),coat('Fox',low,1),2,.05,1))
    def chest(p): lump(p,(0,.09,.460),(.104,.205,.128),coat('Fox',lambda m,n:low(m,n) or n.y>.65 and n.z<.3,2),2,.05,2); lump(p,(0,-.07,.468),(.092,.190,.106),coat('Fox',low,12),1 if DET else 2,.04,12)
    b.part('Chest',chest)
    b.part('Neck',lambda p:along(p,[((0,.155,.495),.082,.098),((0,.23,.545),.094,.108),((0,.31,.600),.084,.094),((0,.37,.640),.066,.070)],8,coat('Fox',lambda m,n:n.z<-.10 and n.y>-.3,3)))
    def head(p):
        lump(p,(0,.420,.668),(.106,.102,.084),coat('Fox',lambda m,n:m.z<.652 and m.y>.38 or n.z<-.4,4,.0),2,.02,4)
        along(p,[((0,.470,.650),.066,.052),((0,.540,.634),.040,.036),((0,.595,.625),.026,.026),((0,.622,.622),.016,.016)],7,lambda m,n:'FoxPale' if n.z<.15 else 'FoxMid')
        lump(p,(0,.624,.638),(.019,.015,.015),only('NoseBlack'),1,0)
    b.part('Head',head); b.ear(.140,.052,(.26,-.10,1),'FoxSock','FoxPale','FoxSock',pointed=True)
    b.part('Tail',lambda p:along(p,[((0,-.34,.505),.030,.030),((0,-.43,.470),.058,.060),((0,-.55,.400),.082,.084),((0,-.67,.330),.078,.080),((0,-.75,.290),.050,.052),((0,-.80,.270),.008,.008)],7,lambda m,n:'FoxPale' if m.y<-.70 else coat('Fox',None,6)(m,n))) # The brush
    b.both('Thigh',lambda p:lump(p,(.066,-.225,.385),(.048,.092,.108),coat('Fox',None,5),2,.05,5))
    b.both('Shin',lambda p:along(p,[((.074,-.16,.315),.032,.044),((.075,-.215,.25),.025,.033),((.074,-.28,.19),.018,.022),((.074,-.322,.15),.017,.021)],6,coat('Fox',None,7)))
    def foot(p): along(p,[((.074,-.328,.168),.017,.022),((.074,-.315,.10),.016,.018),((.074,-.295,.04),.019,.020)],6,only('FoxSock')); along(p,[((.074,-.315,.020),.023,.020),((.074,-.275,.024),.030,.024),((.074,-.235,.016),.022,.016)],6,only('FoxSock'))
    b.both('Foot',foot)
    b.both('Arm',lambda p:lump(p,(.065,.130,.350),(.038,.062,.088),coat('Fox',None,8),2,.05,8))
    b.both('Fore',lambda p:along(p,[((.070,.09,.318),.024,.032),((.070,.112,.22),.019,.022),((.070,.135,.125),.017,.019)],6,lambda m,n:'FoxSock' if m.z<.23 else 'FoxMid'))
    def hand(p): along(p,[((.070,.135,.138),.018,.020),((.070,.138,.075),.016,.017),((.070,.143,.032),.020,.020)],6,only('FoxSock')); along(p,[((.070,.125,.020),.023,.020),((.070,.160,.025),.031,.025),((.070,.195,.017),.023,.017)],6,only('FoxSock'))
    b.both('Hand',hand); return b

# ---- Legs that several kinds share ----

def paw_legs(b,kx,ky,kz,t,tone,sock):
    """A fox's, larger or smaller by some factors to the side, ahead, up and in thickness. Tone and sock say the colours."""
    at=lambda x,y,z:(x*kx,y*ky,z*kz); w=lambda R:[(at(*c),a*t,h*t) for c,a,h in R]
    b.both('Thigh',lambda p:lump(p,at(.066,-.225,.385),(.048*t,.092*t,.108*t),tone,2,.05,5))
    b.both('Shin',lambda p:along(p,w([((.074,-.165,.312),.029,.038),((.075,-.215,.25),.025,.033),((.074,-.28,.19),.018,.022),((.074,-.322,.15),.017,.021)]),6,tone))
    sole=lambda p,y:along(p,[((.072*kx,y*ky-.030*t,.020*t),.023*t,.020*t),((.072*kx,y*ky+.008*t,.025*t),.031*t,.025*t),((.072*kx,y*ky+.046*t,.017*t),.023*t,.017*t)],6,sock)
    def foot(p): along(p,w([((.074,-.328,.168),.017,.022),((.074,-.315,.10),.016,.018),((.073,-.290,.045),.019,.020)]),6,sock); sole(p,-.275)
    b.both('Foot',foot)
    b.both('Arm',lambda p:lump(p,at(.065,.130,.350),(.038*t,.062*t,.088*t),tone,2,.05,8))
    b.both('Fore',lambda p:along(p,w([((.070,.09,.318),.024,.032),((.070,.112,.22),.019,.022),((.070,.135,.125),.017,.019)]),6,tone))
    def hand(p): along(p,w([((.070,.135,.138),.018,.020),((.070,.138,.075),.016,.017),((.071,.146,.036),.020,.020)]),6,sock); sole(p,.153)
    b.both('Hand',hand)
def paw_joints(kx,ky,kz,t,ear):
    at=lambda x,y,z:(x*kx,y*ky,z*kz)
    return {'Ear':ear,'Thigh':at(.066,-.24,.43),'Shin':at(.076,-.15,.29),'Foot':at(.074,-.32,.155),'Arm':at(.064,.16,.40),'Fore':at(.070,.09,.295),'Hand':at(.070,.135,.125)},(.072*kx,-.275*ky+.020*t,0),(.072*kx,.153*ky+.020*t,0)
def trunk(b,rump,mid,chest,tone,low=None):
    """The two halves of the body, each from (y, z, half width, half length, half height)"""
    ball=lambda p,q,seed,sub=2:lump(p,(0,q[0],q[1]),q[2:],tone(seed),sub,.05,seed)
    b.part('Rump',lambda p:ball(p,rump,1)); b.part('Chest',lambda p:(ball(p,chest,2),ball(p,mid,12,1 if DET else 2)))
def snout(p,rings,colour): along(p,[((0,y,z),w,h) for y,z,w,h in rings],7,colour)

# ---- Cats: puma and bobcat ----

def puma():
    k=(1.70,2.10,1.70,1.75); side,toe,paw=paw_joints(*k,(.092,.675,1.105))
    b=Beast('Puma',{'Rump':(0,-.17,.80),'Chest':(0,-.08,.80),'Neck':(0,.36,.84),'Head':(0,.62,.97),'Tail':(0,-.73,.85)},side,toe,paw,(.088,.812,1.040),.046,'PumaMid')
    fur=lambda seed:coat('Puma',lambda m,n:n.z<-.45,seed,-.1)
    trunk(b,(-.41,.795,.160,.38,.185),(-.12,.780,.150,.38,.175),(.17,.780,.170,.40,.205),fur)
    b.part('Neck',lambda p:along(p,[((0,.33,.83),.128,.150),((0,.46,.89),.130,.145),((0,.60,.96),.118,.125),((0,.68,1.00),.088,.095)],8,coat('Puma',lambda m,n:n.z<-.35 and n.y>-.3,3,-.1)))
    def head(p):
        lump(p,(0,.72,1.015),(.132,.135,.115),coat('Puma',lambda m,n:n.z<-.3,4),2,.02,4)
        snout(p,[(.79,.990,.078,.066),(.865,.975,.064,.056),(.900,.968,.040,.038)],lambda m,n:'PumaPale' if n.z<.45 else 'PumaMid')
        lump(p,(0,.905,.992),(.026,.016,.017),only('EarPink'),1,0)
        if not DET:
            for k in(-1,1): lump(p,(k*.044,.868,.958),(.040,.040,.034),only('PumaPale'),1,.02,5); p.tube([(k*.030,.880,1.020),(k*.066,.862,.985)],[.013,.010],'PumaTip',4) # Dark lines by the nose
    b.part('Head',head); b.ear(.088,.056,(.40,-.08,1),'PumaTip','PumaPale',None,.24)
    b.part('Tail',lambda p:along(p,[((0,-.71,.86),.044,.044),((0,-.92,.72),.042,.044),((0,-1.12,.56),.041,.043),((0,-1.30,.485),.043,.045),((0,-1.46,.520),.044,.046),((0,-1.55,.580),.018,.018)],6,lambda m,n:'PumaTip' if m.y<-1.38 else coat('Puma',None,6)(m,n))) # Long and heavy
    paw_legs(b,*k,coat('Puma',None,5),only('PumaLight')); return b
def bobcat():
    k=(1.20,1.15,1.20,1.25); side,toe,paw=paw_joints(*k,(.068,.385,.800))
    b=Beast('Bobcat',{'Rump':(0,-.09,.56),'Chest':(0,-.04,.55),'Neck':(0,.19,.58),'Head':(0,.35,.68),'Tail':(0,-.36,.61)},side,toe,paw,(.074,.490,.748),.041,'BobcatLight')
    def fur(seed,spots=.30,pale=-.45): # Spots, which are dark faces here and there
        c=coat('Bobcat',lambda m,n:n.z<pale,seed,-.25)
        return lambda m,n:'BobcatDark' if n.z>-.4 and noise.noise(V((abs(m.x)*15,m.y*15,m.z*15+seed)))>spots else c(m,n) if c(m,n)!='BobcatDark' else 'BobcatMid'
    trunk(b,(-.20,.565,.115,.205,.132),(-.06,.550,.108,.20,.124),(.10,.545,.118,.215,.140),fur)
    b.part('Neck',lambda p:along(p,[((0,.17,.575),.085,.100),((0,.25,.620),.098,.108),((0,.34,.680),.088,.095),((0,.39,.705),.064,.070)],8,fur(3)))
    def head(p):
        lump(p,(0,.42,.728),(.110,.105,.093),lambda m,n:'BobcatPale' if n.z<-.3 else 'BobcatLight' if noise.noise(m*14)<.25 else 'BobcatMid',2,.02,4)
        snout(p,[(.478,.708,.060,.050),(.528,.698,.048,.041),(.552,.693,.030,.028)],lambda m,n:'BobcatPale' if n.z<.5 else 'BobcatMid'); lump(p,(0,.556,.710),(.019,.012,.013),only('EarPink'),1,0)
        for k in(-1,1):
            along(p,[((k*.100,.395,.735),.030,.045),((k*.118,.385,.670),.032,.046),((k*.112,.385,.595),.006,.010)],5,lambda m,n:'BobcatPale' if m.z<.70 else 'BobcatDark') # The ruff
            p.tube([(k*.112,.366,.905),(k*.122,.360,.962)],[.010,.002],'BobcatDark',3) # Tufts on its ears
    b.part('Head',head); b.ear(.120,.050,(.36,-.12,1),'BobcatMid','BobcatPale','BobcatDark',pointed=True)
    b.part('Tail',lambda p:along(p,[((0,-.34,.615),.036,.038),((0,-.41,.625),.038,.040),((0,-.465,.605),.034,.034),((0,-.490,.590),.014,.014)],6,lambda m,n:'BobcatDark' if m.y<-.44 else 'BobcatLight'))
    paw_legs(b,*k,fur(5,.22,-2),only('BobcatLight')); return b

# ---- Coyote ----

def coyote():
    k=(1.35,1.50,1.42,1.25); side,toe,paw=paw_joints(*k,(.074,.515,1.020))
    b=Beast('Coyote',{'Rump':(0,-.10,.665),'Chest':(0,-.05,.665),'Neck':(0,.23,.70),'Head':(0,.50,.87),'Tail':(0,-.50,.70)},side,toe,paw,(.082,.648,.940),.046,'CoyoteMid')
    fur=lambda seed:coat('Coyote',lambda m,n:n.z<-.45,seed,.12)
    trunk(b,(-.27,.662,.125,.265,.150),(-.10,.660,.118,.265,.146),(.12,.650,.134,.290,.182),fur)
    b.part('Neck',lambda p:along(p,[((0,.21,.695),.106,.135),((0,.32,.760),.124,.146),((0,.43,.835),.108,.124),((0,.50,.880),.084,.092)],8,coat('Coyote',lambda m,n:n.z<-.10 and n.y>-.3,3,.15)))
    def head(p):
        lump(p,(0,.565,.928),(.116,.130,.100),lambda m,n:'CoyotePale' if n.z<-.35 else 'CoyoteMid' if n.z>.55 else 'CoyoteRust' if m.y<.57 else 'CoyoteLight',2,.02,4)
        snout(p,[(.615,.903,.076,.064),(.715,.878,.050,.047),(.800,.864,.036,.036),(.835,.859,.022,.022)],lambda m,n:'CoyotePale' if n.z<.1 else 'CoyoteRust'); lump(p,(0,.838,.880),(.024,.019,.019),only('NoseBlack'),1,0)
    b.part('Head',head); b.ear(.170,.062,(.28,-.10,1),'CoyoteRust','CoyotePale','CoyoteDark',pointed=True)
    b.part('Tail',lambda p:along(p,[((0,-.48,.710),.036,.036),((0,-.58,.620),.060,.062),((0,-.66,.480),.068,.068),((0,-.71,.350),.046,.046),((0,-.73,.270),.008,.008)],7,lambda m,n:'CoyoteDark' if m.z<.36 else coat('Coyote',None,6)(m,n)))
    paw_legs(b,*k,coat('Coyote',None,5,-.1),only('CoyoteLight')); return b

# ---- Skunk ----

def skunk():
    k=(.85,.80,.52,.80); side,toe,paw=paw_joints(*k,(.042,.268,.330))
    b=Beast('Skunk',{'Rump':(0,-.07,.270),'Chest':(0,-.03,.262),'Neck':(0,.14,.268),'Head':(0,.24,.288),'Tail':(0,-.28,.300)},side,toe,paw,(.042,.337,.312),.025,'SkunkDark')
    stripe=lambda seed:lambda m,n:'SkunkWhite' if n.z>.30 and .022<abs(m.x)<.085 else 'SkunkBlack' if n.z>0 else 'SkunkDark'
    trunk(b,(-.15,.275,.112,.165,.118),(-.04,.265,.102,.150,.108),(.06,.256,.094,.160,.098),stripe)
    b.part('Neck',lambda p:along(p,[((0,.12,.264),.074,.080),((0,.19,.278),.071,.074),((0,.26,.290),.054,.056)],8,lambda m,n:'SkunkWhite' if n.z>.45 else 'SkunkBlack'))
    def head(p):
        lump(p,(0,.285,.298),(.062,.070,.054),lambda m,n:'SkunkWhite' if n.z>.6 and m.y<.29 else 'SkunkBlack',2,.02,4)
        snout(p,[(.320,.290,.042,.036),(.372,.280,.025,.024),(.398,.276,.014,.015)],only('SkunkBlack')); lump(p,(0,.402,.281),(.012,.010,.010),only('NoseBlack'),1,0)
        p.tube([(0,.350,.323),(0,.385,.301)],[.009,.005],'SkunkWhite',4) # The line down its nose
    b.part('Head',head); b.ear(.036,.024,(.55,-.05,1),'SkunkBlack','SkunkDark',None,.2)
    b.part('Tail',lambda p:along(p,[((0,-.265,.295),.036,.036),((0,-.335,.380),.066,.060),((0,-.390,.500),.096,.082),((0,-.455,.600),.100,.084),((0,-.545,.625),.066,.060),((0,-.610,.590),.010,.010)],8,lambda m,n:'SkunkWhite' if abs(n.x)>.55 or m.y<-.52 else 'SkunkBlack')) # A plume, held high
    paw_legs(b,*k,only('SkunkBlack'),only('SkunkDark')); return b

# ---- Porcupine ----

def quills(p,c,r,n,long,seed,top=-.15):
    """All over a ball, pointing out and back"""
    if DET: n//=4; long*=1.05
    for i in range(n):
        z=1-(i+.5)/n*(1-top); a=i*2.39996+seed; q=math.sqrt(max(1-z*z,0)); d=V((q*math.cos(a),q*math.sin(a),z))
        if d.y>.72: continue
        o=V(c)+V((d.x*r[0],d.y*r[1],d.z*r[2]))*.93; w=(V((d.x,d.y,d.z*.8))+V((0,-.95,.10))).normalized(); l=long*(.8+.4*((i*7+seed)%5)/4)
        s=w.cross(V((0,0,1))); s=(s if s.length>.1 else V((1,0,0))).normalized(); u=w.cross(s); t=.0075*(1 if not DET else 2.6); tip=o+w*l; mid=o+w*l*.62
        P=[o+s*t,o-s*t*.5+u*t*.87,o-s*t*.5-u*t*.87]; Q=[mid+(x-o)*.75 for x in P]
        for j in range(3):
            h=(j+1)%3
            if DET: p.face([P[h],P[j],tip],'Quill' if i%3 else 'QuillDark')
            else: p.face([P[h],P[j],Q[j],Q[h]],'QuillDark' if i%4 else 'Quill'); p.face([Q[h],Q[j],tip],'Quill')
def porcupine():
    k=(1.15,.95,.58,1.10); side,toe,paw=paw_joints(*k,(.055,.305,.350))
    b=Beast('Porcupine',{'Rump':(0,-.10,.330),'Chest':(0,-.04,.310),'Neck':(0,.17,.300),'Head':(0,.27,.300),'Tail':(0,-.35,.275)},side,toe,paw,(.054,.388,.320),.025,'PorcupineMid')
    fur=lambda seed:coat('Porcupine',None,seed)
    b.part('Rump',lambda p:(lump(p,(0,-.17,.325),(.160,.210,.165),fur(1),2,.05,1),quills(p,(0,-.17,.325),(.160,.210,.165),84,.135,1)))
    b.part('Chest',lambda p:(lump(p,(0,.07,.300),(.138,.200,.142),fur(2),2,.05,2),lump(p,(0,-.05,.318),(.150,.190,.155),fur(12),1 if DET else 2,.05,12),quills(p,(0,.03,.312),(.148,.215,.152),76,.120,2)))
    b.part('Neck',lambda p:(along(p,[((0,.14,.300),.112,.118),((0,.22,.302),.098,.100),((0,.30,.302),.070,.070)],8,fur(3)),quills(p,(0,.20,.302),(.104,.105,.108),30,.085,3,.1)))
    def head(p):
        lump(p,(0,.330,.302),(.073,.080,.067),fur(4),2,.03,4)
        snout(p,[(.370,.290,.052,.047),(.415,.280,.041,.038),(.435,.276,.026,.025)],lambda m,n:'PorcupineLight' if m.y>.40 else 'PorcupineMid'); lump(p,(0,.438,.290),(.020,.012,.013),only('NoseBlack'),1,0)
        quills(p,(0,.315,.310),(.070,.070,.064),18,.065,5,.45)
    b.part('Head',head); b.ear(.030,.024,(.7,-.05,1),'PorcupineDark','PorcupineMid',None,.2)
    b.part('Tail',lambda p:(along(p,[((0,-.33,.280),.072,.064),((0,-.44,.240),.064,.052),((0,-.54,.205),.036,.030)],7,fur(6)),quills(p,(0,-.43,.245),(.070,.110,.052),34,.085,7,.0)))
    paw_legs(b,*k,fur(5),only('PorcupineDark')); return b

# ---- Elk ----

def elk():
    k=1.36; at=lambda x,y,z:(x*k,y*k,z*k)
    b=Beast('Elk',{'Rump':(0,-.22,1.46),'Chest':(0,-.11,1.47),'Neck':(0,.46,1.50),'Head':(0,.98,2.12),'Tail':(0,-1.03,1.62)},
     {'Ear':(.118,.96,2.30),'Thigh':at(.125,-.48,1.00),'Shin':at(.145,-.30,.70),'Foot':at(.135,-.64,.45),'Arm':at(.120,.32,.94),'Fore':at(.130,.20,.70),'Hand':at(.125,.26,.38)},
     at(.135,-.55,0),at(.125,.28,0),(.140,1.185,2.225),.064,'ElkDark')
    fur=lambda seed:coat('Elk',lambda m,n:m.y<-.93 and abs(m.x)<.23,seed,-.25)
    calm=lambda seed:lambda m,n:'ElkDark' if n.z<-.45 else fur(seed)(m,n) if fur(seed)(m,n)!='ElkDark' else 'ElkMid' # Dark below, pale behind
    trunk(b,(-.58,1.46,.295,.50,.340),(-.20,1.44,.280,.50,.322),(.22,1.45,.298,.57,.385),calm)
    b.part('Tail',lambda p:along(p,[((0,-1.01,1.63),.050,.050),((0,-1.10,1.54),.056,.046),((0,-1.12,1.42),.022,.020)],5,only('ElkPale')))
    def neck(p):
        along(p,[((0,.42,1.46),.185,.240),((0,.62,1.66),.172,.225),((0,.82,1.90),.134,.170),((0,.97,2.09),.108,.128),((0,1.01,2.18),.078,.088)],8,lambda m,n:'ElkMid' if n.z>.55 and m.z<1.75 else 'ElkDark')
        if not DET:
            for i in range(4): y,z=.66+.10*i,1.42+.155*i; along(p,[((0,y,z+.10),.085,.085),((0,y+.02,z-.05),.060,.060),((0,y+.02,z-.19),.006,.006)],5,only('ElkDark')) # A shaggy mane
    b.part('Neck',neck)
    def head(p):
        lump(p,(0,1.09,2.215),(.142,.190,.142),lambda m,n:'ElkDark' if n.z<.6 else 'ElkMid',2,.03,4)
        snout(p,[(1.15,2.190,.110,.104),(1.31,2.132,.084,.080),(1.46,2.084,.070,.066),(1.525,2.064,.044,.044)],lambda m,n:'ElkLight' if n.z<-.5 or m.y>1.44 else 'ElkDark'); lump(p,(0,1.528,2.100),(.044,.032,.030),only('NoseBlack'),1,0)
        for k in(-1,1): # Long beams that sweep back, with their points ahead
            q=lambda x,y,z:V((k*(.07+(x-.07)*.88),1.0+(y-1.0)*.88,2.33+(z-2.33)*.88)); A=[q(.07,1.0,2.33),q(.22,.88,2.50),q(.42,.68,2.72),q(.53,.44,2.98),q(.50,.24,3.20),q(.42,.12,3.38)]
            p.tube(A,[.036,.033,.030,.026,.021,.005],'Antler',4 if DET else 6)
            for i,to in((0,q(.15,1.34,2.50)),(1,q(.28,1.22,2.74)),(2,q(.50,1.00,3.02)),(3,q(.64,.72,3.30)),(4,q(.60,.40,3.50))): p.tube([A[i],A[i].lerp(to,.55)+V((0,0,-.035)),to],[.026,.020,.004],'Antler',3 if DET else 5)
    b.part('Head',head); b.ear(.255,.066,(1,-.10,.45),'ElkMid','ElkPale')
    legs=lambda R:[(at(*c),w*k,h*k) for c,w,h in R]; dark=only('ElkDark')
    b.both('Thigh',lambda p:lump(p,at(.120,-.45,.92),(.102*k,.190*k,.225*k),calm(5),2,.04,5))
    b.both('Shin',lambda p:along(p,legs([((.138,-.35,.745),.044,.056),((.143,-.42,.62),.052,.070),((.137,-.55,.51),.036,.046),((.135,-.645,.44),.034,.042)]),6,dark))
    def foot(p): along(p,legs([((.135,-.655,.475),.034,.045),((.135,-.62,.32),.026,.030),((.135,-.575,.14),.025,.028),((.135,-.56,.09),.032,.034)]),6,dark); hoof(p,.135*k,-.555*k,.050)
    b.both('Foot',foot)
    b.both('Arm',lambda p:lump(p,at(.122,.27,.82),(.080*k,.125*k,.185*k),calm(8),2,.04,8))
    b.both('Fore',lambda p:along(p,legs([((.130,.20,.74),.048,.062),((.128,.225,.56),.036,.044),((.125,.26,.38),.032,.036)]),6,dark))
    def hand(p): along(p,legs([((.125,.262,.41),.035,.038),((.125,.26,.25),.025,.027),((.125,.26,.09),.031,.032)]),6,dark); hoof(p,.125*k,.265*k,.050)
    b.both('Hand',hand); return b

for make in(deer,wolf,bear,bison,moose,caribou,fox,puma,bobcat,coyote,skunk,porcupine,elk): b=make(); b.empties(); BEASTS.append(b)
finish('quadrupeds')

# ---- Pictures ----

exec(mine[mine.index('\n# ---- Pictures ----'):mine.index("\nif __name__=='__main__':")])
setup(); ground()
for b in BEASTS: b.eyes()
def show(which,x=0):
    for i,b in enumerate(BEASTS):
        on=b.name in which; k=V((which.index(b.name)*x if on else 0,0,0))
        for o in b.o.values(): o.hide_render=not on
        for o in EYES:
            if o['of']==b.name: o.hide_render=not on
for b in BEASTS:
    show([b.name]); size=max(b.j['Head'][2],.42)*1.12
    for n,a in(('front',28),('side',90)):
        a=math.radians(a); shot('%s_%s.png'%(b.name.lower(),n),(0,.0,.52*size+.05),(3.9*size*math.sin(a),3.9*size*math.cos(a),.95*size),50,800,700)
