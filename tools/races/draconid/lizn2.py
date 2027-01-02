"""The lizard's head for the lizard-kin: the bare scan of a living sling-tailed agama ("Model 59B - Sling tailed Agama - Mesh only" by
DigitalLife3D, CC BY 4.0), turned to face -y, scaled to the pawn's eyes and set straight by its own mirror picture.
Writes lizskin.npz (metres from the middle between the eyes). python3 lizn.py <59B as npz: p, t>"""
import sys,numpy as np
from scipy.spatial import cKDTree
EYES=((-0.0070786741088866845, 0.034177259999999994, 0.032268309999999994),(0.002939789025878936, 0.032477259999999994, 0.03556830999999999))
def head(src,pitch=0.):
    Z=np.load(src); p=Z['p'].astype(float); t=Z['t']; r,l=map(np.array,EYES); o=(l+r)/2; S=6.2/np.linalg.norm(l-r); d=np.linalg.norm(p-o,axis=1)*S
    f=o-p[(d>20)&(d<40)].mean(0); x=(l-r)/np.linalg.norm(l-r); y=-f+x*(x@f); y/=np.linalg.norm(y); z=np.cross(x,y); 
    if z[2]>0: x,z=-x,-z
    v=(p-o)@np.stack([x,y,z]).T*S; k=d<30; K=k[t].all(1); u,i=np.unique(t[K],return_inverse=True); v=v[u]; t=i.reshape(-1,3)
    # its own mirror picture laid over it: half the turn between the two sets it straight
    face=v[(v[:,1]<9)&(v[:,2]>-9)&(np.abs(v[:,0])<9)][::15]; T=cKDTree(face); R=np.eye(3); s=np.zeros(3)
    m=face*[-1,1,1]
    for _ in range(60): d_,j=T.query(m); w=d_<np.percentile(d_,75); a,b=m[w],face[j[w]]; ac,bc=a.mean(0),b.mean(0); U,_,Vt=np.linalg.svd((a-ac).T@(b-bc)); q=(U@np.diag([1,1,np.linalg.det(U@Vt)])@Vt).T; m=(m-ac)@q.T+bc
    n=(face*[-1,1,1]-face); 
    # the plane between each point and its picture
    mid=(face*[1,1,1]+0); P=m; e=P-mid; nn=np.linalg.svd(e-0,full_matrices=False)[2][0]; nn*=np.sign(nn[0]); c=((P+mid)/2).mean(0)
    x=nn; y=np.array([0,1.,0]); y-=x*(x@y); y/=np.linalg.norm(y); z=np.cross(x,y); v=(v-c)@np.stack([x,y,z]).T+c*[0,1,1]; print('turned by',np.degrees(np.arccos(x[0])).round(1),'deg; fit',np.median(d_).round(3),'cm')
    a=np.radians(pitch); v=np.c_[v[:,0],v[:,1]*np.cos(a)-v[:,2]*np.sin(a),v[:,1]*np.sin(a)+v[:,2]*np.cos(a)]
    return v,t
if __name__=='__main__':
    v,t=head(sys.argv[1],float(sys.argv[2]) if len(sys.argv)>2 else 0.); np.savez('lizskin.npz',p=v/100,t=t,eye=np.array([[.031,0,0],[-.031,0,0]]))
