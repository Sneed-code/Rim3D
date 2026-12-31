import sys,os; sys.path.insert(0,'/home/user/orc'); os.chdir('/home/user/orc')
import numpy as np,cv2,lab as L,ref,solve as Q
P=np.load(sys.argv[1]); import woman; q,_=L.pose(P,ref.turns(P,woman.POSE) if ref.SEX=="f" else ref.turns(P)); q=q[:L.S]; O=[]
for v in('front','back','side'):
    f,(a,b,c,d)=ref.REF[v]; im=cv2.imread(f); m=Q.model_mask(Q.to_px(q,v),L.H.faces[(L.H.faces<L.S).all(1)],im.shape[:2]); im=im//2+110; cs,_=cv2.findContours(m,cv2.RETR_LIST,cv2.CHAIN_APPROX_NONE); cv2.drawContours(im,cs,-1,(0,0,255),2); im=im[b:d,a:c]; O.append(cv2.resize(im,(int(im.shape[1]*1100/im.shape[0]),1100)))
cv2.imwrite('/tmp/ov.png',np.hstack(O))
