import numpy as np,lab as L,ref,solve as Q,head as h,body as Y,relief as R,headview as V,sys
S=L.S
def moved(P,d):
    P=P.copy(); P[:S]+=d; return P
def hands(P,k=1.14,puff=.0016):
    J=L.joints(P); P=P.copy(); n=Q.normals(P[:S]); w=np.clip(Y.hand,0,1); w=L.H.smooth(w,2)
    for s_ in('_l','_r'):
        o=(np.sign(P[:S,0])==(1 if s_=='_l' else -1)); m=(w*o)[:,None]; P[:S]+=m*((P[:S]-J['hand'+s_])*(k-1)+n*puff)
    return P
def make():
    P=Y.P0.copy()
    for n,(far,lap) in enumerate([(.10,40),(.08,30),(.07,20),(.05,12),(.04,8)]): P=moved(P,Y.stage(P,n,far,lap)[0])
    P=P+L.MR.shapes(L.H,'orc','m')['head']+L.MR.shapes(L.H,'imp','m')['ears']
    import json; ids=json.load(open('ids.json')); P=h.ear_piece(P,ids)
    for lap in(1.,.3): P,ids=h.fit(P,ids=ids,lap=lap)
    P=R.fair(P,R.temples(P),25); P,ids=h.fit(P,ids=ids,lap=.2); P=R.fair(P,R.temples(P),6)
    wh=Y.wh; bodymask=np.clip((.35-wh)/.3,0,1)*np.clip((.3-Y.hand)/.3,0,1)*np.clip((P[:S,2]+.72)/.06,0,1)
    J=L.joints(P); z=P[:S,2]; x=abs(P[:S,0]); y=P[:S,1]
    trap=((z>.50)&(y>-.09)|(z>.12)&(y>.0))&(Y.arm<.45)&(wh<.6); belly=(z<.36)&(z>.12)&(Y.arm<.2)&(y<.02)
    armz=(Y.arm>.3)&(z>.22)&(Y.hand<.1); P=R.fair(P,armz&(x>.18),9); P=R.fair(P,trap,60); P=R.fair(P,belly,25); bodymask*=1-L.H.smooth((trap|belly).astype(float),4)
    bodymask*=1-.8*L.H.smooth(armz.astype(float),3); P=R.sharpen(P,.3,30,bodymask); P=R.sharpen(P,.35,8,bodymask)
    for n,(far,lap) in enumerate([(.08,20),(.06,12),(.05,8),(.03,5),(.03,3)]): P=moved(P,Y.stage(P,n,far,lap,neck=True)[0])
    P,ids=h.fit(P,ids=ids,lap=.3,rails={}); P,ids=h.fit(P,ids=ids,lap=.1,rails={}); np.save('body1.npy',hands(R.body(P,1.3))); P=R.face(P); P=R.body(P,1.3); return hands(P)
if __name__=='__main__':
    P=make(); np.save('orc1.npy',P); q,_=L.pose(P,ref.turns(P)); L.clay(V.jobs(q,'b',views=('front','side','q'))); V.paste('b','h1.png',False,True,('front','side','q')); 'b' in sys.argv and ref.sheet(q,'s1.png')
