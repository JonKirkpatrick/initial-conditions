"""Models the boulders, with the helpers of trees.py. See tools/README.md."""
import os, sys
src=open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'trees.py')).read()
exec(src[:src.index('\nTREES={}')])
for n,c in {'RockDark':(.085,.082,.080),'RockMid':(.165,.160,.150),'RockLight':(.290,.280,.258),'RockRust':(.185,.120,.085),'RockMoss':(.060,.110,.022),'Lichen':(.460,.470,.330),'LichenGold':(.520,.290,.030)}.items(): mat(n,c,.95)
def hull(points,cuts=()):
    b=bmesh.new(); [b.verts.new(p) for p in points]; r=bmesh.ops.convex_hull(b,input=b.verts[:]); bmesh.ops.delete(b,geom=list({g for g in r['geom_interior']+r['geom_unused'] if isinstance(g,bmesh.types.BMVert) and g.is_valid}),context='VERTS')
    for at,n in cuts:
        bmesh.ops.bisect_plane(b,geom=b.verts[:]+b.edges[:]+b.faces[:],plane_co=at,plane_no=n,clear_outer=True)
        ps=[v.co.copy() for v in b.verts]; b.free(); b=bmesh.new(); [b.verts.new(p) for p in ps]; r=bmesh.ops.convex_hull(b,input=b.verts[:]); bmesh.ops.delete(b,geom=list({g for g in r['geom_interior']+r['geom_unused'] if isinstance(g,bmesh.types.BMVert) and g.is_valid}),context='VERTS')
    bmesh.ops.remove_doubles(b,verts=b.verts[:],dist=.03)
    ps=[v.co.copy() for v in b.verts]; b.free(); b=bmesh.new(); [b.verts.new(p) for p in ps]; r=bmesh.ops.convex_hull(b,input=b.verts[:]); bmesh.ops.delete(b,geom=list({g for g in r['geom_interior']+r['geom_unused'] if isinstance(g,bmesh.types.BMVert) and g.is_valid}),context='VERTS')
    bmesh.ops.recalc_face_normals(b,faces=b.faces[:]); bmesh.ops.triangulate(b,faces=b.faces[:]); b.faces.ensure_lookup_table(); return b
def blob(rng,n,half,at,square=.75,rough=.10):
    """Points around a boulder: rounder or squarer, and never quite even"""
    out=[]; o=V((rng.uniform(0,50),rng.uniform(0,50),rng.uniform(0,50)))
    for i in range(n):
        z=1-2*(i+.5)/n; q=math.sqrt(1-z*z); a=i*2.39996; d=V((q*math.cos(a),q*math.sin(a),z)); p=V([math.copysign(abs(x)**square,x) for x in d]); p*=1+rough*2*noise.noise(d*1.4+o); out.append(V((p.x*half[0],p.y*half[1],p.z*half[2]))+V(at))
    return out
ROCKS={}
def rock(name,seed,*stones):
    """stones: half sizes, centre, squareness, roughness, cuts"""
    c=bpy.data.collections.new(name); sc.collection.children.link(c); shown=[]; tris=[]
    for lod,n in enumerate((46,22,13,8)):
        rng=random.Random(seed); part=Part(('','mid_','far_','tiny_')[lod]+name); spots=Part(name+'Lichen')
        for s,(half,at,square,rough,cuts) in enumerate(stones):
            noise.seed_set(seed+s); b=hull(blob(rng if lod==0 else random.Random(seed*7+s),n,half,at,square,rough),cuts[:len(cuts) if lod<3 else 1]); o=V((seed,s*9,3)); top=max(v.co.z for v in b.verts)
            big={}; [big.__setitem__(k,big.get(k,0)+f.calc_area()) for f in b.faces for k in[tuple(round(x*12) for x in f.normal)]]
            for f in b.faces:
                m=f.calc_center_median(); k=noise.noise(m*.9+o)+.55*f.normal.z+.12*f.normal.x
                col='RockLight' if k>.42 else 'RockMid' if k>-.05 else 'RockDark'
                wide=big[tuple(round(x*12) for x in f.normal)]>1.3
                if wide: col='RockLight' if f.normal.z>.5 else 'RockMid' if f.normal.x+.4*f.normal.y>0 else 'RockDark'
                if not wide and noise.noise(m*.7+o*2)>.30 and f.normal.z<.6: col='RockRust'
                if not wide and f.normal.z>.15 and m.z<.42*top and noise.noise(m*1.3+o*3)>-.12: col='RockMoss'
                part.face([v.co for v in f.verts],col)
            if lod==0:
                me=bpy.data.meshes.new('hull_%s%d'%(name.lower(),s)); b.to_mesh(me); h=bpy.data.objects.new(me.name,me); c.objects.link(h); h.display_type='WIRE'; h.hide_render=True; h.hide_set(True)
                fs=[f for f in b.faces if f.normal.z>-.1 and f.calc_center_median().z>.25 and f.calc_area()>.05]
                for _ in range(int(15*max(half))):
                    f=rng.choices(fs,[g.calc_area() for g in fs])[0]; p=[v.co for v in f.verts]; w=[rng.uniform(.25,1) for _ in p]; m=sum((q*x for q,x in zip(p,w)),V())/sum(w); inr=min(((m-p[i]).cross((p[(i+1)%3]-p[i]).normalized())).length for i in range(3)); r=min(rng.uniform(.07,.20),inr*.95)
                    if r<.035: continue
                    u=(p[1]-p[0]).normalized(); v=f.normal.cross(u); k=7; z=rng.random()*6; spots.face([m+f.normal*.006+(u*math.cos(z+math.tau*i/k)+v*math.sin(z+math.tau*i/k))*r*rng.uniform(.65,1) for i in range(k)],'LichenGold' if rng.random()<.3 else 'Lichen')
            b.free()
        o=part.done(c); tris.append(len(o.data.polygons)); shown.append([o])
        if lod==0: q=spots.done(c); tris[0]+=len(q.data.polygons); shown[0].append(q)
        else: spots.bm.free(); o.hide_render=True; o.hide_set(True)
    ROCKS[name]=(c,shown); v=[x.co for x in shown[0][0].data.vertices]; print('STAT',name,'height %.2f'%max(p.z for p in v),'width %.2f x %.2f'%(max(p.x for p in v)-min(p.x for p in v),max(p.y for p in v)-min(p.y for p in v)),'triangles',tris)
