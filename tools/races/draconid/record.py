"""The draconids as race files: one record a body, its sheets, and a rigged model (rig.py makes the GLB of it). python3 record.py m|f <folder>
kin_draconid_<body>.npz  cm/100, on the pawn's own points (sparse: <name>_i, <name>_d): KinBody, KinHands, KinFeet, KinHead and Face_<unit>
                         corrections; eyes, teeth, tongue and its poses; parts_* = horns, crest, ear fins, brows, claws, back spikes, tail, each with its bone
T_KinDraconid_<body>_Masks.png  R a number of each scale's own, G how deep in a gap, B pale belly, A inside of nose and lids
T_KinDraconid_<body>_Normal.png; T_KinDraconid_<body>_<colouring>.jpg, and the same four for _Tail_"""
import os,sys; os.environ['KIN']='lizard'; HERE='/home/user/drac'; sex=sys.argv[1]; OUT=os.path.abspath(sys.argv[2]); PXS=int(sys.argv[3]) if len(sys.argv)>3 else 4096; LONGNAME='CreatorFemale' if sex=='f' else 'CreatorMale'; os.makedirs(OUT,exist_ok=True)
import numpy as np,time; t0=time.time(); say=lambda *a:print(sex,*a,round(time.time()-t0),'s',flush=True)
sys.path[:0]=[HERE]; os.chdir(HERE+'/liz')
import figure; from figure import *; from hide import *
from lib import faces as polys
from sculpt import *
from lizard import carry,moved,SHARE,over_eye,hinge,within,raster,spread
import head_only,mouth
G0=sculpt(design(LONGNAME),LONGNAME); J=carry(G0); D=G0['D']; c=G0['c']; near=G0['near']; Y0=over_eye(G0,G0['Y']); G0['Y']=Y0; K=list(D['body_keys']); FACE={}
for k in K:
    if k.startswith('Face_AK_'):
        d=D['body_d'][K.index(k)]*100.; FACE[k[8:]]=((over_eye(G0,Y0+moved(G0,J,{k[8:]:SHARE.get(k[8:],1.)}))-Y0)-d)*near[:,None]
te=mouth.whole(G0,sex); from tongue import tongue,JAW; to=tongue(G0,te,LONGNAME); h=hinge(G0,1.); say('faces',len(FACE))
os.chdir(HERE)
Bd,S,G,Pb,P,N,cc,tips,dF,dH=shape(sex); V=Bd.p*100; L=G['lift']; w=(G['Y']-G['V']); 
out=dict(body=D['body_co'],c=c,lift=L/100,size=np.array([(k,str(v)) for k,v in S['S'].items()]),arm=LONG[sex]['upperarm_l'],race=13)
def sparse(name,d,least=2e-5): i=np.where(np.abs(d).max(1)>least)[0]; out[name+'_i']=i.astype('i4'); out[name+'_d']=d[i].astype('f4')
hd=(G['Y']-G['V'])*head_only.held(D['body_co'],c)[:,None]; sparse('KinHead',hd/100); sparse('KinHands',dH/100); sparse('KinFeet',dF/100); sparse('KinBody',(P-V-hd-dH-dF)/100)
for k,d in FACE.items():
    if np.abs(d).max()>.02: sparse('Face_'+k,d/100,1e-4)
