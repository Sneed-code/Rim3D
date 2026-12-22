"""python3 scene.py <scene> out.jpg [w h spp]  jungle at eye level, every plant chosen by the game's own PlantLibrary"""
import sys,random,math,json,struct,subprocess; sys.path.insert(0,'/home/user/rim3d/tools/plants')
import numpy as np, bpy, kit, render as R
S,out=sys.argv[1:3]; W,H,SPP=[int(a) for a in (sys.argv[3:6] or (1600,900,64))]
J='/home/user/jp'; T=J+'/out/textures'; rnd=random.Random(S)
def noise(x,y,s): return (np.sin(x/s*1.7+y/s*.9+1.3)+np.sin(-x/s*1.1+y/s*1.9+4.1)+np.sin(x/s*3.1+y/s*2.3+.4)*.5)/2.5
C=dict(
 forest=dict(site=(26,2600,.6,1.05,.8,0,5),hdri='monks_forest_2k',env=3.0,sun=(.30,-.62,-1),sp=16,expo=1.75,fog=(260,(.50,.60,.36)),floor='forest_floor',
   canopy={'Plant_TreeTeak':4,'Plant_TreeKapok':1.2,'Plant_TreePalm':1.2},cs=(5.6,15,27),sub={'Plant_TreePalm':3,'Plant_TreeFern':3,'Plant_TreeCecropia':1},ss=(4.0,4,9),
   und={'Plant_Bush':5,'Plant_Alocasia':2.5,'UnderstoryAccent':3},us=1.25,gr={'Plant_Fern':5,'UnderstoryAccent':1.5,'Plant_Chokevine':1,'LeafLitterDecal':2.2},gs=.62,
   epi=2.6,liana=1.4,logs=5,cam=((0,-1.5,1.65),(.6,12,2.7)),lens=24,trail=1.1),
 mangrove=dict(site=(27,2300,.95,.7,.3,.8,.3),hdri='kloofendal_misty_morning_puresky_2k',env=1.0,sun=(-.6,-.35,-.75),sp=6.5,expo=.75,fog=(420,(.66,.74,.70)),gt=(.34,.36,.33),floor='brown_mud_leaves_01',
   canopy={'Plant_TreeMangrove':1},cs=(4.6,5,11),sub={'Plant_TreeMangrove':1},ss=(3.2,2.5,5),und={'Plant_SwampReed':1},us=4.2,gr={'MangroveRoot':1,'Plant_SwampReed':.25},gs=1.5,
   epi=.25,liana=0,logs=2,cam=((0,-3,1.65),(1.5,12,2.1)),lens=24,trail=2.4,water=-.02),
 cloud=dict(site=(18.5,3200,.7,.9,.65,0,24),hdri='kloofendal_misty_morning_puresky_2k',env=1.5,sun=(.4,-.5,-.9),sp=5.0,expo=.95,fog=(62,(.80,.86,.85)),floor='forrest_ground_01',
   canopy={'Plant_TreeCloudLaurel':1},cs=(4.8,7,13),sub={'Plant_TreeFern':3,'Plant_Bamboo':.4},ss=(3.4,3,6.5),und={'Plant_Bush':2,'Plant_Alocasia':1,'Plant_Fern':2},us=1.3,
   gr={'Plant_Fern':6,'Plant_Moss':3,'Plant_Chokevine':1,'LeafLitterDecal':1},gs=.55,epi=4.5,liana=.8,logs=5,cam=((0,-1.5,1.65),(-.4,12,2.6)),lens=24,trail=1.0),
 river=dict(site=(26,2400,.72,1.15,.3,0,2),hdri='kloofendal_misty_morning_puresky_2k',env=1.0,sun=(-.45,-.5,-.8),sp=9,expo=1.1,fog=(500,(.66,.74,.62)),gt=(.75,.68,.6),floor='brown_mud_leaves_01',
   canopy={'Plant_TreePalm':2,'Plant_TreeCecropia':2,'Plant_TreeTeak':1.5,'Plant_TreeKapok':.5},cs=(6,12,24),sub={'Plant_Bamboo':1.6,'Plant_TreePalm':1.5,'Plant_TreeFern':1,'Plant_TreeCecropia':1},ss=(3.6,4,10),
   und={'Plant_Alocasia':4,'Plant_Bush':3,'Plant_SwampReed':1.5},us=1.2,gr={'Plant_Fern':3,'Plant_TallGrass':2,'Plant_SwampReed':1.5,'Plant_Chokevine':1},gs=.62,
   epi=1.5,liana=1.0,logs=3,cam=((0,-3,1.6),(.3,14,3.0)),lens=24,trail=4.2,water=-.35),
)[S]
# fog in the materials themselves (camera rays only)
R.scene(W,H,SPP,f'{J}/hdri/{C["hdri"]}.hdr',C['env'],C['expo'])
bpy.context.scene.render.use_simplify=True; bpy.context.scene.cycles.texture_limit_render='1024'
def fog(t,sh):
    N,L=t.nodes.new,t.links.new; cd=N('ShaderNodeCameraData'); lp=N('ShaderNodeLightPath'); m=N('ShaderNodeMath'); m.operation='DIVIDE'; m.inputs[1].default_value=-C['fog'][0]; L(cd.outputs['View Distance'],m.inputs[0])
    e=N('ShaderNodeMath'); e.operation='EXPONENT'; L(m.outputs[0],e.inputs[0]); i=N('ShaderNodeMath'); i.operation='SUBTRACT'; i.inputs[0].default_value=1; L(e.outputs[0],i.inputs[1])
    k=N('ShaderNodeMath'); k.operation='MULTIPLY'; L(i.outputs[0],k.inputs[0]); L(lp.outputs['Is Camera Ray'],k.inputs[1])
    em=N('ShaderNodeEmission'); em.inputs[0].default_value=(*C['fog'][1],1); em.inputs[1].default_value=.55; x=N('ShaderNodeMixShader'); L(k.outputs[0],x.inputs[0]); L(sh,x.inputs[1]); L(em.outputs[0],x.inputs[2]); return x.outputs[0]
