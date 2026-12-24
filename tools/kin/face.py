"""Carries the pawn's own face movements over to the kin's head, and gives it an animal's teeth."""
from design import *
def jac(V,Y,A,near,smooth=6):
    """how the shape change turns and stretches things round each point"""
    i=np.where(near)[0]; A2=((A[i]@A)>0).tocsr(); T0=None; J=np.tile(np.eye(3),(len(V),1,1))
    r,c=A2.nonzero(); a=V[c]-V[i[r]]; b=Y[c]-Y[i[r]]; w=1/np.maximum((a*a).sum(1),1e-4)
    AA=np.zeros((len(i),3,3)); BA=np.zeros((len(i),3,3)); np.add.at(AA,r,w[:,None,None]*a[:,:,None]*a[:,None,:]); np.add.at(BA,r,w[:,None,None]*b[:,:,None]*a[:,None,:])
    # what the skin itself can't tell (across it) follows its stretch along it
    U,s,Vt=np.linalg.svd(BA@np.linalg.inv(AA+np.eye(3)*.02*np.trace(AA,axis1=1,axis2=2)[:,None,None])); s=np.clip(s,.35,2.2); J[i]=np.einsum('nij,nj,njk->nik',U,s,Vt)
    W=sp.diags(1/np.maximum(np.asarray(A.sum(1)).ravel(),1))@A; Jf=J.reshape(-1,9)
    for _ in range(smooth): Jf=.4*Jf+.6*(W@Jf)
    return Jf.reshape(-1,3,3)
def carry(G):
    V,Y,A,near=G['V'],G['Y'],G['A'],G['near']; J=jac(V,Y,A,near)
    x=V[:,0]; q=ss(1.75,1.25,G['er'])[:,None,None]; E=G['E']; o=np.zeros((1,3)); R=np.stack([E(o+e_)[0]-E(o)[0] for e_ in np.eye(3)],1); M=np.diag([-1.,1,1]); Rm=M@R@M
    J=J*(1-q)+q*np.where(x[:,None,None]>=0,R,Rm)
    ear=G['ear']; J[ear]=0
    return J
def hinge(G,v):
    D=G['D']; T0=(D['teeth_co']-G['c'])*100; K=list(D['teeth_keys']); jo=D['teeth_d'][K.index('Face_AK_jawOpen')]*100; low=np.linalg.norm(jo,axis=1)>.6*np.linalg.norm(jo,axis=1).max()
    a=T0[low]; b=a+jo[low]*v; ca,cb=a.mean(0),b.mean(0); U,s,Vt=np.linalg.svd((a-ca).T@(b-cb)); R=(U@np.diag([1,1,np.linalg.det(U@Vt)])@Vt).T
    return lambda q:(q-ca)@R.T+cb
def moved(G,J,mix,part='body'):
    if part=='body' and mix.get('jawOpen'):
        # the jaw swings on its hinge, further out on a longer muzzle; the skin's own give comes on top
        m2=dict(mix); v=m2.pop('jawOpen'); V,Y=G['V'],G['Y']; d=G['D']['body_d'][list(G['D']['body_keys']).index('Face_AK_jawOpen')]*100.*v; h=hinge(G,v); r=h(V)-V; w=np.clip((d*r).sum(1)/np.maximum((r*r).sum(1),1e-6),0,1.05)*G['near']
        Yb=Y; r2=h(Yb)-Yb; return w[:,None]*r2+np.einsum('nij,nj->ni',J,d-w[:,None]*r)+(moved(G,J,m2) if m2 else 0)
    D=G['D']; K=list(D[part+'_keys']); d=sum(D[part+'_d'][K.index('Face_AK_'+k)]*100.*v for k,v in mix.items())
    return np.einsum('nij,nj->ni',J,d)