out['faces']=np.array([k for k in FACE if 'Face_%s_i'%k in out]); _k=L; out.update(corner=(G0['corner']+_k),ny=G0['ny']+_k[1],nz=G0['nz']+_k[2],eyes=D['eyes_co'],eyes_d=((G0['ye']+L)/100+c-D['eyes_co']).astype('f4'))
q=np.vstack([t['p'] for t in te]); o=np.cumsum([0]+[len(t['p']) for t in te]); low=np.concatenate([np.full(len(t['p']),t['low']) for t in te]); out.update(teeth=((q+L)/100+c).astype('f4'),teeth_t=np.vstack([t['f']+a for t,a in zip(te,o)]).astype('i4'),teeth_low=low,teeth_c=np.vstack([t['c'] for t in te]).astype('f4'),teeth_open=(np.where(low[:,None],h(q)-q,0)/100).astype('f4'))
out.update(tongue=((to['p']+L)/100+c).astype('f4'),tongue_f=np.array([f for f in to['f'] if len(f)==4]),tongue_c=to['c'].astype('f4'),tongue_open=(to['open']/100).astype('f4'),tongue_Side=(to['side']/100).astype('f4'),**{'tongue_'+k:((to['poses'][k]-to['p']-j*to['open'])/100).astype('f4') for k,j in JAW.items()})
# ---- the hard parts, in the body's own cm
NG=vnorm(G['Y'],G['T']); prt=parts.horns(sex,L)+parts.crest(sex,G,NG)+parts.ears(sex,G,NG)
for p in prt: p['p']=p['p']-cc; p['bone']='head'
prt+=claws_of(tips); B={b:p*100 for b,p in Bd.B.items()}; g=list(D['body_g']); bs=back_spikes(Bd,V,P,N,B,sex)
for p in bs: p['bone']=main_of(g[int(D['body_w'][p['on']].argmax())])
prt+=bs
# ---- the tail, laid straight along its bones
px=np.array(parts.TAIL[sex]['px'],float)/SH[sex]['S']*100; ln=np.linalg.norm(np.diff(px,axis=0),axis=1).sum(); J1=B['tail_01']*[0,1,1]; J7=(B['tail_07'])*[0,1,1]; dr=unit(J7-J1)
yz=np.array([J1+dr*ln*a for a in np.linspace(0,1,9)]); CL=line(np.vstack([J1+[0,-11.,-1.5],yz]),420); nt=len(parts.TAIL[sex]['r']); RR=np.interp(np.linspace(0,1,420),np.r_[0,(np.arange(nt)+1)/nt],np.r_[parts.TAIL[sex]['r'][0]*.5,parts.TAIL[sex]['r']]); joints=yz[:8]; out.update(tail_len=ln/100,tail_bones=(joints/100).astype('f4'))
tp=tailparts(sex,CL,RR,COL['red'],k=.42,M=44); tb=tp[0]
for p in tp[1:]: p['bone']='tail'; prt.append(p)
kinds=['horn','spike','web','fin','rib','ridge','claw','tooth']; o=0; A={k:[] for k in('p','t','kind','al','ac','f','bone','id')}
for i,p in enumerate(prt):
    n=len(p['p']); A['p'].append(p['p']/100); A['t'].append(p['t']+o); A['kind'].append(np.full(n,kinds.index(p['kind']))); A['al'].append(p['al']); A['ac'].append(p['ac']); A['f'].append(p['f'] if 'f' in p else np.zeros(n)); A['bone']+=[p['bone']]*n; A['id'].append(np.full(n,i)); o+=n
