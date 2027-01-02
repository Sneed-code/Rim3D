"""close-ups of chosen spots, skin cut fine only there: python3 close.py m|f out.jpg [spot ...]   (chest arm hand foot face side back thigh tailroot)"""
import sys,time,figure,rend,numpy as np,parts; from figure import *; from PIL import Image
sex,out=sys.argv[1:3]; t0=time.time(); SP=sys.argv[3:] or ['face','side','chest','arm','hand','foot','thigh','back']
Bd,K,G,Pb,P,N,cc,tips,_,_=shape(sex,.0); D=Bd.D; V=Bd.p*100; B={b:p*100 for b,p in Bd.B.items()}; H=Hide(sex,G,P,N,Bd.T,D); C=COL['red' if sex=='m' else 'blue']
q,Am=Bd.pose(Pb,curl(Bd,turns(Bd,STAND[sex])),K['S'],long=LONG[sex]); Mh=bone_mats(Bd); rig=lambda p,b:p/100@Mh[b][0].T+Mh[b][1]; z0=q[:,2].min(); J=lambda b:Mh[b][0]@(Bd.B[b])+Mh[b][1]; h0=rig((G['lift']+np.array([0,0.,-2.]))[None]-cc,'head')[0]
NG=vnorm(G['Y'],G['T']); prt=[]; hs=lambda p:p-cc
for p in parts.horns(sex,G['lift'])+parts.crest(sex,G,NG)+parts.ears(sex,G,NG)+eyes(G)+teeth(G,sex,lift=G['lift']): p['q']=rig(hs(p['p']),'head'); prt.append(p)
for p in claws_of(tips): p['q']=rig(p['p'],p['bone']); prt.append(p)
for p in back_spikes(Bd,V,P,N,B,sex)+(skinparts(Bd,V,P,N,B,sex,H) if 'skinparts' in globals() else []):
    if 'on' in p and np.ndim(p['on'])==0: i=p['on']; p['q']=p['p']/100@Am[i].T+(q[i]-Am[i]@Pb[i])
    else: p['q']=poseW(Bd,p['p']/100,p['W'])
    prt.append(p)
L=[dress(p,C,sex) for p in prt]; pq_=q[ARMS(Bd)<.3]; hz=Bd.M['thigh_l'][2][2]; L.append(wrapcloth(pq_,hz,.045 if sex=='m' else .055,.23 if sex=='m' else .19))      # always dressed
if sex=='f': cz=q[Bd.grp('breast')>.5]; cz=cz[cz[:,1]<cz[:,1].min()+.03,2].mean(); L.append(wrapcloth(pq_,hz,.075,.085,nz=50,chest=cz))
mid=(J('spine_03')+J('spine_02'))/2; fl=(J('foot_l')+J('ball_l'))/2
SPOT=dict(heel=(J('foot_l')+[0,0.02,.0],160,8,.40,6),neck=(h0+[.08,0,-.2],20,2,.55,6),tail=(h0*0,0,0,1,0),fold=(mid+[.11,-.1,.08],8,0,.24,6),face=(h0+[0,-.05,.02],0,2,.48,6),side=(h0+[0,-.02,.03],82,2,.52,6),chest=(mid+[0,-.1,.06],0,2,.62,6),arm=(J('lowerarm_l')+[.0,0,.06],25,3,.50,6),hand=(J('hand_l')+[0,-.02,-.10],70,3,.36,6),foot=(fl+[0,-.02,.03],20,16,.46,6),thigh=(J('calf_l')+[0,0,-.02],35,3,.52,6),back=(mid+[0,.1,.1],180,2,.75,6))
im=[]; pq=q[Bd.T].mean(1)
for s in SP:
    at,y,pi,w,lv=SPOT[s]; rs_=600; a=np.radians(y); r=np.array([np.cos(a),np.sin(a),0]); d=np.array([np.sin(a),-np.cos(a),0]); v=pq-at; fn=vnorm(q,Bd.T)[Bd.T].mean(1); k=(np.abs(v@r)<.62*w)&(np.abs(v[:,2])<.66*w)&(fn@d>-.35); A=[]; k&=np.abs(v@d)<(.45 if s in('foot','hand') else 9)
    t3=P[Bd.T]; ed=np.max([np.linalg.norm(t3[:,i]-t3[:,i-1],axis=1) for i in range(3)],0); lvl=np.where(k,np.clip(np.ceil(np.log2(ed/(w*100/600*1.9))),1,6),0).astype(int)
    for lv_ in np.unique(lvl):
        kk=lvl==lv_; X,NX,tr,ti,bb=rend.refine(P,N,Bd.T[kk],levels=int(lv_)); idx=np.where(kk)[0][ti]; f=H.field(X,NX,idx,bb); ck,ro=paint(f,C); Wx=(Bd.W[Bd.T[idx]]*bb[...,None]).sum(1); A.append((poseW(Bd,(X+NX*f['h'][:,None])/100,Wx),tr,ck,ro))
    n=0;PP=[];TT=[];CC=[];RR=[]
    for a_,b,c,r_ in A+L: PP.append(a_);TT.append(b+n);CC.append(c);RR.append(r_);n+=len(a_)
    im.append(rend.render(np.vstack(PP),np.vstack(TT),np.vstack(CC),np.concatenate(RR),at,y,pi,w,(600,600),ao=14,sun=5,ground=z0,bg=(.42,.42,.43))); print(s,k.sum(),n,round(time.time()-t0),flush=True)
import pickle; pickle.dump(im,open(out+'.pkl','wb')); sys.exit()
while len(im)%4: im.append(im[0]*0)
Image.fromarray(np.vstack([np.hstack(im[i:i+4]) for i in range(0,len(im),4)])).save(out,quality=92)
