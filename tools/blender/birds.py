"""Models the birds from parts that move, with the helpers of quadrupeds.py. See tools/README.md.

Forward is +Y, which the export turns into the game's -Z. Metres. Each part has its origin at the joint it turns about.
They are modelled with wings and neck stretched out and legs straight down. The game folds, bends and flaps them, with
the rules in src/environment/Bird.cpp.

    blender -b --factory-startup --python tools/blender/birds.py                pictures, in build/blender
    blender -b --factory-startup --python tools/blender/birds.py -- export      only art/props/birds.blend and bin/models
"""
import os, sys
quads=open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'quadrupeds.py')).read()
exec(quads[:quads.index('\n# ---- Deer ----')])
for n,c in {'CraneDark':(.105,.125,.145),'CraneMid':(.235,.275,.305),'CraneLight':(.400,.440,.460),'CranePale':(.700,.720,.710),'CraneRust':(.330,.190,.105),
 'CraneTip':(.045,.050,.058),'CraneLeg':(.050,.048,.045),'CraneCrown':(.480,.040,.025),'CraneBill':(.115,.110,.095),
 'EagleDark':(.030,.017,.011),'EagleMid':(.068,.037,.021),'EagleLight':(.135,.077,.041),'EaglePale':(.800,.780,.720),'EagleShade':(.560,.545,.510),
 'EagleYellow':(.780,.420,.030),'EagleClaw':(.020,.018,.017)}.items(): mat(n,c,.85)
for n,c in {'CraneIris':(.557,.463,.094),'EagleIris':(.537,.498,.294)}.items(): mat(n,tuple(x**2.2 for x in c),.25)

def feather(p,root,way,length,width,top,under,tip=None,droop=.0,lift=0):
    """A flat blade with two sides. Way is in degrees from straight out to the side, towards the back."""
    a=math.radians(way); d=V((math.cos(a),-math.sin(a),0)); s=V((math.sin(a),math.cos(a),0)); root=V(root)+V((0,0,lift))
    rows=[(0,.45),(.45,1),(.86,.86),(1,.22)] if not DET else [(0,.55),(.80,1),(1,.35)]
    R=[(root+d*length*t+V((0,0,-droop*t*t)),width*.5*w) for t,w in rows]; up=V((0,0,.0035))
    for i,((a,u),(b,w)) in enumerate(zip(R,R[1:])):
        last=i==len(R)-2; m=tip if tip and i>=len(R)-(3 if not DET else 2) else top; n=tip if tip and last else under
        p.face([a+s*u+up,a-s*u+up,b-s*w+up,b+s*w+up],m); p.face([b+s*w-up,b-s*w-up,a-s*u-up,a+s*u-up],n)
def spar(p,pts,rad,m): p.tube(pts,rad,m,4 if DET else 6)

class Bird(Beast):
    def wings(s,out,chord,far,tones,under,tip,slots,arm):
        """From the shoulder: an arm with feathers behind it, and three fans that open at the wrist"""
        x,y,z=s.s['Wing']; dark,mid,light=tones
        def inner(p):
            n=6 if not DET else 3
            for i in range(n): k=(i+.5)/n; feather(p,(x+out*(k*1.02-.02),y-chord*.12,z-.006+.003*(i%2)),90-6*k,chord*(.90-.05*k),out/n*1.35,dark if i%2 else mid,under,None,.05) # No dark tips, which would stand up along its back when it folds them
            n=5 if not DET else 2
            for i in range(n): k=(i+.5)/n; feather(p,(x+out*k,y-.01,z+.004+.003*(i%2)),90-5*k,chord*.56,out/n*1.45,mid if i%2 else light,under,None,.012,.010)
            if not DET:
                for i in range(5): k=(i+.5)/5; feather(p,(x+out*k,y+.02,z+.014+.003*(i%2)),90,chord*.30,out/5*1.5,light if i%2 else arm,under,None,.004,.014)
            spar(p,[(x-.03,y,z),(x+out*.35,y+.022,z+.008),(x+out*.75,y+.036,z+.006),(x+out,y+.030,z)],[.050,.040,.028,.022],arm)
        s.both('Wing',inner)
        W=(x+out,y+.030,z)
        for name,ways,long in(('FanA',(80,66,54),(.62,.68,.76)),('FanB',(43,33,24),(.86,.94,1.0)),('FanC',(15,7,0),(1.0,.96,.86))):
            def fan(p,ways=ways,long=long,name=name):
                for i,(w,l) in enumerate(zip(ways,long)):
                    if DET and i==1: continue
                    feather(p,(W[0],W[1]-.02,W[2]-.003*i),w,far*l,far*(slots if not DET else slots*1.45),dark if i%2 else mid,under,tip,-.035 if name=='FanC' else .0)
                    if not DET: feather(p,(W[0],W[1]-.01,W[2]),w,far*l*.42,far*slots*1.25,light if i%2 else mid,under,None,0,.009)
                if name=='FanC': spar(p,[W,(W[0]+far*.22,W[1]+.006,W[2]+.004),(W[0]+far*.42,W[1],W[2]+.004)],[.024,.017,.006],arm)
            at=W; s.s[name]=at; s.both(name,fan)