def fogmat(m):
    t=m.node_tree
    for n in list(t.nodes):
        if n.type=='BSDF_TRANSLUCENT':
            a=n.outputs[0].links[0].to_node; tgt=a.outputs[0].links[0].to_socket; t.links.new(fog(t,a.outputs[0]),tgt); return
    p=next(n for n in t.nodes if n.type=='BSDF_PRINCIPLED'); tgt=p.outputs[0].links[0].to_socket; t.links.new(fog(t,p.outputs[0]),tgt)
def zat(x,y):
    z=.35*noise(np.asarray(x,float),np.asarray(y,float),7.)+.10*noise(np.asarray(x,float)+9,np.asarray(y,float),1.6)
    c=C['trail']; px=1.6*np.sin(np.asarray(y)/9.)+.0; d=np.abs(x-px); k=np.clip((d-c*.55)/(c*.9),0,1); k=k*k*(3-2*k)
    if S=='river': return (z+.55)*k-1.0*(1-k)+ .02*np.clip(d-8,0,40)
    if S=='mangrove': return z*.4*(.35+.65*k)+.10*k-.45*(1-k)
    return z*(.45+.55*k)-.12*(1-k)
def off(x,y): return abs(x-1.6*math.sin(y/9.))
GL={}
def glb(mesh,lod):
    key=(mesh,lod)
    if key in GL: return GL[key]
    d=open(f'{J}/out/meshes/{mesh}_LOD{lod}.glb','rb').read(); n=struct.unpack('<I',d[12:16])[0]; js=json.loads(d[20:20+n]); b=d[28+n:]
    def a(i):
        q=js['accessors'][i]; v=js['bufferViews'][q['bufferView']]; c={'VEC3':3,'VEC2':2,'SCALAR':1}[q['type']]
        r=np.frombuffer(b,np.uint32 if q['componentType']==5125 else np.float32,q['count']*c,v['byteOffset']); return r.reshape(-1,c)
    V,Nn,U,F,M,mats=[],[],[],[],[],[]; o=0
    for p in js['meshes'][0]['primitives']:
        P=a(p['attributes']['POSITION']); V.append(np.stack([P[:,0],-P[:,2],P[:,1]],-1)); Q=a(p['attributes']['NORMAL']); Nn.append(np.stack([Q[:,0],-Q[:,2],Q[:,1]],-1))
        t=a(p['attributes']['TEXCOORD_0']); U.append(np.stack([t[:,0],1-t[:,1]],-1)); f=a(p['indices']).reshape(-1,3).astype(int)+o; F.append(f); M.append(np.full(len(f),len(mats)))
        nm=js['materials'][p['material']]['name']; kind,rest=nm.split('_',1)
        for ti in kit.TINTS:
            if rest.endswith('_'+ti): rest=rest[:-len(ti)-1]+':'+ti; break
        mats.append(kind+':'+rest); o+=len(P)
    class B: pass
    B=B(); B.mats=mats; arr=tuple(np.concatenate(z) for z in (V,Nn,U,F,M)); B.arrays=lambda:arr
    print(mesh,lod,arr[0].shape,arr[1].shape,arr[3].max(),arr[3].shape,arr[4].shape,mats,flush=True) if len(GL)<2 else 0
    new=[m for m in mats if m not in R.CACHE]; me=R.mesh(B,T,mesh)
    for m in new: fogmat(R.CACHE[m])
    bark=np.concatenate([V[i] for i in range(len(V)) if mats[i].startswith('bark')]) if any(m.startswith('bark') for m in mats) else np.zeros((0,3))
    GL[key]=(me,bark); return GL[key]
