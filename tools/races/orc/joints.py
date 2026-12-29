"""Where a fitted body's joints are: each goes with the ring of skin round it (shift, size and turn of that ring), not with the points it had before the fit."""
import numpy as np,lab as L
S=L.S
def moved(B,P,j,r=None):
    "a joint's move: from the skin all round it, by direction, so that a bulge on one side doesn't pull it"
    c=B[L.H.joint_verts[j]].mean(0); b=j.split('_l')[0].split('_r')[0] if j[-2:] in('_l','_r') else j; par=L.par[j]; use=(L.W[:S][:,[L.BN.index(x) for x in {j,par} if x in L.BN]].sum(1)>.6)
    d=np.linalg.norm(B[:S]-c,axis=1); r=r or np.sort(d[use])[min(60,use.sum()-1)]*1.25; i=np.nonzero(use&(d<r))[0]
    # the slab across the limb at the joint
    kid=[x for x in L.BN if L.par[x]==j and x in L.H.joint_verts]; ax=(B[L.H.joint_verts[kid[0]]].mean(0)-c) if kid else c-B[L.H.joint_verts[par]].mean(0); ax/=np.linalg.norm(ax); v=B[i]-c; h=v@ax; q=v-h[:,None]*ax; e1=np.cross(ax,[.3,.8,.5]); e1/=np.linalg.norm(e1); e2=np.cross(ax,e1); a=np.arctan2(q@e2,q@e1); bin_=((a+np.pi)/(2*np.pi)*12).astype(int)%12; w=np.exp(-(h/(.35*r))**2); D=(P-B)[i]; o=[]
    for k in range(12):
        m=bin_==k
        if m.any(): o.append((D[m]*w[m,None]).sum(0)/max(w[m].sum(),1e-9))
    return np.mean(o,0)
def fix(B,P):
    "P with its joints' points moved along"
    P=P.copy(); out={}
    for j,v in L.H.joint_verts.items():
        if j in('Root','root') or j not in L.BN: continue
        out[j]=moved(B,P,j)
    for j,d in out.items():
        if j[-2:] in('_l','_r'): o=out[j[:-1]+('r' if j[-1]=='l' else 'l')]*[-1,1,1]; d=(d+o)/2
        else: d=d*[0,1,1]
        P[L.H.joint_verts[j]]=B[L.H.joint_verts[j]]+d
    return P
if __name__=='__main__':
    import ref; s=ref.SEX; B=L.base(s); P=np.load('orc1.npy' if s=='m' else 'bodyf.npy'); Q=fix(B,P); a,b=L.joints(B),L.joints(Q)
    for j in('pelvis','spine_01','spine_03','neck_01','head','clavicle_l','upperarm_l','lowerarm_l','hand_l','middle_01_l','middle_03_l','thigh_l','calf_l','foot_l','ball_l'):
        if j in a: print(j,((b[j]-a[j])*100).round(1))
    ln=lambda q,x,y:np.linalg.norm(q[x]-q[y]); print('upper arm x',ln(b,'upperarm_l','lowerarm_l')/ln(a,'upperarm_l','lowerarm_l'),'lower',ln(b,'lowerarm_l','hand_l')/ln(a,'lowerarm_l','hand_l'),'hand',ln(b,'hand_l','middle_01_l')/ln(a,'hand_l','middle_01_l'),'fingers',ln(b,'middle_01_l','middle_03_l')/ln(a,'middle_01_l','middle_03_l'),'foot',ln(b,'foot_l','ball_l')/ln(a,'foot_l','ball_l'))