out.update(parts_kinds=np.array(kinds),parts_bone=np.array(A.pop('bone')),**{'parts_'+k:np.concatenate(v).astype('i4' if k in('t','kind','id') else 'f4') for k,v in A.items()})
# sliders of their own (-1 to 1): how large the hard parts are; faces use the kin's fourteen (mh_kin_faces.py)
pp=out['parts_p']*100; SL={k:np.zeros_like(pp) for k in('HornLength','HornThick','Crest','EarFins','BackSpikes')}; o=0
for p in prt:
    n=len(p['p']); i=slice(o,o+n); q=pp[i]; k=p['kind']; al=np.asarray(p['al'],float); up=p['p']; top_=up[:,2].max()-up[:,2].min()
    if k=='horn' and p['bone']=='head':      # out along itself from where it leaves the skull; the root stays put
        ring=q.reshape(150,-1,3).mean(1); mid=np.repeat(ring,n//150,0); st=np.diff(ring,axis=0); ru=ss(.12,.3,np.linspace(0,1,149)); SL['HornLength'][i]=.35*np.repeat(np.vstack([[0,0,0],np.cumsum(st*ru[:,None],0)]),n//150,0); SL['HornThick'][i]=.28*(q-mid)
    elif k in('spike','web','fin','rib') and p['bone']=='head':
        ear=np.abs(q[:,0]).max()>8.4 and q[:,1].max()>-90 and (k in('rib','web')) and np.abs(q[:,0]).min()>5; root=q[al<=al.min()+.08].mean(0) if not ear else None
        if ear: SL['EarFins'][i]=.30*(q-q[np.abs(q[:,0]).argmin()])
        else: SL['Crest'][i]=(.40*al)[:,None]*(q-q[al<.15].mean(0)) if k=='spike' else .34*al[:,None]*(q-np.array([q[:,0].mean(),q[:,1].mean(),q[:,2].min()]))*[.4,.6,1]
    elif k=='spike': SL['BackSpikes'][i]=.45*(q-q[al<.15].mean(0))*al[:,None]
    o+=n
out.update({'slide_'+k:(v/100).astype('f4') for k,v in SL.items()})
import browform; sparse('BodySlide_Brows',(browform.brow(Bd,P/100,G,cc,sex)-P/100)*.35)      # the brow is part of the head's own skin
M=44; ns=tb['ns']; a=np.arange(ns)[:,None]; j=np.arange(M+1)[None]; P0=tb['Pf'].reshape(ns,M,3)[:,np.r_[0:M,0]].reshape(-1,3)
F=np.array([(i*(M+1)+j,i*(M+1)+j+1,(i+1)*(M+1)+j+1,(i+1)*(M+1)+j) for i in range(ns-1) for j in range(M)]); out.update(tail=(P0/100).astype('f4'),tail_f=F,tail_uv=np.c_[np.tile(np.arange(M+1)/M,ns),np.repeat(tb['s']/tb['s'][-1],M+1)].astype('f4'))
np.savez_compressed(f'{OUT}/kin_draconid_{LONGNAME}.npz',**out); say('record',o,'part points')
if PXS<16: sys.exit()
# ---- sheets
def save(im,name,q=None): Image.fromarray((np.clip(im,0,1)*255+.5).astype('u1')).save(f'{OUT}/{name}',**(dict(quality=92) if name.endswith('jpg') else dict(compress_level=4)))
srgb=lambda x:np.where(x<.0031308,x*12.92,1.055*np.clip(x,0,None)**(1/2.4)-.055)
from PIL import Image
def sheets(tag,f,on,shape,nrm,fill=True):
    im=np.zeros(shape+(4,),'f4'); im[on]=np.c_[f['num'],f['gap'],f['pale'],np.maximum(f['ins'],f['nos'])]; save(spread(im,on.copy()) if fill else im,f'T_KinDraconid_{LONGNAME}{tag}_Masks.png')
    for cn in COL:
        col,ro=paint(f,COL[cn]); im=np.zeros(shape+(3,),'f4'); im[on]=srgb(col); save(spread(im,on.copy()) if fill else im,f'T_KinDraconid_{LONGNAME}{tag}_{cn}.jpg')
    im=np.zeros(shape+(3,),'f4'); im[on]=ro[:,None]*[0,1,0]+[1,0,0]; save(spread(im,on.copy()) if fill else im,f'T_KinDraconid_{LONGNAME}{tag}_Rough.jpg'); im=np.full(shape+(3,),.5,'f4'); im[...,2]=1; im[on]=nrm*.5+.5; save(spread(im,on.copy()) if fill else im,f'T_KinDraconid_{LONGNAME}{tag}_Normal.png')
H=Hide(sex,G,P,N,Bd.T,D); uv=D['body_uv'].astype(float); tr,own,Bc=raster(uv,D['body_ls'],PXS); on=own>=0; k=own[on]; tv=D['body_lv'][tr]; H.T=tv; b=Bc[on]; Q=(P[tv[k]]*b[...,None]).sum(1); NQ=unit((N[tv[k]]*b[...,None]).sum(1)); f=None; say('texels',len(k))
for i in range(0,len(k),1500000):
    s_=slice(i,i+1500000); z=H.field(Q[s_],NQ[s_],k[s_],b[s_]); f={q:[v] for q,v in z.items()} if f is None else {q:f[q]+[z[q]] for q in f}
f={q:np.concatenate(v) for q,v in f.items()}; say('field')
hm=np.zeros((PXS,PXS),'f4'); hm[on]=f['h']; hm=spread(hm,on.copy(),3); Image.fromarray((np.clip((hm[::2,::2]+.5)/2.,0,1)*65535).astype('u2')).save(f'{OUT}/T_KinDraconid_{LONGNAME}_Height.png')      # cm = value*2-.5
Pt=P[tv]; qv=uv[tr]; e1,e2=Pt[:,1]-Pt[:,0],Pt[:,2]-Pt[:,0]; u1,u2=qv[:,1]-qv[:,0],qv[:,2]-qv[:,0]; det=u1[:,0]*u2[:,1]-u2[:,0]*u1[:,1]; det=np.where(np.abs(det)<1e-12,1e-12,det)[:,None]; tu=np.linalg.norm((e1*u2[:,1:]-e2*u1[:,1:])/det,axis=1)/PXS; tw=np.linalg.norm((e2*u1[:,:1]-e1*u2[:,:1])/det,axis=1)/PXS      # cm a texel
same=lambda sh,ax:(np.roll(own,sh,ax)>=0)[on]; gx=(np.roll(hm,-1,1)-np.roll(hm,1,1))[on]/2/np.maximum(tu[k],.004); gy=(np.roll(hm,1,0)-np.roll(hm,-1,0))[on]/2/np.maximum(tw[k],.004); gx*=same(1,1)&same(-1,1); gy*=same(1,0)&same(-1,0); nrm=unit(np.c_[-np.clip(gx,-2.5,2.5),-np.clip(gy,-2.5,2.5),np.ones(len(gx))]); np.save(f'{OUT}/height_{sex}.npy',f['h'].astype('f2')) if 0 else None
sheets('',f,on,(PXS,PXS),nrm); say('body sheets')
tq=tailparts(sex,CL,RR,COL['red'],k=2048/420/.945,M=1024)[0]; ns=tq['ns']; f=tq['f']; h_=f['h'].reshape(ns,1024); q=tq['Pf'].reshape(ns,1024,3); du=np.linalg.norm(np.roll(q,-1,1)-q,axis=2); dv=np.linalg.norm(np.gradient(q,axis=0),axis=2); gx=(np.roll(h_,-1,1)-np.roll(h_,1,1))/2/np.maximum(du,1e-3); gy=np.gradient(h_,axis=0)/np.maximum(dv,1e-3); nrm=unit(np.dstack([-gx,-gy,np.ones_like(gx)]))[::-1].reshape(-1,3)      # v runs up the sheet
f={a:np.asarray(v).reshape(ns,1024)[::-1].ravel() for a,v in f.items()}; on=np.ones((ns,1024),bool); sheets('_Tail',f,on,(ns,1024),nrm,False); say('done')
