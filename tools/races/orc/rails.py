"rails: chains of the head's own points laid on lines drawn from the pictures (enlarged crops' pixels)"
import numpy as np,lab as L,ref,solve as Q,json
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import dijkstra
S=L.S; p0=L.base('m')[:S]; F=L.H.faces; E=np.unique(np.sort(np.concatenate([F[:,[i,(i+1)%4]] for i in range(4)]),1),axis=0); E=E[E[:,0]!=E[:,1]]
LIPS=np.zeros(S,bool); LIPS[np.load('/home/user/rim3d/tools/makehuman/skin_rules_mesh.npz')['lips'].astype(int)]=1
def graph(cost): 
    w=np.linalg.norm(p0[E[:,0]]-p0[E[:,1]],axis=1)*cost[E].mean(1); return coo_matrix((np.r_[w,w],(np.r_[E[:,0],E[:,1]],np.r_[E[:,1],E[:,0]])),(S,S)).tocsr()
def path(a,b,cost=None):
    cost=np.ones(S) if cost is None else cost; d,pr=dijkstra(graph(cost),indices=a,return_predecessors=True); r=[b]
    while r[-1]!=a: r.append(pr[r[-1]])
    return np.array(r[::-1])
def along(c,t):
    c=np.array(c,float); # smooth through the points
    q=np.r_[[2*c[0]-c[1]],c,[2*c[-1]-c[-2]]]; o=[]
    for i in range(1,len(q)-2):
        for u in np.linspace(0,1,16,endpoint=i==len(q)-3): a,b,cc,d=q[i-1:i+3]; o.append(.5*(2*b+(cc-a)*u+(2*a-5*b+4*cc-d)*u*u+(3*b-a-3*cc+d)*u**3))
    o=np.array(o); s=np.r_[0,np.cumsum(np.linalg.norm(np.diff(o,axis=0),axis=1))]; return np.stack([np.interp(t*s[-1],s,o[:,k]) for k in range(o.shape[1])],1)
MID=np.where(abs(p0[:,0])<4e-4,1.,60.)
_d=lambda Y:np.interp(Y,[240,318,440,507,562,590,640,690,760,812,830,905],[-30,-28,-15,-7,0,10,5,10,20,34,38,40])   # the front picture's row minus the side picture's
def fromside(X,Y,hw=0): return np.array([hw/4/ref.SF,float(ref.sy(90+X/4.318)),(float(ref.sz(Y/4.32))+float(ref.fz((Y+_d(Y))/4)))/2])
_ys=np.linspace(200,950,400); _yf=_ys+_d(_ys)
def fromfront(hw,Y,X): return fromside(X,float(np.interp(Y,_yf,_ys)),hw)
CORNER=7129   # where the lips meet as seen from outside; 7302 lies deep in the cheek
def border(up):
    "the edge of the red of the lip, middle to corner"
    n=np.zeros(S); np.add.at(n,E[:,0],~LIPS[E[:,1]]); np.add.at(n,E[:,1],~LIPS[E[:,0]]); b=LIPS&(n>0)&(p0[:,1]<-.12)
    m=np.nonzero(b&(abs(p0[:,0])<4e-4))[0]; a=m[np.argmax(p0[m,2]) if up else np.argmin(p0[m,2])]; zc=p0[CORNER,2]; c=np.where(b&((p0[:,2]>zc-.0005) if up else (p0[:,2]<zc+.0012)),1,40.); return path(a,CORNER,c)
SIDE=[(('fore_hi','glab'),[(245,318),(225,352),(210,388),(200,415),(186,445),(178,470)]),(('glab','tip'),[(178,470),(173,490),(170,505),(163,520),(148,535),(130,553),(127,563)]),
 (('tip','subnas'),[(127,563),(129,576),(138,588),(157,594)]),(('subnas','up_low'),[(157,594),(148,606),(138,622),(128,640),(117,652),(114,662),(120,668)]),
 (('low_top','chin'),[(104,664),(96,668),(91,680),(95,697),(104,710),(107,722),(101,736),(98,755)]),(('chin','chin_un'),[(98,755),(101,775),(112,797),(132,812),(165,822),(205,826)]),(('chin_un','throat2'),[(205,826),(245,822),(277,826),(288,855),(306,885),(322,905)])]
def near(x,y,z): return int(np.linalg.norm(p0-np.array([x,y,z])/1000,axis=1).argmin())
def rails(ids,side=SIDE,front=None):
    c=np.where(LIPS,1,50.); o=[(path(ids[a],ids[b],MID),[fromside(*q) for q in t]) for (a,b),t in side]
    P=dict(brow=lambda:path(ids['rid_in'],ids['rid_out']),browtop=lambda:path(ids['rid_tin'],near(57,-133,838)),browlow=lambda:path(near(16,-155,830),near(50,-140,829)),low=lambda:path(ids['low_top'],7302,c),up=lambda:path(ids['up_low'],7302,c),lowedge=lambda:border(0),upedge=lambda:border(1))
    for k,t in (front or FRONT).items(): o.append((P[k](),[fromfront(*q) for q in t]))
    return o
FRONT=dict(brow=[(28,476,166),(60,470,156),(100,468,155),(140,466,170),(172,468,204)],browtop=[(26,430,184),(60,420,184),(100,420,188),(145,424,206),(195,436,244)],browlow=[(28,502,172),(60,498,163),(100,497,160),(140,500,176),(176,506,212)],
 low=[(0,674,104),(60,677,112),(100,687,135),(140,701,163),(172,716,188),(186,724,202)],up=[(0,672,120),(60,668,126),(100,679,142),(140,697,167),(172,714,190),(186,724,202)],
 lowedge=[(0,708,100),(60,711,112),(110,723,140),(155,741,172),(190,738,202)],upedge=[(0,652,121),(22,643,123),(60,654,131),(100,668,149),(145,690,172),(188,720,202)])
DROP={'mouth','line_side','up_side','low_side','rid_in','rid_mid','rid_out','rid_top','rid_tin'}
def rows(q,ids,w=1.5,**k):
    out=[]
    for v,t in rails(ids,**k):
        l=np.r_[0,np.cumsum(np.linalg.norm(np.diff(p0[v],axis=0),axis=1))]; g=along(t,l/l[-1])
        for i,a in zip(v,g):
            for A in range(3): out.append((i,np.eye(3)[A],(a-q[i])[A],w))
            if abs(p0[i,0])>4e-4:
                j=Q.MIR[i]; b=a*[-1,1,1]-q[j]
                for A in range(3): out.append((j,np.eye(3)[A],b[A],w))
    return out