def teeth(G):
    """The leopard's own teeth, gums and tongue, moved with the muzzle; lower ones ride the pawn's jaw."""
    if KIN!='panther':
        F=G['Xfull']; Y=G['Y']; vis=G['vis']; V=G['V']; k=np.where(G['near']&(vis>.2)&(V[:,1]<3.5)&(V[:,2]<-2.5)&(V[:,2]>-10)&(G['er']>1.8)&(np.abs(V[:,0])<4.5))[0][::3]; f=tps(F[k],Y[k],.05); Z=np.load(KIN+'teeth.npz'); from PIL import Image; im=np.asarray(Image.open('dog_Image_0.png').convert('RGB'))/255.; out=[]
        for i in range(3):
            uv=Z['uv%d'%i] if KIN=='wolf' else np.zeros((1,2)); c=Z['c%d'%i] if KIN=='fox' else im[np.clip(((1-uv[:,1]%1)*1023).astype(int),0,1023),np.clip((uv[:,0]%1*1023).astype(int),0,1023)]**2.2; low=Z['low%d'%i].mean()>.5
            out.append(dict(p=f(Z['p%d'%i])*[.86,1,1]+[0,.35,.12 if not low else .10],f=Z['t%d'%i],low=low,kind=('tooth','tooth','tongue')[i],c=c))
        return out
    import sys; sys.argv=['x','-11']; ns={}; exec(open('leon.py').read().split("if __name__")[0],ns); p=ns['p']*100; t=ns['t']; tl=ns['tl']
    F=G['Xfull']; Y=G['Y']; vis=np.load('vis_%d.npy'%len(Y)); V=G['V']; k=np.where(G['near']&(vis>.2)&(V[:,1]<3.5)&(V[:,2]<-2.5)&(V[:,2]>-10)&(G['er']>1.8)&(np.abs(V[:,0])<4.5))[0][::3]
    f=tps(F[k],Y[k],.05); up=[21]+[22,24,25,27,28,31]; out=[]
    parts=[c for c in np.unique(tl) if c in(20,21) or 22<=c<=53]
    cen={c:p[t[tl==c]].reshape(-1,3) for c in parts}
    for c in parts:
        q=t[tl==c]; u,inv=np.unique(q,return_inverse=True); P=p[u]; low=ns['jw'][u].mean()>.5; kind='tongue' if c==31 else 'gum' if c in(20,21) else 'tooth'
        if np.abs(P).max()>14: continue   # its claws are among the same parts
        out.append(dict(p=f(P*[1,1,1])*[.86,1,1]+[0,.30,.12 if not low else .02],f=inv.reshape(-1,3),low=low,kind=kind))
    return out
def jawmove(G,J,mix):
    """the lower teeth's rigid move for a mix, from the pawn's own lower teeth"""
    D=G['D']; T0=(D['teeth_co']-G['c'])*100; d=moved(G,np.tile(np.eye(3),(len(T0),1,1)),mix,'teeth'); K=list(D['teeth_keys']); jo=D['teeth_d'][K.index('Face_AK_jawOpen')]*100; low=np.linalg.norm(jo,axis=1)>.6*np.linalg.norm(jo,axis=1).max()
    a=T0[low]; b=a+d[low]; ca,cb=a.mean(0),b.mean(0); U,s,Vt=np.linalg.svd((a-ca).T@(b-cb)); R=(U@np.diag([1,1,np.linalg.det(U@Vt)])@Vt).T
    return lambda q:(q-ca)@R.T+cb

# How much of each of the pawn's face movements an animal's face makes: its lips are thin and tight along the teeth, so they can't be
# pushed out, rolled or stretched like ours (they fold and peel off the gums); its round eyes are wide already; its brows and mouth corners say more, or sad looks cross.
SHARE=dict(mouthPucker=.22,mouthFunnel=.25,mouthStretchLeft=.45,mouthStretchRight=.45,mouthLowerDownLeft=.45,mouthLowerDownRight=.45,mouthUpperUpLeft=.75,mouthUpperUpRight=.75,
 mouthShrugUpper=.35,mouthShrugLower=.45,mouthRollUpper=.35,mouthRollLower=.35,mouthPressLeft=.6,mouthPressRight=.6,mouthLeft=.4,mouthRight=.4,mouthSmileLeft=.85,mouthSmileRight=.85,cheekPuff=.5,
 jawForward=.3,jawLeft=.5,jawRight=.5,browInnerUp=1.5,eyeWideLeft=.65,eyeWideRight=.65,mouthFrownLeft=1.35,mouthFrownRight=1.35)
REST=dict(eyeBlinkLeft=.09,eyeBlinkRight=.09,eyeSquintLeft=.15,eyeSquintRight=.15) if KIN=='wolf' else dict(eyeBlinkLeft=.05,eyeBlinkRight=.05,eyeSquintLeft=.12,eyeSquintRight=.12) if KIN=='fox' else {}   # a wolf's lids at rest: narrower than the pawn's
def settle(G):
    "the resting face, and what is left of each unit from there"
    if REST: G['Y']=G['Y']+moved(G,carry(G),REST)
    return G
