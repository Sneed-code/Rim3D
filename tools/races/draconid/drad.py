"""The draconids' heads: the lizard-kin's way of laying the pawn's head on a scanned agama (lizd.py), with the scan first
drawn out to the measures of sneed's reference sheet: deep blunt muzzle, raised brow, broad jaws, high crown, smiling mouth line."""
import os; os.environ['KIN']='lizard'
import lizd,numpy as np; from lizd import *
# scan point (cm from between the eyes) -> where the sheet has it, the man's
TO=[((0,-5.65,-3.6),(0,-12.,-6.2)),((0,-5.2,-2.9),(0,-11.3,-4.2)),((0,-3.9,-1.2),(0,-8.,-2.2)),((0,-2.7,.3),(0,-4.6,.6)),((0,-1.4,1.9),(0,-2.,2.8)),((0,.4,2.6),(0,1.5,4.8)),((0,3.2,3.4),(0,5.5,6.6)),((0,6.5,4.1),(0,10.,7.6)),((0,10,4.),(0,13.5,7.2)),((0,12.4,2.8),(0,16.,5.)),
((0,-5.15,-4.75),(0,-11.6,-8.6)),((0,-5.1,-4.85),(0,-11.55,-8.72)),((0,-4.95,-5.2),(0,-11.2,-9.6)),((0,-4.5,-5.6),(0,-10.2,-10.9)),((0,-3.6,-5.95),(0,-8.5,-11.5)),((0,-1.5,-6.05),(0,-4.,-11.3)),((0,2.5,-6.05),(0,2.5,-10.8)),
((5.3,2.0,-3.6),(7.6,2.2,-5.2)),((2.9,-3.1,-4.65),(5.0,-7.,-7.6)),((2.8,-3.0,-4.85),(4.95,-6.95,-7.8)),((1.8,-4.4,-3.9),(3.6,-10.2,-6.8)),((1.15,-5.2,-3.7),(2.3,-11.5,-6.4)),((1.8,-4.1,-2.7),(3.0,-9.5,-4.3)),((3.2,-2.4,-4.0),(5.3,-5.8,-6.2)),((2.7,-2.6,-5.6),(4.7,-7.2,-10.2)),
((1.8,-1.9,1.1),(2.7,-3.2,1.8)),((4.0,-.7,2.1),(5.7,-1.7,2.9)),((4.7,.8,2.6),(7.0,1.2,3.6)),((3.1,-.6,0),(5.0,-.6,0)),((5.8,2.4,-1.4),(8.2,3.4,-1.6)),((5.9,3.4,-4.1),(9.0,4.8,-5.2)),((5.,3.6,2.4),(8.,5.,4.2)),((7.2,7.4,-2.6),(10.,9.,-3.2)),((5.,5.,-5.6),(7.6,5.,-9.)),((4.4,11.3,1.6),(7.,14.,3.4))]
def table(sex):
    T=np.array(TO,float); a,b=T[:,0],T[:,1].copy()
    if sex=='CreatorFemale': b*=[.93,.97,.95]; b[:,2]+=.10*np.clip(-b[:,1]-4,0,8)*.5
    return a,b
lizd.STY={'CreatorFemale':dict(muzzle=1.45,wide=1.22,tall=1.25,eye=1.10,emv=(1.55,.05,.05),yaw=27,neck=.30,nape=1.6,dew=.0,jaw=0.,lids=1.25),
          'CreatorMale':dict(muzzle=1.5,wide=1.3,tall=1.35,eye=1.06,emv=(1.9,.05,0.),yaw=27,neck=.55,nape=2.6,dew=.0,jaw=0.,lids=1.25)}
for k in lizd.STY: lizd.STY[k]['sex']=k
def worn(q,S):
    q=np.asarray(q,float); a,b=table(S['sex']); o=a[:,0]>1e-6; m=np.array([-1,1,1]); far=np.array([(x,y,z) for x in(-14,14) for y in(-9,22) for z in(-14,12)],float)
    k=1.55; A=np.vstack([a,a[o]*m,far]); B=np.vstack([b,b[o]*m,far*k]); f=tps(A,B,-.02); return np.concatenate([f(x) for x in np.array_split(q,max(len(q)//20000,1))])
lizd.worn=worn
def design(sex,**o): return lizd.design(sex,**o)
if __name__=='__main__':
    import sys
    for s in sys.argv[1:] or('CreatorFemale','CreatorMale'): G=design(s); qclay.sheet(look(G,s,res=420,w=40),6,f'dra_{s}.jpg')
