import sys,os,numpy as np; sys.path.insert(0,'/home/user/rim3d/tools/makehuman')
import lab as L, eye_pieces as EP, mh_eyes as ME
from scipy.spatial import cKDTree
def hit(p,tri,x,z):
    a,b,c=(p[tri[:,i]] for i in range(3)); d=(b[:,0]-a[:,0])*(c[:,2]-a[:,2])-(c[:,0]-a[:,0])*(b[:,2]-a[:,2]); d=np.where(abs(d)<1e-14,1e9,d)
    u=((x-a[:,0])*(c[:,2]-a[:,2])-(c[:,0]-a[:,0])*(z-a[:,2]))/d; v=((b[:,0]-a[:,0])*(z-a[:,2])-(x-a[:,0])*(b[:,2]-a[:,2]))/d; ok=(u>=0)&(v>=0)&(u+v<=1); y=(a+u[:,None]*(b-a)+v[:,None]*(c-a))[:,1][ok]; return y
from importlib import import_module
def main(n):
    P=np.load(f'face_{n}.npy') if n!='plain' else L.base(os.environ.get('SEX','f')); H=L.H; F=np.array([f for f in H.faces if max(f)<13380]); T=np.r_[F[:,:3],F[:,[0,2,3]]]
    B=np.array([f for f in H.faces if 14598<=min(f) and max(f)<=14669]) if any(14598<=min(f)<=14669 for f in H.faces) else None
    c,R=ME.ball(P,1)
    for f in(.02,.06,.1,.15,.2,.26,.3,None,.7,.74,.8,.85,.9,.94,.98):
        if f is None: print('--'); continue
        def sp(line):
            w=P[line]; at=np.r_[0,np.cumsum(np.linalg.norm(np.diff(w,axis=0),axis=1))]; return np.array([np.interp(f*at[-1],at,w[:,k]) for k in range(3)])
        u,l=sp(EP.UPPER),sp(EP.LOWER); o=[]
        for v in(.25,.5,.75):
            q=u*(1-v)+l*v; y=hit(P,T,q[0],q[2]); y=y[(y>q[1]-.0005)&(y<q[1]+.02)]; r2=R*R-(q[0]-c[0])**2-(q[2]-c[2])**2; b=(c[1]-np.sqrt(r2)-q[1])*1e3 if r2>0 else 99; o.append((round(float((y.min()-q[1])*1e3),1) if len(y) else None,round(float(b),1)))
        print(f,'skin,ball mm behind',o)
if __name__=='__main__':
    for n in sys.argv[1:]: print(n); main(n)
