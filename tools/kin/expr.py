from pan1 import *; from face import *
MIX=dict(rest={},blink=dict(eyeBlinkLeft=1,eyeBlinkRight=1),open=dict(jawOpen=.75,eyeWideLeft=.5,eyeWideRight=.5),smile=dict(mouthSmileLeft=.9,mouthSmileRight=.9,cheekSquintLeft=.6,cheekSquintRight=.6,eyeSquintLeft=.5,eyeSquintRight=.5),
 snarl=dict(noseSneerLeft=1,noseSneerRight=1,mouthUpperUpLeft=1,mouthUpperUpRight=1,jawOpen=.35,mouthLowerDownLeft=.6,mouthLowerDownRight=.6,browDownLeft=1,browDownRight=1,eyeSquintLeft=.6,eyeSquintRight=.6),ooh=dict(mouthPucker=.9,jawOpen=.15,browInnerUp=.7))
if __name__=='__main__':
    for sex,n in(('CreatorFemale','xf'),('CreatorMale','xm')):
        G=design(sex); J=carry(G); te=teeth(G)
        for k,mix in MIX.items():
            Y=over_eye(G,G['Y']+(moved(G,J,mix) if mix else 0)); P={'body':(Y/100,[q for q in G['F'] if G['near'][q].all()],(.16,.15,.14))}
            for i,(v,f,c) in enumerate(eyeballs(G)): P['eye%d'%i]=(v/100,f,(.6,.4,.05))
            jm=jawmove(G,J,mix) if mix else (lambda q:q)
            for i,q in enumerate(te): P['t%d'%i]=((jm(q['p']) if q['low'] else q['p'])/100,q['f'].tolist(),dict(tooth=(.75,.70,.58),gum=(.35,.12,.11),tongue=(.45,.14,.13))[q['kind']])
            if '%s'%k=='rest': P0=P
            scene(n+k,P,dict(q=(28,2)),(0,-.01,-.03),.55,res=[500,500],spp=16)
            Z=dict(np.load(n+k+'_s.npz',allow_pickle=True)); 
            for i,(v,f,c) in enumerate(eyeballs(G)): Z['eye%d_c'%i]=c
            [Z.__setitem__('t%d_c'%i,q['c']) for i,q in enumerate(te) if 'c' in q]; np.savez(n+k+'_s.npz',**Z)
