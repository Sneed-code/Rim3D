"""Skin-sheet helpers of parts.py and lizard.py: which triangle lies under each texel, and spreading the edges."""
import numba
import numpy as np
@numba.njit(cache=True)
def _fill(q,own,B):
    size=len(own)
    for k in range(len(q)):
        t=q[k]; x0,x1=max(int(np.floor(t[:,0].min()-1)),0),min(int(np.ceil(t[:,0].max()+1)),size-1); y0,y1=max(int(np.floor(t[:,1].min()-1)),0),min(int(np.ceil(t[:,1].max()+1)),size-1)
        d=(t[1,0]-t[0,0])*(t[2,1]-t[0,1])-(t[2,0]-t[0,0])*(t[1,1]-t[0,1])
        if abs(d)<1e-9: continue
        for i in range(y0,y1+1):
            for j in range(x0,x1+1):
                x,y=j+.5,i+.5; u=((x-t[0,0])*(t[2,1]-t[0,1])-(t[2,0]-t[0,0])*(y-t[0,1]))/d; v=((t[1,0]-t[0,0])*(y-t[0,1])-(x-t[0,0])*(t[1,1]-t[0,1]))/d
                if u>-.02 and v>-.02 and u+v<1.02: own[i,j]=k; B[i,j,0]=1-u-v; B[i,j,1]=u; B[i,j,2]=v
def raster(uv,ls,size):
    "for every texel the triangle under it and its weights; the borders spread a few texels out"
    s=np.r_[0,np.cumsum(ls)]; tr=np.array([(a,a+i,a+i+1) for a,b in zip(s[:-1],s[1:]) for i in range(1,b-a-1)]); q=uv[tr]*[size,size]; q[...,1]=size-q[...,1]
    fine=(q.max(1)-q.min(1)).max(1)<.12*size; tr,q=tr[fine],q[fine]   # a few faces are stretched right across the sheet
    own=np.full((size,size),-1,'i4'); B=np.zeros((size,size,3),'f4')
    _fill(q.astype('f8'),own,B)
    return tr,own,B
def spread(im,mask,n=6):
    im=im.copy(); mask=mask.copy()
    for _ in range(n):
        for ax,sh in((0,1),(0,-1),(1,1),(1,-1)):
            m2=np.roll(mask,sh,ax); a=np.roll(im,sh,ax); f=m2&~mask; im[f]=a[f]; mask|=f
    return im
