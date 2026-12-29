"""The bones and muscles of a person for anatomy.py, undead.py and slime.py: BodyParts3D 4.0 (c) The Database Center for Life Science, CC BY 4.0,
as packed for the web in two npm packages. Writes Skeleton.npz (each bone by a plain name: femur_L, rib_07_R, tooth_U1_L) and Muscles.npz;
face -Y, left +X, soles at z 0, metres.

  python3 tools/monsters/fetch_anatomy.py /home/user/w        then ANATOMY=/home/user/w for the others"""
import glob,gzip,io,json,os,re,struct,sys,tarfile,urllib.request
import numpy as np
OUT=os.path.abspath(sys.argv[1])
def pack(name,version):
    """An npm package, unpacked into its own folder."""
    to=f"{OUT}/{name.split('/')[-1]}"
    if not os.path.isdir(to):
        with urllib.request.urlopen(f"https://registry.npmjs.org/{name}/-/{name.split('/')[-1]}-{version}.tgz") as r: tarfile.open(fileobj=io.BytesIO(r.read())).extractall(to,filter="data")
    return to+"/package/"
D=pack('@somakine/bodyparts3d-musculoskeletal','0.2.0')+'public/assets/bodyparts3d/'
A=pack('@dagno/anatomy-model','0.1.2')+'model/'
T={5120:np.int8,5121:np.uint8,5122:np.int16,5123:np.uint16,5125:np.uint32,5126:np.float32}; C={'SCALAR':1,'VEC3':3,'VEC2':2,'VEC4':4}
def load(f):
    b=open(f,'rb').read(); n=struct.unpack('<I',b[12:16])[0]; j=json.loads(b[20:20+n]); d=b[28+n:]
    def acc(i):
        a=j['accessors'][i]; v=j['bufferViews'][a['bufferView']]; t=T[a['componentType']]; c=C[a['type']]
        o=v.get('byteOffset',0)+a.get('byteOffset',0); st=v.get('byteStride')
        if st and st!=c*np.dtype(t).itemsize: return np.ndarray((a['count'],c),t,d,o,(st,np.dtype(t).itemsize)).copy()
        return np.frombuffer(d,t,a['count']*c,o).reshape(-1,c)
    M={}
    def walk(i,m):
        nd=j['nodes'][i]; q=np.eye(4)
        if 'matrix' in nd: q=np.array(nd['matrix']).reshape(4,4).T
        else:
            x,y,z,w=nd.get('rotation',(0,0,0,1)); R=np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)],[2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)],[2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)]])
            q[:3,:3]=R*np.array(nd.get('scale',(1,1,1))); q[:3,3]=nd.get('translation',(0,0,0))
        m=m@q
        if 'mesh' in nd:
            for p in j['meshes'][nd['mesh']]['primitives']:
                P=acc(p['attributes']['POSITION']).astype(float)@m[:3,:3].T+m[:3,3]; F=acc(p['indices']).reshape(-1,3).astype(int)
                yield nd['name'],P,F
        for c in nd.get('children',[]): yield from walk(c,m)
    for r in j['scenes'][j.get('scene',0)]['nodes']: yield from walk(r,np.eye(4))

# ---- the skeleton: fine bones where the first pack has them, the others from the second
a=json.load(open(A+'atlas.json')); ch={}
fine={}
for f in glob.glob(D+'*.glb'):
    if 'supplement' in f: continue
    for n,P,F in load(f): fine[n.split(':')[-1]]=(P+np.array([0,0.0781,-0.1]),F)
out={}
for p in a['parts']:
    if p['system']!='skeletal': continue
    n=p['name'].lower()
    if any(w in n for w in ('gingiva','ligament','membrane','disc','meniscus','cartilage of','retinac')) : continue
    if p['id'] in fine: P,F=fine[p['id']]
    else:
        c=p['chunk']
        if c not in ch: ch[c]=gzip.open(A+a['chunks'][c]['gzip']).read()
        P=np.frombuffer(ch[c],np.float32,p['vertexCount']*3,p['positions']).reshape(-1,3).astype(float)
        span=(p['bounds'][1][0]-p['bounds'][0][0])
        t=np.uint32
        F=np.frombuffer(ch[c],t,p['indexCount'],p['indices']).reshape(-1,3).astype(int)
        b=np.array(p['bounds']); assert np.abs(P.min(0)-b[0]).max()<6e-3,(n,P.min(0),b); 
    out[p['id']]=(p['name'],P,F,p['id'] in fine)