# ---- Crane: a sandhill crane ----

def crane():
    b=Bird('Crane',{'Body':(0,-.03,.87),'NeckLow':(0,.27,.93),'NeckTop':(0,.53,.93),'Head':(0,.79,.93),'Tail':(0,-.32,.91)},
     {'Wing':(.105,.15,.955),'Shin':(.075,-.03,.70),'Shank':(.075,-.03,.39),'Toes':(.075,-.03,.035)},
     (.075,-.03,0),None,(.054,.880,.962),.042,'CraneLight')
    rusty=lambda m:noise.noise(V((abs(m.x),m.y,m.z))*5+V((2,9,4)))>.22
    grey=coat('Crane',lambda m,n:False,2,-.05); plumage=lambda m,n:'CraneRust' if rusty(m) and n.z>-.1 else grey(m,n)
    def body(p):
        along(p,[((0,-.36,.905),.050,.050),((0,-.24,.885),.115,.110),((0,-.06,.860),.158,.160),((0,.12,.870),.155,.165),((0,.25,.910),.108,.118),((0,.33,.930),.070,.074)],9,plumage)
    b.part('Body',body)
    def tail(p): # Long feathers that hang down over the short tail
        for k,w,l,h in((0,90,.23,0),(1,76,.21,-.004),(-1,104,.21,-.004)): feather(p,(k*.03,-.30,.92+h),w,l,.085,'CraneMid','CraneDark','CraneDark',.04)
        for i,(k,w,l) in enumerate(((0,90,.25),(.045,80,.24),(-.045,100,.24),(.080,70,.20),(-.080,110,.20))):
            if DET and i>2: continue
            feather(p,(k,-.24,.965-.25*abs(k)),w,l,.090,'CraneLight' if i%2 else 'CraneMid','CraneDark','CraneDark',.14)
    b.part('Tail',tail)
    neck=coat('Crane',None,3,-.30)
    b.part('NeckLow',lambda p:along(p,[((0,.215,.93),.086,.088),((0,.30,.93),.080,.084),((0,.42,.93),.058,.060),((0,.53,.93),.049,.050),((0,.560,.93),.030,.032)],7,neck))
    b.part('NeckTop',lambda p:along(p,[((0,.500,.93),.030,.032),((0,.53,.93),.049,.050),((0,.66,.93),.043,.045),((0,.79,.93),.044,.047),((0,.825,.93),.030,.034)],7,neck))
    def head(p):
        def face(m,n):
            if m.z>.955 and m.y>.845 and n.z>-.2: return 'CraneCrown'
            return 'CranePale' if m.z<.958 and m.y<.900 and abs(n.x)>.25 else 'CraneLight'
        lump(p,(0,.855,.948),(.066,.098,.068),face,2,.02,4)
        along(p,[((0,.915,.945),.040,.040),((0,.965,.938),.026,.028),((0,1.05,.928),.017,.018),((0,1.125,.916),.004,.005)],6,only('CraneBill'))
    b.part('Head',head)
    b.wings(.47,.36,.62,('CraneMid','CraneLight','CraneLight'),'CranePale','CraneTip',.135,'CraneLight')
    b.both('Shin',lambda p:(lump(p,(.075,-.03,.67),(.060,.078,.105),coat('Crane',None,5,-.1),1 if DET else 2,.04,5),spar(p,[(.075,-.03,.62),(.075,-.03,.50),(.075,-.03,.39)],[.034,.019,.021],'CraneLeg')))
    b.both('Shank',lambda p:spar(p,[(.075,-.03,.405),(.075,-.03,.36),(.075,-.03,.20),(.075,-.03,.030)],[.018,.017,.013,.018],'CraneLeg'))
    def toes(p):
        for a,l in((0,.150),(38,.125),(-38,.125),(180,.050)):
            a=math.radians(a); d=V((math.sin(a),math.cos(a),0)); o=V((.075,-.03,0)); p.tube([o+V((0,0,.035)),o+d*l*.5+V((0,0,.022)),o+d*l+V((0,0,.006))],[.015,.011,.004],'CraneLeg',3 if DET else 4)
    b.both('Toes',toes); return b

# ---- Eagle: a bald eagle, as they are all around Newfoundland ----

