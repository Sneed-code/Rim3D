"""Pictures for a garment whose own are not at hand, for previews only: a scanned cloth at real size, seams and stitches along the borders of
its own cut pieces, fading where it stretches, dust at the hem, wrinkles. python3 cloth_sheet.py <garment npz> <scan colour> <scan normal>
<scan width m> <dye r,g,b linear or -> <thread r,g,b> <out prefix>. The garment npz is gv_blend.py's (m0_co, m0_ls, m0_lv, m0_uv)."""
import sys,numpy as np
from PIL import Image
from scipy import ndimage as nd, sparse as sp
from parts_raster import raster,spread
Image.MAX_IMAGE_PIXELS=None
src,colour,normal,width,dye,thread,out=sys.argv[1:]; width=float(width); S=4096; rng=np.random.default_rng(3)
G=np.load(src); P=G['m0_co'].astype(float); uv=G['m0_uv'].astype(float); ls=G['m0_ls']; lv=G['m0_lv']
tr,own,B=raster(uv,ls,S); on=own>=0; T=lv[tr]; w=B[on]; t=own[on]; pos=(P[T[t]]*w[...,None]).sum(1)
# pieces of the cut: triangles that share a corner in the picture
key=np.unique((uv*8192).round().astype(int),axis=0,return_inverse=True)[1].ravel()[tr]; n=key.max()+1
lab=sp.csgraph.connected_components(sp.coo_matrix((np.ones(2*len(tr)),(np.r_[key[:,0],key[:,1]],np.r_[key[:,1],key[:,2]])),(n,n)),False)[1][key[:,0]]
a3=np.linalg.norm(np.cross(P[T[:,1]]-P[T[:,0]],P[T[:,2]]-P[T[:,0]]),axis=1)/2; q=uv[tr]; a2=np.abs((q[:,1]-q[:,0])[:,0]*(q[:,2]-q[:,0])[:,1]-(q[:,1]-q[:,0])[:,1]*(q[:,2]-q[:,0])[:,0])/2
A3,A2=np.bincount(lab,a3),np.bincount(lab,a2); size=np.sqrt(A3/np.maximum(A2,1e-9)); m=size[lab[t]]      # metres across the whole picture, per piece
L=np.full((S,S),-1); L[on]=lab[t]; edge=np.zeros((S,S),bool)
for a in(0,1): d=np.diff(L,axis=a)!=0; edge|=np.pad(d,((0,1),(0,0)) if a==0 else ((0,0),(0,1))); edge|=np.pad(d,((1,0),(0,0)) if a==0 else ((0,0),(1,0)))
dist=(nd.distance_transform_edt(~edge)[on]/S*m)*1000      # mm from the nearest seam or hem
yy,xx=np.nonzero(on); u,v=xx/S*m,yy/S*m
def soft(s,seed):      # soft noise over the body, 0 to 1
    f=nd.gaussian_filter(np.random.default_rng(seed).random((48,48,96)),1.,mode='wrap'); o=nd.map_coordinates(f,(pos/s*3.+[24,24,1]).T,order=1,mode='grid-wrap'); a,b=np.percentile(f,(4,96)); return np.clip((o-a)/(b-a),0,1)