T=lambda z,x=0,y=0:(V((0,0,z)),V((x,y,1)).normalized())
CUT=lambda x,y,z,nx,ny,nz:(V((x,y,z)),V((nx,ny,nz)).normalized())
rock('ErraticRound',7,((1.35,1.15,1.15),(0,0,.52),.80,.13,(T(1.52,.10,.05),)))
rock('ErraticSlab',21,((1.75,1.25,.75),(0,0,.12),.62,.10,(T(.78,.04,-.06),CUT(1.45,0,0,1,.25,.15))))
rock('ErraticBlock',33,((1.65,1.35,1.75),(0,0,.95),.55,.09,(T(2.30,-.12,.10),CUT(1.25,0,0,1,-.2,.12),CUT(0,-1.05,0,.15,-1,.2),CUT(-1.2,.8,0,-1,.8,.25))))
rock('ErraticTall',45,((1.45,1.25,2.6),(0,0,1.35),.68,.14,(T(3.45,.20,.12),CUT(1.05,0,1.2,1,.1,.32),CUT(0,1.0,0,-.2,1,.1))))
rock('ErraticSplit',58,((1.05,1.35,1.55),(-.95,0,.72),.60,.10,(T(1.95,-.10,.05),CUT(-.12,0,0,1,.05,-.06))),((.95,1.25,1.25),(1.05,.15,.52),.60,.10,(T(1.42,.14,.0),CUT(.16,0,0,-1,.08,-.10))))
for n,(c,_) in ROCKS.items():
    bpy.context.view_layer.active_layer_collection=bpy.context.view_layer.layer_collection.children[n]; bpy.ops.collection.exporter_add(name='IO_FH_gltf2'); e=c.exporters[-1].export_properties
    e.filepath='//../../bin/models/'+{'R':'erratic_round','S':'erratic_slab','B':'erratic_block','T':'erratic_tall'}.get(n[7],'')+'.glb' if n!='ErraticSplit' else '//../../bin/models/erratic_split.glb'; e.export_format='GLB'; e.export_yup=True; e.export_apply=True; e.export_draco_mesh_compression_enable=False; e.export_animations=False
if 'export' in sys.argv:
    bpy.ops.wm.save_as_mainfile(filepath=ROOT+'art/props/rocks.blend')
    for n in ROCKS: bpy.context.view_layer.active_layer_collection=bpy.context.view_layer.layer_collection.children[n]; bpy.ops.collection.export_all()
S=ROOT+'build/blender/'; a=src.index("mat('Ground'"); exec(src[a:src.index("\nfor n,(c,obs,k) in TREES",a)].replace("me.materials.append(MATS['Ref'])","0"))
for i,(n,(c,L)) in enumerate(ROCKS.items()):
    for d,obs in enumerate(L):
        for o in obs: o.location=(i*4.6,d*30,0); o.hide_set(False); o.hide_render=False
me=bpy.data.meshes.new('ref'); b=bmesh.new(); bmesh.ops.create_uvsphere(b,u_segments=24,v_segments=16,radius=.42,matrix=Matrix.Translation((2.3,-1.8,.42))); b.to_mesh(me); b.free(); mat('Ref',(.6,.02,.02)); me.materials.append(MATS['Ref']); sc.collection.objects.link(bpy.data.objects.new('ref',me))
shot('rock0.png',(9.2,0,1.5),(9.2,-17,4.5),24,1800,560)
for d in(1,2,3): shot('rock%d.png'%d,(9.2,30*d,1.5),(9.2,30*d-17,4.5),24,1200,373)