def eagle():
    b=Bird('Eagle',{'Body':(0,0,.43),'NeckLow':(0,.19,.47),'NeckTop':(0,.28,.47),'Head':(0,.37,.47),'Tail':(0,-.25,.445)},
     {'Wing':(.120,.13,.490),'Shin':(.088,-.06,.315),'Shank':(.088,-.06,.155),'Toes':(.088,-.06,.040)},
     (.088,-.06,0),None,(.084,.500,.520),.046,'EaglePale')
    brown=coat('Eagle',lambda m,n:False,2)
    def body(p): along(p,[((0,-.31,.445),.055,.050),((0,-.20,.435),.125,.115),((0,-.04,.425),.172,.165),((0,.11,.440),.168,.168),((0,.22,.465),.118,.125),((0,.28,.470),.080,.085)],9,brown)
    b.part('Body',body)
    def tail(p):
        for i,k in enumerate((0,1,-1,2,-2)):
            if DET and abs(k)==1: continue
            feather(p,(k*.022,-.24,.450-.004*abs(k)),90-k*11,.31-.012*abs(k),.088 if not DET else .13,'EagleShade' if i%2 else 'EaglePale','EagleShade',None,0)
        for k in(0,1,-1): feather(p,(k*.03,-.17,.475),90-k*14,.19,.10,'EagleMid','EagleDark',None,.02)
    b.part('Tail',tail)
    ruff=lambda edge:lambda m,n:'EaglePale' if m.y>edge+.035*noise.noise(V((abs(m.x)*22,3,m.z*22))) else brown(m,n)
    b.part('NeckLow',lambda p:along(p,[((0,.140,.468),.110,.118),((0,.20,.470),.116,.122),((0,.28,.472),.104,.110),((0,.320,.473),.070,.074)],8,ruff(.215)))
    b.part('NeckTop',lambda p:along(p,[((0,.235,.472),.080,.084),((0,.28,.472),.105,.110),((0,.37,.480),.100,.104),((0,.420,.484),.070,.074)],8,lambda m,n:'EaglePale' if n.z>-.4 else 'EagleShade'))
    def head(p):
        lump(p,(0,.450,.498),(.108,.135,.104),lambda m,n:'EagleShade' if n.z<-.35 else 'EaglePale',2,.03,4)
        along(p,[((0,.545,.500),.056,.056),((0,.605,.500),.043,.050),((0,.655,.482),.031,.040),((0,.680,.448),.018,.024),((0,.676,.418),.004,.005)],6,only('EagleYellow')) # Hooked
        if not DET:
            for k in(-1,1): p.tube([(k*.060,.590,.545),(k*.092,.520,.572),(k*.098,.430,.565)],[.012,.020,.010],'EaglePale',4) # A stern brow
    b.part('Head',head)
    b.wings(.42,.37,.60,('EagleDark','EagleMid','EagleLight'),'EagleMid','EagleDark',.115,'EagleMid')
    b.both('Shin',lambda p:along(p,[((.088,-.055,.375),.062,.082),((.088,-.055,.300),.068,.086),((.088,-.058,.215),.052,.058),((.088,-.060,.140),.034,.036)][::1],6,brown))
    b.both('Shank',lambda p:spar(p,[(.088,-.06,.17),(.088,-.06,.10),(.088,-.06,.035)],[.026,.022,.027],'EagleYellow'))
    def toes(p):
        for a,l in((0,.115),(42,.100),(-42,.100),(180,.070)):
            a=math.radians(a); d=V((math.sin(a),math.cos(a),0)); o=V((.088,-.06,0)); k=3 if DET else 5
            p.tube([o+V((0,0,.040)),o+d*l*.55+V((0,0,.034)),o+d*l+V((0,0,.022))],[.024,.019,.015],'EagleYellow',k)
            if not DET: p.tube([o+d*l*.96+V((0,0,.026)),o+d*(l+.026)+V((0,0,.026)),o+d*(l+.040)+V((0,0,.003))],[.012,.010,.002],'EagleClaw',4)
    b.both('Toes',toes); return b

for make in(crane,eagle): b=make(); b.empties(); BEASTS.append(b)
finish('birds')

# ---- Pictures ----

exec(mine[mine.index('\n# ---- Pictures ----'):mine.index("\nif __name__=='__main__':")])
setup(); ground()
for b in BEASTS: b.eyes()
for b in BEASTS:
    for o in[q for a in BEASTS for q in a.o.values()]+EYES: o.hide_render=o not in b.o.values() and o.get('of')!=b.name
    z=b.j['Body'][2]
    for n,eye in(('front',(1.5,3.0,z+.9)),('above',(.9,-1.7,z+2.7)),('side',(3.0,.3,z+.1))): shot('%s_%s.png'%(b.name.lower(),n),(0,.1,z-.05),eye,34,900,600)
