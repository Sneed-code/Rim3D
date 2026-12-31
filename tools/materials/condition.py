"""condition.py: how well kept a thing is. Grain is always on (surface.py, the sheets); wear has its own amount, near zero unless this file says more.
 give(buildings, place)   buildings = {name: [objects]} or a list of objects. Each building draws one condition from the place's mix, its parts mostly follow.
                          Writes three custom properties on every object: wear (0 to 1), wseed (0 to 1, another for every copy), ground (height of the ground under the building).
 of(object)               'well', 'used', 'worn' or 'damaged'
 check(rows, place)       rows = [(piece, building, wear, wseed)]: what is wrong with the group, [] when it is fine
An object without these properties is well kept. Damage patches (bare brick, cracks) belong only on 'damaged', small ones on 'worn'. Numbers: assets/condition.json."""
import json,os,random,zlib,math,collections
HERE=os.path.dirname(os.path.abspath(__file__)); DOC=json.load(open(next(p for p in(HERE+'/../../assets/condition.json',HERE+'/condition.json') if os.path.exists(p))))
NAMES=list(DOC['levels']); SPAN=[DOC['levels'][n]['wear'] for n in NAMES]; MIX=DOC['mix']
def rng(*k): return random.Random(zlib.crc32('|'.join(map(str,k)).encode()))
def level(w): return next((i for i in range(3) if w<(SPAN[i][1]+SPAN[i+1][0])/2),3)
def name(w): return NAMES[level(w)]
def deal(keys,place='street',seed=1):
    """{key: level}: whole numbers from the mix, the rest by chance, so a short street is not all broken by bad luck; two bad ones never stand side by side while there is room"""
    keys=list(keys); n=len(keys); R=rng(place,seed,n,*keys[:3]); m=MIX[place]; t=sum(m); w=[x/t*n for x in m]; c=[int(x) for x in w]; f=[x-y for x,y in zip(w,c)]
    while sum(c)<n: i=R.choices(range(4),[max(1e-9,x) for x in f])[0]; c[i]+=1; f[i]=0
    out=[0]*n; free=list(range(n)); R.shuffle(free)
    for lv in(3,2,1):
        for _ in range(c[lv]):
            ok=[i for i in free if lv<2 or not any(0<=j<n and out[j]>1 for j in(i-1,i+1))] or free; i=ok[0]; out[i]=lv; free.remove(i)
    return dict(zip(keys,out))
def part(lv,R):
    p=DOC['parts']; x=R.random()
    if x<p['better']: return max(0,lv-1)
    if x<p['better']+p['worse']: return min(2,lv+1) if lv<3 else 3
    return lv
def amount(lv,R): a,b=SPAN[lv]; return a+(b-a)*R.random()
def give(buildings,place='street',seed=1,levels=None):
    """levels = {building: 'worn'} sets some by hand"""
    if not isinstance(buildings,dict): buildings={getattr(o,'name',str(i)):[o] for i,o in enumerate(buildings)}
    L=deal(buildings,place,seed); L.update({k:NAMES.index(v) for k,v in(levels or {}).items()}); n=0; s0=rng(place,seed,'copy').random()   # golden steps: never two copies close together
    for b,obs in buildings.items():
        R=rng(seed,b); base=amount(L[b],R); g=None
        for i,o in enumerate(obs):
            lv=L[b] if len(obs)==1 else part(L[b],R); s=(s0+n*.6180339887)%1; n+=1
            o['wear']=base if lv==L[b] else amount(lv,R); o['wseed']=s
            if hasattr(o,'bound_box'): z=min((o.matrix_world@__import__('mathutils').Vector(c)).z for c in o.bound_box); g=z if g is None else min(g,z)
        for o in obs:
            if g is not None: o['ground']=g
    return {b:NAMES[v] for b,v in L.items()}