z=np.concatenate([o[1] for o in out.values()]); print(len(out),z.min(0),z.max(0))
print('low',z[:,1].min()); low=z[:,1].min()
S={}
names=[]
for k,(n,P,F,fi) in out.items():
    Q=np.stack([P[:,0],-(P[:,2]),P[:,1]-low],1); names.append((k,n,fi,len(F),Q.mean(0).round(3).tolist())); S['P_'+k]=Q.astype(np.float32); S['F_'+k]=F.astype(np.int32)
S['ids']=[n[0] for n in names]; S['names']=[n[1] for n in names]

# ---- plain names
G=S
O=dict(first=1,second=2,third=3,fourth=4,fifth=5,sixth=6,seventh=7,eighth=8,ninth=9,tenth=10,eleventh=11,twelfth=12)
bad=('disk','cartilage','fibularis','iliotibial','levator','subscap','tibialis','gingiva','alar')
fing=dict(thumb=1,index=2,middle=3,ring=4,little=5); toe=dict(big=1,second=2,third=3,fourth=4,little=5)
out={}; skip=[]
for i,n in zip(G['ids'],G['names']):
    P,F=G['P_'+i],G['F_'+i]; l=n.lower(); s='_L' if P[:,0].mean()>0 else '_R'
    if 'costal cartilage' not in l and any(b in l for b in bad): skip.append(n); continue
    w=l.split(); o=next((O[x] for x in w if x in O),0)
    if 'phalanx' in l:
        k=l.split()[0]; d=toe if 'toe' in l else fing; q=next(d[x] for x in w[3:] if x in d); m=f"{'toe' if 'toe' in l else 'finger'}{q}_{k}{s}"
    elif 'costal' in l: m=f"cartilage_{o:02}{s}"
    elif 'rib' in w: m=f"rib_{o:02}{s}"
    elif 'vertebra' in l: m=f"{ {'c':'C','t':'T','l':'L'}[w[1][0]]}{o}"
    elif l=='atlas': m='C1'
    elif l=='axis': m='C2'
    elif 'tooth' in l:
        u='U' if 'upper' in l else 'D'
        t={('central'):1,('lateral'):2}.get(w[2]) or (3 if 'canine' in l else (4 if 'premolar' in l else 6)+(w[2]=='second')); m=f"tooth_{u}{t}{s}"
    elif 'metacarpal' in l or 'metatarsal' in l: m=f"{'metacarpal' if 'carpal' in l else 'metatarsal'}{o}{s}"
    elif l.startswith(('left','right')) or 'navicular' in l: m=re.sub(r'left |right | bone|of foot','',l).replace(' of left foot','').replace(' of right foot','').replace('of foot','').strip().replace(' ','_')+s
    else: m=l.replace(' bone','').replace(' ','_')
    if m in out: skip.append((n,m)); continue
    out[m]=(P,F)
print(len(out),'bones')
np.savez_compressed(OUT+'/Skeleton.npz',names=list(out),**{f'P_{k}':v[0] for k,v in out.items()},**{f'F_{k}':v[1] for k,v in out.items()})

# ---- the muscles
S={}; N=[]
low=0.007620103454589799
deep=('oculi','rectus oculi','papillary','palatini','uvular','aryepi','aryten','vocalis','sphincter','pubo','ilioco','coccyg','perineal','glossus','lumbrical','interosse','superior oblique','inferior oblique','lateral rectus','medial rectus','superior rectus','inferior rectus','levator palp','crico','anal','perineal','bulbo','ischio')
for p in a['parts']:
    n=p['name']; l=n.lower()
    if p['system'] not in('muscular','skeletal'): continue
    if p['system']=='skeletal' and not any(k in l for k in ('fibularis','iliotibial','levator scap','tibialis','subscap')): continue
    if any(d in l for d in deep): continue
    c=p['chunk']
    if c not in ch: ch[c]=gzip.open(A+a['chunks'][c]['gzip']).read()
    P=np.frombuffer(ch[c],np.float32,p['vertexCount']*3,p['positions']).reshape(-1,3)
    F=np.frombuffer(ch[c],np.uint32,p['indexCount'],p['indices']).reshape(-1,3)
    S['P_'+p['id']]=np.stack([P[:,0],-P[:,2],P[:,1]-low],1).astype(np.float32); S['F_'+p['id']]=F.astype(np.int32); N.append((p['id'],n))
np.savez_compressed(OUT+'/Muscles.npz',ids=[i for i,_ in N],names=[n for _,n in N],**S); print(len(N))
