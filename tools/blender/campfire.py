"""Models the campfire, with the helpers of trees.py. See tools/README.md. The game adds the flames."""
import os, sys
src=open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'trees.py')).read()
exec(src[:src.index('\nTREES={}')])
# The rocks are as in rocks.py: materials with the same name are shared
for n,c in {'RockDark':(.085,.082,.080),'RockMid':(.165,.160,.150),'RockLight':(.290,.280,.258),'LogBark':(.120,.066,.036),'LogBarkDark':(.070,.038,.022),'LogEnd':(.420,.250,.110),'LogChar':(.022,.019,.018),'Ash':(.200,.190,.180),'AshDark':(.055,.048,.045)}.items(): mat(n,c,.95)
rng=random.Random(11); c=bpy.data.collections.new('Campfire'); sc.collection.children.link(c)
STONES,RING=10,.52 # Metres from the middle to the middle of a stone

stones=Part('CampfireStones')
for i in range(STONES):
    a=math.tau*(i+rng.uniform(-.12,.12))/STONES; size=rng.uniform(.85,1.15); half=V((.15,.115,.12))*size; o=V([rng.uniform(-50,50) for _ in range(3)])
    turn=Quaternion((0,0,1),a+math.pi/2+rng.uniform(-.25,.25)); at=V((math.cos(a),math.sin(a),0))*RING+V((0,0,half.z*.55)); v,f=ICO[1]
    p=[]
    for x in v:
        x=V([math.copysign(abs(q)**.75,q) for q in x]); k=1+.30*noise.noise(x*1.3+o); p.append(at+turn@V((x.x*half.x,x.y*half.y,x.z*half.z))*k)
    for g in f:
        t=[p[k] for k in g]; n=(t[1]-t[0]).cross(t[2]-t[0]).normalized(); m=(t[0]+t[1]+t[2])/3; k=.7*n.z+.5*noise.noise(m*4+o)
        inwards=n.dot(V((-math.cos(a),-math.sin(a),0))) # Soot
        stones.face(t,'RockDark' if k<-.05 or inwards>.6 else 'RockLight' if k>.55 else 'RockMid')

ash=Part('CampfireAsh'); K=14
rim=[V((math.cos(math.tau*i/K),math.sin(math.tau*i/K),0))*(RING-.02)+V((0,0,-.03)) for i in range(K)]; mound=[q*.55+V((0,0,.07+rng.uniform(0,.03))) for q in rim]
for i in range(K):
    j=(i+1)%K; ash.face([rim[i],rim[j],mound[j],mound[i]],'AshDark' if i%3 else 'Ash'); ash.face([mound[i],mound[j],V((0,0,.11))],'Ash' if i%2 else 'AshDark')

logs=Part('CampfireLogs')
def log(a,b,r,charred):
    """From its foot to its top, burnt from some share of the way on"""
    a,b=V(a),V(b); steps=[0,.03,.36,charred,.97,1]; pts=[a.lerp(b,s)+V([rng.uniform(-.008,.008) for _ in range(3)]) for s in steps]; tone=[rng.random() for _ in range(7)]
    logs.tube(pts,[r*.86,r*1.02,r,r*.94,r*.80,r*.6],'LogChar',7,True,.05,lambda i,k:'LogChar' if i>=3 else 'LogBark' if tone[k]>.4 else 'LogBarkDark')
    d=(b-a).normalized(); x=d.orthogonal().normalized(); y=d.cross(x); logs.face([a-d*.004+(x*math.cos(-math.tau*k/7)+y*math.sin(-math.tau*k/7))*r*.86 for k in range(7)],'LogEnd')
for i in range(5):
    a=math.tau*i/5+.3+rng.uniform(-.12,.12); lean=rng.uniform(.03,.07); log((math.cos(a)*.40,math.sin(a)*.40,.035),(-math.cos(a)*lean,-math.sin(a)*lean,.47+rng.uniform(-.04,.06)),rng.uniform(.042,.056),rng.uniform(.50,.62))
log((.30,-.27,.09),(-.20,.24,.13),.05,.42); log((-.33,-.16,.09),(.27,.12,.17),.046,.40)

shown=[stones.done(c),ash.done(c),logs.done(c)]
b=bmesh.new(); bmesh.ops.create_cone(b,cap_ends=True,segments=12,radius1=RING+.12,radius2=RING+.12,depth=.8,matrix=Matrix.Translation((0,0,.3))); me=bpy.data.meshes.new('col_campfire'); b.to_mesh(me); b.free()
h=bpy.data.objects.new('col_campfire',me); c.objects.link(h); h.display_type='WIRE'; h.hide_render=True; h.hide_set(True)
print('STAT Campfire triangles',sum(len(o.data.polygons) for o in shown),'reaches %.2f'%max(V((v.co.x,v.co.y)).length for o in shown for v in o.data.vertices),'height %.2f'%max(v.co.z for o in shown for v in o.data.vertices))

bpy.context.view_layer.active_layer_collection=bpy.context.view_layer.layer_collection.children['Campfire']; bpy.ops.collection.exporter_add(name='IO_FH_gltf2'); e=c.exporters[-1].export_properties
e.filepath='//../../bin/models/campfire.glb'; e.export_format='GLB'; e.export_yup=True; e.export_apply=True; e.export_draco_mesh_compression_enable=False; e.export_animations=False
if 'export' in sys.argv:
    bpy.ops.wm.save_as_mainfile(filepath=ROOT+'art/props/campfire.blend'); bpy.ops.collection.export_all()
S=ROOT+'build/blender/'; a=src.index("mat('Ground'"); exec(src[a:src.index("\nfor n,(c,obs,k) in TREES",a)])
shot('campfire.png',(0,0,.2),(1.5,-2.1,1.3),50,900,640)