ss=lambda a,b,x:(lambda k:k*k*(3-2*k))(np.clip((x-a)/(b-a),0,1))
def tile(f): im=np.asarray(Image.open(f).convert('RGB')).astype('f4')/255; h=im.shape[1]; return im[(v/width*h).astype(int)%len(im),(u/width*h).astype(int)%h]
c=tile(colour)**2.2; g=c.mean(1,keepdims=True)/c.mean()
if dye!='-': c=g**1.2*np.array([float(x) for x in dye.split(',')])
z=pos[:,2]; zn=(z-P[:,2].min())/np.ptp(P[:,2]); legs=np.ptp(P[:,2])>.7
fade=(.75*np.exp(-((z-.50)/.10)**2)+.55*np.exp(-((z-.76)/.13)**2))*ss(.02,-.06,pos[:,1]) if legs else .45*ss(.55,1.,zn)
fade=np.clip(fade*(.35+1.1*soft(.12,1))+.40*ss(.5,.9,soft(.25,2)),0,1); rub=np.exp(-(dist/2.2)**2)*.45*(.4+soft(.05,4)); k=np.clip(fade*.6+rub,0,1)[:,None]
c=c*(1+1.1*k)+np.array([.055,.06,.062])*k*.8
dirt=(ss(.26,0.,zn)*(.05+1.0*soft(.12,5)*soft(.035,9)**.5)+.45*ss(.55,.9,soft(.14,6)))[:,None]; c=c*(1-.55*np.clip(dirt,0,1))+np.array([.17,.115,.07])*.50*np.clip(dirt,0,1)      # dust from the ground up
# seams: the edge itself dark, two rows of stitches 3 and 9 mm in, cloth puckered between
gy,gx=np.gradient(nd.gaussian_filter(nd.distance_transform_edt(~edge),3)); along=(u*-gy[on]+v*gx[on])*1000; st=lambda at:np.exp(-((dist-at)/.55)**2)*ss(-.25,.1,np.sin(along/3.2*2*np.pi)); big=A3[lab[t]]>.004; s_=np.maximum(st(3.),st(9.))*big; c=c*(1-.55*np.exp(-(dist/1.1)**2))[:,None]*(1-.18*np.exp(-((dist-6)/5)**2)*soft(.02,8))[:,None]
c=c*(1-s_[:,None])+np.array([float(x) for x in thread.split(',')])*s_[:,None]
small=A3[lab[t]]<.0006; c[small]=np.array([.30,.21,.10])*(.6+.8*g[small])*(.45+.9*soft(.01,15)[small])[:,None]      # buttons and rivets: worn brass
wr=np.zeros((S,S),'f4'); a=soft(.05,11)*.5+soft(.10,12)*.8+soft(.022,13)*.18; f=pos*[1,1,3.4]; r=nd.map_coordinates(nd.gaussian_filter(np.random.default_rng(14).random((64,64,64)),1.1,mode='wrap'),(f/.04+32).T,order=1,mode='grid-wrap'); r=np.clip((r-.5)*4+.5,-.5,1.5); wr[on]=.006*a+.034*(r-.5)*(ss(.35,.0,zn)+.5*np.exp(-((z-.50)/.08)**2) if legs else ss(.45,.0,zn)*.9+.25)+.0011*s_-.0012*np.exp(-(dist/1.3)**2)+.0005*np.exp(-((dist-6)/4)**2)*np.sin(along/7*2*np.pi)
wr=spread(np.repeat(wr[...,None],3,2),on,16)[...,0]; M=np.zeros((S,S),'f4'); M[on]=m; M=np.maximum(spread(np.repeat(M[...,None],3,2),on,16)[...,0],.1); wr=nd.gaussian_filter(wr,1.2); gy,gx=np.gradient(wr); gx=gx*S/M; gy=gy*S/M
N=tile(normal)*2-1; o=np.zeros((S,S,3),'f4'); o[...,2]=1; o[on]=np.c_[N[:,0]*1.2,N[:,1]*1.2,N[:,2]]; o[...,0]-=gx*o[...,2]; o[...,1]+=gy*o[...,2]; o/=np.linalg.norm(o,axis=2,keepdims=True); o[~on]=spread(o,on,16)[~on]
im=np.zeros((S,S,3),'f4'); im[on]=np.clip(c,0,1)**(1/2.2); im=spread(im,on,16)
Image.fromarray((np.clip(im,0,1)*255).astype('u1')).save(out+'.png',compress_level=3); Image.fromarray(((o*.5+.5).clip(0,1)*255).astype('u1')).save(out+'_N.png',compress_level=3); print(out,len(A3),'pieces',m.min(),m.max())