def picks(rows):
    s='\n'.join(' '.join(map(str,r)) for r in rows); o=subprocess.run([J+'/pick'],input=s,capture_output=True,text=True).stdout.split('\n'); res=[]
    for l in o[:len(rows)]:
        p=l.split(); res.append(None if len(p)<6 else (p[0],p[1],min(max(float(p[2]),.6 if float(p[4])>4 else .75),1.6 if float(p[4])>4 else 1.3),int(p[3]),float(p[4]),float(p[5])))  # the game's own limits (UTerrainSubsystem::PlantTransform)
    return res
cam=np.array(C['cam'][0],float); cam[0]+=1.6*math.sin(cam[1]/9.); base=float(zat(cam[0],cam[1])); 
if 'water' in C: base=max(base,C['water'])
cam[2]+=base; tg=np.array(C['cam'][1],float); tg[2]+=base
fw=math.atan2(tg[0]-cam[0],tg[1]-cam[1])
def inview(x,y,m=.98):
    a=math.atan2(x-cam[0],y-cam[1])-fw; return abs((a+math.pi)%(2*math.pi)-math.pi)<m
def scatter(sp,R0,keep):
    g={}; pts=[]
    n=int(4*3.14*R0*R0/(sp*sp)*1.2)
    for _ in range(n):
        x,y=rnd.uniform(-R0,R0),rnd.uniform(-12,R0*1.0)
        if not keep(x,y): continue
        k=(int(x//sp),int(y//sp))
        if any((q[0]-x)**2+(q[1]-y)**2<sp*sp for i in range(-1,2) for j in range(-1,2) for q in g.get((k[0]+i,k[1]+j),())): continue
        g.setdefault(k,[]).append((x,y)); pts.append((x,y))
    return pts
def choose(w): return rnd.choices(list(w),list(w.values()))[0]
def age(d=(.16,.6,.17,.04,.03)): return rnd.choices(range(5),d)[0]
def row(dr,x,y,h=0,a=None,**k):
    s=list(C['site']); 
    if 'shade' in k: s[4]=k['shade']
    if 'wet' in k: s[2]=k['wet']
    return (dr,*s,round(x,3),round(y,3),age() if a is None else a,7,round(h,2))
cnt={}; tris=0
def put(p,x,y,z,yaw=None,lodk=1.0,tilt=None):
    global tris
    if p is None: return
    d=math.dist((x,y),(cam[0],cam[1])); size=max(p[4],p[5]*2)*p[2]; r=d/(size+.35)/lodk
    lod=0 if r<5 else 1 if r<11 else 2 if r<24 else 3
    me,bark=glb(p[1],lod); o=R.place(me,x,y,z,rnd.uniform(0,6.283) if yaw is None else yaw,p[2],p[1])
    if tilt: o.rotation_euler=(tilt[0],tilt[1],o.rotation_euler[2])
    cnt[p[0]]=cnt.get(p[0],0)+1; tris+=len(me.polygons); return bark
tr=C['trail']
trees=[]
cs=C['cs']; pts=scatter(cs[0],62,lambda x,y:off(x,y)>tr+1.1 and math.dist((x,y),cam[:2])>3.6 and (inview(x,y) or math.dist((x,y),cam[:2])<16))
rows=[row(choose(C['canopy']),x,y,rnd.uniform(*cs[1:]),rnd.choices([0,1,2,3,4],[.05,.68,.2,.03,.04])[0],shade=.3) for x,y in pts]
for (x,y),p in zip(pts,picks(rows)):
    if p: trees.append((x,y,p)) if '_young' not in p[1] or math.dist((x,y),cam[:2])>9 else 0
occ=[(x,y) for x,y,_ in trees]
ss=C['ss']; pts=scatter(ss[0],38,lambda x,y:off(x,y)>tr*1.0+.7 and inview(x,y) and math.dist((x,y),cam[:2])>3.4 and all((a-x)**2+(b-y)**2>3.2 for a,b in occ))
sub=[(x,y,p) for (x,y),p in zip(pts,picks([row(choose(C['sub']),x,y,rnd.uniform(*ss[1:]),shade=.5) for x,y in pts])) if p]
yaws={}
hosts=[]
for x,y,p in trees+sub:
    yaw=rnd.uniform(0,6.283); bark=put(p,x,y,float(zat(x,y))-.06,yaw); hosts.append((x,y,p,yaw,bark))
def skin(h,ang,z):
    x,y,p,yaw,b=h
    if b is None or not len(b): return None
    s=p[2]; v=b[np.abs(b[:,2]*s-z)<.35]*s
    if len(v)<4: return None
    c,q=math.cos(yaw),math.sin(yaw); vx,vy=v[:,0]*c-v[:,1]*q,v[:,0]*q+v[:,1]*c; r=np.hypot(vx,vy); lim=np.percentile(r,40)*1.6+.05
    m=(np.cos(np.arctan2(vy,vx)-ang)>.8)&(r<lim)
    return None if m.sum()<1 else float(np.median(r[m]))
E=[]
for h in hosts:
    d=math.dist(h[:2],cam[:2]); ht=h[2][4]*h[2][2]
    if d>34 or h[2][0] in ('GiantBamboo','GoldenBamboo','ThicketBamboo','Banana','NipaPalm','ForestPalm','Pandanus','TravellersPalm'): continue
    for _ in range(int(C['epi']*(1.6 if d<14 else .8)*rnd.uniform(.3,1.7)+.5)):
        z=rnd.uniform(.2,min(ht*.5,8)); to=math.atan2(cam[1]-h[1],cam[0]-h[0])+rnd.gauss(0,.8); r=skin(h,to,z)
        if r is None or r>1.6: continue
        E.append((rnd.choice(['Epiphyte','Epiphyte','Epiphyte','TrunkMoss','BracketFungi']) if S!='cloud' else rnd.choice(['Epiphyte','TrunkMoss','TrunkMoss']),h[0]+math.cos(to)*(r-.02),h[1]+math.sin(to)*(r-.02),z,to,h))
for (dr,x,y,z,to,h),p in zip(E,picks([row(e[0],e[1],e[2],0,1,shade=.6,wet=max(C['site'][2],.6)) for e in E])):
    if p is None: continue
    zz=float(zat(h[0],h[1]))+z
    if p[0] in('CreepingVine','ClimbingMonstera','ClimbingPothos','ClimbingArum','WallIvy'): zz=float(zat(h[0],h[1]))
    put(p,x,y,zz,to-math.pi/2,1.2)
L=[]
for h in hosts[:len(trees)]:
    d=math.dist(h[:2],cam[:2])
    if d<30 and C['liana'] and rnd.random()<C['liana']*.55:
        for _ in range(rnd.choice([1,1,2,3])): a=rnd.uniform(0,6.283); L.append((h[0]+math.cos(a)*rnd.uniform(.8,2.6),h[1]+math.sin(a)*rnd.uniform(.8,2.6),h))
for (x,y,h),p in zip(L,picks([row('LianaVine',a[0],a[1],0,1,shade=.5) for a in L])):
    if p and p[3]==4:
        ht=h[2][4]*h[2][2]; 
        if off(x,y)<.9 and math.dist((x,y),cam[:2])<6: continue
        put(p,x,y,float(zat(x,y))+min(max(ht*.62,3.0),p[4]*p[2]+rnd.uniform(.1,2.5)))
pts=[]
for _ in range(200):
    x,y=rnd.uniform(-16,16),rnd.uniform(3,26)
    if len(pts)<C['logs'] and inview(x,y,.7) and off(x,y)>tr+1.6 and all(math.dist((x,y),q)>5 for q in pts): pts.append((x,y))
for (x,y),p in zip(pts,picks([row(rnd.choice(['FallenLog','FallenLog','TreeStump','DeadfallBranch']),x,y,0,1) for x,y in pts])): put(p,x,y,float(zat(x,y))-.03,1.57+rnd.gauss(0,.35))
if S=='forest' or S=='cloud':  # one log beside the path
    q=picks([row('FallenLog',2.9,5.6,0,2)])[0]; put(q,2.9+1.6*math.sin(5.6/9),6.4,float(zat(3.8,6.4))-.05,1.25)
def under(sp,R0,w,ed,hh,lodk):
    pts=scatter(sp,R0,lambda x,y:off(x,y)>tr*ed and inview(x,y) and math.dist((x,y),cam[:2])>1.7 and all((a-x)**2+(b-y)**2>.35 for a,b in occ))
    ds=[choose(w) for _ in pts]
    for (x,y),dr,p in zip(pts,ds,picks([row(dr,x,y,0,shade=C['site'][4]*(.75 if off(x,y)<3 else 1)) for dr,(x,y) in zip(ds,pts)])):
        if p is None or p[0]=='MangroveArch': continue
        d=math.dist((x,y),cam[:2]); size=max(p[4],p[5]*2)
        if size*.55>d-1.0 or (off(x,y)<p[5]*.75+tr*.45 and S!='river'): continue
        p=(p[0],p[1],p[2]*rnd.uniform(.8,1.2),*p[3:]); put(p,x,y,float(zat(x,y))-.02,None,lodk)
under(C['us'],30,C['und'],1.0,0,1.0); under(C['gs'],17,C['gr'],.62,0,1.0)
if S=='river':
    pts=[(1.6*math.sin(y/9)+rnd.uniform(-3.0,3.0),y) for y in (3.5,4.6,6,8,9.5,12,14)]
    for (x,y),p in zip(pts,picks([row('WaterPlant',x,y,0,1,wet=1,shade=.1) for x,y in pts])): put(p,x,y,C['water']+.01)
g=R.ground(f'{J}/hdri/{C["floor"]}',size=70,tile=2.4,height=lambda x,y:zat(x,y),n=500); 
if 'gt' in C:
    t=g.data.materials[0].node_tree; p=next(n for n in t.nodes if n.type=='BSDF_PRINCIPLED'); l=p.inputs['Base Color'].links[0]; mx=t.nodes.new('ShaderNodeMix'); mx.data_type='RGBA'; mx.blend_type='MULTIPLY'; mx.inputs[0].default_value=1; src=l.from_socket; t.links.new(src,mx.inputs[6]); mx.inputs[7].default_value=(*C['gt'],1); t.links.new(mx.outputs[2],p.inputs['Base Color'])
fogmat(g.data.materials[0])
if 'water' in C:
    me=bpy.data.meshes.new('w'); me.from_pydata([(-200,-60,0),(200,-60,0),(200,200,0),(-200,200,0)],[],[(0,1,2,3)]); m=bpy.data.materials.new('w'); m.use_nodes=True; t=m.node_tree
    p=next(n for n in t.nodes if n.type=='BSDF_PRINCIPLED'); p.inputs['Base Color'].default_value=(.045,.05,.03,1) if S=='river' else (.10,.09,.065,1); p.inputs['Roughness'].default_value=.04; p.inputs['IOR'].default_value=1.33
    n=t.nodes.new('ShaderNodeTexNoise'); n.inputs['Scale'].default_value=900 if 0 else 2.2; tc=t.nodes.new('ShaderNodeNewGeometry'); t.links.new(tc.outputs['Position'],n.inputs['Vector']); b=t.nodes.new('ShaderNodeBump'); b.inputs['Strength'].default_value=.10; b.inputs['Distance'].default_value=.05; t.links.new(n.outputs[0],b.inputs['Height']); t.links.new(b.outputs[0],p.inputs['Normal'])
    me.materials.append(m); R.place(me,0,0,C['water'])
R.sun(C['sun'],C['sp'],angle=.8); R.camera(tuple(cam),tuple(tg),lens=C['lens'])
print(S,'instances',sum(cnt.values()),'kinds',len(cnt),'Mtris',round(tris/1e6,2),'images',len(bpy.data.images)); print(sorted(cnt.items(),key=lambda k:-k[1]),flush=True)
R.shoot(out)
