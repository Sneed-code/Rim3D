"""Reads the fox GLB: points, faces, uv, skin weights, pictures."""
import json,struct,numpy as np
SRC='/mnt/user-data/uploads/Rim3D/assets/raw/sketchfab/rim3d-animals-2/Rim3D_Fox.glb'
f=open(SRC,'rb').read(); n=struct.unpack('<I',f[12:16])[0]; j=json.loads(f[20:20+n]); b=f[20+n+8:]
CT={5121:'u1',5123:'<u2',5125:'<u4',5126:'<f4'}; NC=dict(SCALAR=1,VEC2=2,VEC3=3,VEC4=4,MAT4=16)
def acc(i):
    a=j['accessors'][i]; v=j['bufferViews'][a['bufferView']]; dt=np.dtype(CT[a['componentType']]); c=NC[a['type']]; o=v.get('byteOffset',0)+a.get('byteOffset',0); st=v.get('byteStride',dt.itemsize*c)
    r=np.frombuffer(b,'u1',count=st*(a['count']-1)+dt.itemsize*c,offset=o); ix=(np.arange(a['count'])[:,None]*st+np.arange(dt.itemsize*c)); return np.frombuffer(r[ix].tobytes(),dt).reshape(a['count'],c)
N=j['nodes']; par={c:i for i,q in enumerate(N) for c in q.get('children',[])}
def loc(q):
    if 'matrix' in q: return np.array(q['matrix']).reshape(4,4).T
    M=np.eye(4); x,y,z,w=q.get('rotation',[0,0,0,1]); R=np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)],[2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)],[2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)]]); M[:3,:3]=R*np.array(q.get('scale',[1,1,1])); M[:3,3]=q.get('translation',[0,0,0]); return M
def glob(i): return (glob(par[i]) if i in par else np.eye(4))@loc(N[i])
sk=j['skins'][0]; IB=acc(sk['inverseBindMatrices']).reshape(-1,4,4).transpose(0,2,1); JM=np.array([glob(q) for q in sk['joints']])@IB; names=[N[q]['name'] for q in sk['joints']]
P=[];T=[];U=[];M=[];W=[];o=0
for m in j['meshes']:
    for p in m['primitives']:
        a=p['attributes']; v=acc(a['POSITION']); J_=acc(a['JOINTS_0']).astype(int); w=acc(a['WEIGHTS_0']).astype(float); w/=w.sum(1,keepdims=True)
        pp=(np.einsum('nk,nkij->nij',w,JM[J_])@np.c_[v,np.ones(len(v))][...,None])[:,:3,0]; ww=np.zeros((len(v),len(names)),'f4'); np.add.at(ww,(np.arange(len(v))[:,None],J_),w)
        P.append(pp);T.append(acc(p['indices']).reshape(-1,3).astype(int)+o);U.append(acc(a['TEXCOORD_0']));M.append(np.full(len(T[-1]),p['material']));W.append(ww);o+=len(v)
p,t,uv,mat,W=map(np.concatenate,(P,T,U,M,W)); p=np.c_[p[:,0],-p[:,2],p[:,1]]      # to z up
if __name__=='__main__':
    for i,im in enumerate(j['images']):
        v=j['bufferViews'][im['bufferView']]; open(f'foxraw/img{i}.png','wb').write(b[v.get('byteOffset',0):v.get('byteOffset',0)+v['byteLength']])
    from PIL import Image
    print([Image.open(f'foxraw/img{i}.png').size for i in range(len(j['images']))],j['materials'])
    print('box',p.min(0),p.max(0)); JP=np.array([glob(q)[:3,3] for q in sk['joints']]); JP=np.c_[JP[:,0],-JP[:,2],JP[:,1]]
    for a in('Head','EyeR','EyeL','Nose','EarL1','EarL3','Jaw','Tongue1','Chest','Neck1','Pelvis'):
        for q,nm in enumerate(names):
            if nm.rsplit('_',1)[0]==a: print(a,JP[q].round(4))
    print([n for n in names if 'Tail' in n or 'end' not in n][-20:])
    np.savez('fox.npz',v=p,t=t,uv=uv,mat=mat,w=W,g=np.array(names))
