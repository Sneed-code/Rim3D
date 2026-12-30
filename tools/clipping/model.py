"""An animal, mech or anything else with bones, from its .glb: measured by the same rule as people, its clips played (no Blender)."""
import json, struct
import numpy as np
from rule import Solid
KIND={5120:'i1',5121:'u1',5122:'<i2',5123:'<u2',5125:'<u4',5126:'<f4'}; WIDE=dict(SCALAR=1,VEC2=2,VEC3=3,VEC4=4,MAT4=16)
UP=np.array([[1.,0,0],[0,0,-1],[0,1,0]])  # glTF has y up; here z is, as in Blender
def turn(q):
    x,y,z,w=np.asarray(q,float)/np.linalg.norm(q); return np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)],[2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)],[2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)]])
class Model:
    def __init__(s,path,skip=()):
        b=open(path,'rb').read(); n=struct.unpack('<I',b[12:16])[0]; s.g=g=json.loads(b[20:20+n]); s.bin=b[28+n:]; N=g['nodes']; s.up=[-1]*len(N)
        for i,x in enumerate(N):
            for c in x.get('children',()): s.up[c]=i
        s.joints=g['skins'][0]['joints'] if g.get('skins') else [i for i,x in enumerate(N) if 'mesh' in x]; s.names=[N[j].get('name',str(j)) for j in s.joints]; at={j:i for i,j in enumerate(s.joints)}
        def above(j):
            j=s.up[j]
            while j>=0 and j not in at: j=s.up[j]
            return at.get(j,-1)
        order=sorted(range(len(s.joints)),key=lambda i:s.depth(s.joints[i])); s.joints=[s.joints[i] for i in order]; s.names=[s.names[i] for i in order]; at={j:i for i,j in enumerate(s.joints)}; back=np.argsort(order)
        s.parent=[above(j) for j in s.joints]; s.clips={a['name']:a for a in g.get('animations',())}
        ibm=s.read(g['skins'][0]['inverseBindMatrices']).reshape(-1,4,4).transpose(0,2,1)[order] if g.get('skins') else None; P=[];B=[]
        bind=np.linalg.inv(ibm) if ibm is not None else s.world()[s.joints]
        for i,x in enumerate(N):
            if 'mesh' not in x: continue
            for p in g['meshes'][x['mesh']]['primitives']:
                name=g.get('materials',[{}])[p['material']].get('name','') if 'material' in p else ''
                if any(k in name for k in skip): continue
                a=p['attributes']; v=s.read(a['POSITION']).astype(float)
                if 'JOINTS_0' in a: P.append(v); B.append(back[s.read(a['JOINTS_0'])[np.arange(len(v)),s.read(a['WEIGHTS_0']).argmax(1)].astype(int)])
                else: M=s.world()[i]; P.append(v@M[:3,:3].T+M[:3,3]); B.append(np.full(len(v),at[i]))
        s.points=np.concatenate(P)@UP.T; s.bone=np.concatenate(B); s.rest=s.frames(bind); R,X=s.rest
        s.solid=Solid(s.parent,X,s.points,s.bone,[],[],np.transpose(R,(0,2,1)).reshape(-1,9))
    def depth(s,j): return 0 if j<0 else 1+s.depth(s.up[j])
    def read(s,i):
        a=s.g['accessors'][i]; v=s.g['bufferViews'][a['bufferView']]; t=np.dtype(KIND[a['componentType']]); w=WIDE[a['type']]; o=v.get('byteOffset',0)+a.get('byteOffset',0); k=v.get('byteStride',0) or t.itemsize*w
        return np.lib.stride_tricks.as_strided(np.frombuffer(s.bin,t,offset=o,count=(k*(a['count']-1))//t.itemsize+w),(a['count'],w),(k,t.itemsize)).copy()
    def seconds(s,clip): return max(s.g['accessors'][x['input']]['max'][0] for x in s.clips[clip]['samplers'])
    def world(s,clip=None,t=0):
        L=[]; ch={}
        for c in s.clips[clip]['channels'] if clip else ():
            q=s.clips[clip]['samplers'][c['sampler']]
            if 'k' not in q: q['k']=s.read(q['input'])[:,0]; q['v']=s.read(q['output']).astype(float); q['v']=q['v'][1::3] if q.get('interpolation')=='CUBICSPLINE' else q['v']
            i=int(np.clip(np.searchsorted(q['k'],t,'right')-1,0,len(q['k'])-1)); j=min(i+1,len(q['k'])-1); u=0 if i==j else np.clip((t-q['k'][i])/(q['k'][j]-q['k'][i]),0,1); a,b=q['v'][i],q['v'][j]
            ch[c['target']['node'],c['target']['path']]=a*(1-u)+(b if c['target']['path']!='rotation' or a@b>=0 else -b)*u
        for i,x in enumerate(s.g['nodes']):
            M=np.eye(4)
            if 'matrix' in x: M=np.array(x['matrix'],float).reshape(4,4).T
            else: M[:3,:3]=turn(ch.get((i,'rotation'),x.get('rotation',[0,0,0,1])))*ch.get((i,'scale'),x.get('scale',[1,1,1])); M[:3,3]=ch.get((i,'translation'),x.get('translation',[0,0,0]))
            L.append(M)
        W=[None]*len(L)
        def of(i):
            if W[i] is None: W[i]=of(s.up[i])@L[i] if s.up[i]>=0 else L[i]
            return W[i]
        return np.array([of(i) for i in range(len(L))])
    @staticmethod
    def frames(M): R=M[:,:3,:3]/np.linalg.norm(M[:,:3,:3],axis=1,keepdims=True); return UP@R,M[:,:3,3]@UP.T
    def at(s,clip,t): return Solid.pose(*s.frames(s.world(clip,t)[s.joints]))
    def name(s,i): return s.names[s.solid.bone[i]]
