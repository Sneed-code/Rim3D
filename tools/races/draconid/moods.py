"""faces in motion: the pawn's 52 expressions carried to the dragon's head, with teeth and tongue. run in liz/"""
from sculpt import *
import sys,pickle; from lizard import carry,moved,SHARE,over_eye,teeth_of,hinge,within
if __name__=='__main__':
    s=sys.argv[1]; G=sculpt(design(s),s); J=carry(G); import time
    P={}
    for n,c in dict(rest={},jaw={'jawOpen':1.},smile={'mouthSmileLeft':1.,'mouthSmileRight':1.},blink={'eyeBlinkLeft':1.,'eyeBlinkRight':1.},snarl={'noseSneerLeft':1.,'noseSneerRight':1.,'mouthUpperUpLeft':1.,'mouthUpperUpRight':1.,'browDownLeft':1.,'browDownRight':1.}).items(): P[n]=over_eye(G,G['Y']+moved(G,J,c)) if c else over_eye(G,G['Y'])
    import mouth; te=mouth.whole(G,'f' if 'Fe' in s else 'm'); Te=(np.vstack([t['p'] for t in te]),[t['f'] for t in te]); print('teeth',len(te),[len(t['p']) for t in te][:5],te[0].keys())
    K=G['near'][G['T']].all(1); I=[]; ed=tri(faces(G['D'],'eyes'))
    for n in P:
        for y,p in((0,0),(50,5)):
            Q=[P[n],G['ye']]; t=[G['T'][K],ed+len(P[n])]; C=[np.full((len(P[n]),3),.36),np.full((len(G['ye']),3),(.4,.22,.03))]; o=len(P[n])+len(G['ye']); h=hinge(G,1. if n=='jaw' else 0.)
            for q in te:
                v=h(q['p']) if q['low'] else q['p']; f=[tuple(z) for z in q['f']]; Q.append(v); t.append(np.array([(z[0],z[i],z[i+1]) for z in f for i in range(1,len(z)-1)])+o); C.append(np.full((len(v),3),.75)); o+=len(v)
            I.append(qclay.shot(np.vstack(Q),np.vstack(t),np.array([0,0,-2.]),y,p,30,420,col=np.vstack(C)))
    qclay.sheet(I,5*2//2 if 0 else 4,f'fc_{s}.jpg')