def bite(o,n=3,size=.09,seed=None):
    """really broken: takes n lumps out of the corners and edges of a damaged thing, other ones for every wseed. Only for solid stuff (stone, plaster, wood, pots), before the picture or the export"""
    import bpy,bmesh,numpy as np; from mathutils import Vector,noise,Matrix
    R=rng('bite',o.get('wseed',0.) if seed is None else seed); me=o.data; co=np.array([v.co for v in me.vertices]); lo,hi=co.min(0),co.max(0); mid,ex=(lo+hi)/2,hi-lo; far=(np.abs(co-mid)/(ex/2+1e-6)); sc=np.sort(far,1)[:,1:].sum(1); good=np.flatnonzero(sc>np.quantile(sc,.93)); M=[m.name.split('.')[0] for m in me.materials]
    if ex.argmin()==1 and ex[1]<.5*min(ex[0],ex[2]): good=good[co[good,1]<mid[1]]      # a wall or a door is broken where one sees it: pieces face -Y
    for i in range(n):
        hit=np.flatnonzero((co[:,2]<lo[2]+.62*ex[2])&(co[:,1]<mid[1])); pool=hit if i%2 and len(hit) else good      # every second one low on the front, where carts, boots and shoulders go
        at=Vector(co[pool[R.randrange(len(pool))]]); r=size*(.55+.9*R.random()); bm=bmesh.new(); bmesh.ops.create_icosphere(bm,subdivisions=5,radius=1.); off=Vector((R.random()*90,R.random()*90,R.random()*90)); st=Vector((.6+.8*R.random(),.6+.8*R.random(),.6+.9*R.random()))
        for v in bm.verts: d=v.co.normalized(); k=1+.34*noise.fractal(d*1.4+off,1.,2.1,5)+.22*(noise.voronoi(d*2.2+off)[0][0]-.4); v.co=Vector((d.x*st.x,d.y*st.y,d.z*st.z))*k*r+at
        c=bpy.data.meshes.new('bite'); bm.to_mesh(c); bm.free(); q=bpy.data.objects.new('bite',c); bpy.context.scene.collection.objects.link(q); near=min(me.polygons,key=lambda p:(p.center-at).length_squared); c.materials.append(me.materials[near.material_index]); q.matrix_world=o.matrix_world.copy(); uv=c.uv_layers.new(name=me.uv_layers.active.name if me.uv_layers.active else 'UVMap')
        for p in c.polygons:
            a=max(range(3),key=lambda j:abs(p.normal[j]))
            for l in p.loop_indices: w=c.vertices[c.loops[l].vertex_index].co; uv.data[l].uv=(w[(a+1)%3]/2,w[(a+2)%3]/2)
        for ca in me.color_attributes: z=c.color_attributes.new(ca.name,ca.data_type,ca.domain); z.data.foreach_set('color',np.ones(len(z.data)*4,'f4'))
        m=o.modifiers.new('bite','BOOLEAN'); m.operation='DIFFERENCE'; m.object=q; m.solver='EXACT'; m.use_self=True; m.material_mode='TRANSFER'; dg=bpy.context.evaluated_depsgraph_get(); new=bpy.data.meshes.new_from_object(o.evaluated_get(dg)); o.modifiers.clear(); bpy.data.objects.remove(q)
        if len(new.polygons)>.5*len(me.polygons): new.name=me.name; o.data=new; me=new; co=np.array([v.co for v in me.vertices]); good=np.flatnonzero((np.sort(np.abs(co-mid)/(ex/2+1e-6),1)[:,1:]).sum(1)>np.quantile(sc,.93)); good=good[co[good,1]<mid[1]] if ex.argmin()==1 and ex[1]<.5*min(ex[0],ex[2]) else good
        if not len(good): break
def of(o): return name(o.get('wear',0.))
def check(rows,place='street'):
    """share of worn and damaged buildings against the place's mix, and marks that would come out alike"""
    why=[]; B=collections.defaultdict(list); [B[b].append(w) for _,b,w,_ in rows]; n=len(B); m=MIX[place]; t=sum(m); lv=[level(sorted(v)[len(v)//2]) for v in B.values()]
    for name_,k in(('worn or damaged',2),('damaged',3)):
        p=sum(m[k:])/t; have=sum(x>=k for x in lv); most=math.ceil(n*p+2*math.sqrt(n*p*(1-p))) if p else 0
        if have>most: why.append(f'{have} of {n} are {name_}; a {place} has about {n*p:.1f}, at most {most}')
    if n>=8 and m[0]/t>.5 and sum(x==0 for x in lv)<n*m[0]/t-2*math.sqrt(n*m[0]/t*(1-m[0]/t))-1: why.append(f'only {sum(x==0 for x in lv)} of {n} are well kept; a {place} has about {n*m[0]/t:.0f}')
    S=collections.defaultdict(list); [S[p].append(s) for p,_,w,s in rows if w>.1]
    for p,v in S.items():
        v=sorted(v); d=sum(b-a<2e-5 for a,b in zip(v,v[1:]))
        if d: why.append(f'{p}: {d+1} copies carry the same marks (same wseed)')
    return why
def rows(objects=None):
    import bpy; out=[]
    for o in objects or bpy.data.objects:
        c=getattr(o,'instance_collection',None)      # a placed copy: the numbers sit on the empty that places it
        if not c and (o.type!='MESH' or not any(m and m.name.startswith('KD_') for m in o.data.materials)): continue
        r=o
        while r.parent: r=r.parent
        out.append(((c or o.data).name.split('.')[0],r.get('building',r.name),o.get('wear',0.),o.get('wseed',0.)))
    return out
