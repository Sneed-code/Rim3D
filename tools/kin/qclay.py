"""fast clay pictures: embree, one sun + sky occlusion"""
import numpy as np
from embreex import rtcore_scene as rs
from embreex.mesh_construction import TriangleMesh
from PIL import Image
def vn(p,t):
    n=np.cross(p[t[:,1]]-p[t[:,0]],p[t[:,2]]-p[t[:,0]]);N=np.zeros_like(p)
    for i in range(3):
        for k in range(3): N[:,k]+=np.bincount(t[:,i],n[:,k],len(p))
    return N/np.maximum(np.linalg.norm(N,axis=1),1e-20)[:,None]
def shot(p,t,at,yaw,pitch,width,res=500,col=None,ao=8,smooth=True):
    p=np.asarray(p,'f8');t=np.asarray(t);y,q=np.radians([yaw,pitch]);d=np.array([np.sin(y)*np.cos(q),-np.cos(y)*np.cos(q),np.sin(q)]);r=np.array([np.cos(y),np.sin(y),0]);u=np.cross(d,r)
    at=np.asarray(at,float); s=width; pp=(p-at)/s
    S=rs.EmbreeScene();TriangleMesh(S,pp[t].astype('f4'))
    g=(np.arange(res)+.5)/res-.5;X,Y=np.meshgrid(g,-g);o=(X[...,None]*r+Y[...,None]*u+d*20).reshape(-1,3).astype('f4');D=np.tile(-d,(len(o),1)).astype('f4')
    h=S.run(o,D,output=1);k=h['primID'];hit=k>=0;k=k[hit];b=np.c_[1-h['u'][hit]-h['v'][hit],h['u'][hit],h['v'][hit]]
    N=vn(p,t) if smooth else None;tt=t[k];n=(N[tt]*b[...,None]).sum(1);n/=np.maximum(np.linalg.norm(n,axis=1),1e-9)[:,None];n*=np.sign((n@d))[:,None]+1e-9
    x=(pp[tt]*b[...,None]).sum(1);L=d*.55+u*.7-r*.6;L/=np.linalg.norm(L)
    xo=(x+n*2e-3).astype('f4');sh=S.run(xo,np.tile(L,(len(x),1)).astype('f4'),output=0)<0 if 0 else S.run(xo,np.tile(L,(len(x),1)).astype('f4'))<0
    rng=np.random.default_rng(1);A=np.zeros(len(x))
    for _ in range(ao):
        v=rng.normal(size=(len(x),3));v/=np.linalg.norm(v,axis=1)[:,None];v=n+v*.98;v/=np.linalg.norm(v,axis=1)[:,None];A+=S.run(xo,v.astype('f4'))<0
    A/=ao;c=np.full((len(x),3),.42) if col is None else (np.asarray(col)[tt]*b[...,None]).sum(1)
    li=c*(1.5*np.clip(n@L,0,1)*sh+.55*A*(.6+.4*(n@u)))[:,None];im=np.full((res*res,3),.10);im[hit]=li
    im=np.clip(im,0,1)**(1/2.2);return (im.reshape(res,res,3)*255).astype('u1')
def sheet(ims,cols,out):
    R=[np.hstack(ims[i:i+cols]+[np.zeros_like(ims[0])]*(cols-len(ims[i:i+cols]))) for i in range(0,len(ims),cols)];Image.fromarray(np.vstack(R)).save(out,quality=90)
