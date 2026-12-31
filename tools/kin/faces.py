"""Every made face (PawnExpressions.h) and the strongest moment of every captured emotion, talking and not, as the game sets them on a
kin: faces/all.json, for FACES=faces/all.json with tongue_film.py (draw them all after any change to a kin's head or to face.py's SHARE)."""
import re,json,sys,numpy as np
R='/home/user/rim3d/'; src=open(R+'game/Source/Rim3D/PawnExpressions.h').read(); W=re.compile(r'TEXT\("(\w+)"\),\s*([\d.]+)f')
out={}
for n in('Pain','Angry','Dead','Asleep'): b=src[src.index('PawnExpression%s[]'%n):]; out[n]={k:float(v) for k,v in W.findall(b[:b.index('};')])}
e=src[src.index('Entries[]'):]
for m in re.finditer(r'\{"([^"]+)",(.*?)(?=\n\t\t(?:\{"|//)|\n\t\};)',e,re.S):
    c={k:float(v) for k,v in W.findall(m[2])}
    if c: out[m[1]]=c
C=json.load(open(R+'assets/face_mocap/clips.json')); M=json.load(open(R+'assets/face_mocap/arkit_map.json')); print({k:(type(v).__name__,(len(v) if hasattr(v,'__len__') else v)) for k,v in C.items()}); c0=C['clips'][0]; print({k:(v if not hasattr(v,'__len__') or len(v)<40 else len(v)) for k,v in c0.items()})
import base64
from collections import Counter
print(Counter(c['emotion'] for c in C['clips'])); N=C['channels']; q=np.array([M['quiet'].get(n,1.) for n in N]); non=np.array([not(n.startswith('eyeLook') or n.startswith('eyeBlink') or n=='tongueOut') for n in N])
for em in ('happiness','sadness','contempt','neutral','anger','fear'):
    A=np.concatenate([np.frombuffer(base64.b64decode(c['data']),'u1').reshape(-1,52) for c in C['clips'] if c['emotion']==em])/255.*M['captureGain']; A=np.clip(A,0,1)
    for tag,w in(('talk',1.),('quiet',q)):
        B=A*w; s=(B*non).sum(1); f=B[np.argsort(s)[int(len(s)*.997)]]; out[em+' '+tag]={n:round(float(x),3) for n,x in zip(N,f) if x>.02}
for n,f in out.items():
    # ears as colony::animalEarsFor (made faces) and BodyLife::moveEars (captured ones) lay them; weights with the capture map's gains
    b=lambda k:min(1,(f.get(k+'Left',0)+f.get(k+'Right',0))/2); back=max(.95*b('browDown')+.5*b('noseSneer'),1.7*min(b('eyeWide'),b('mouthStretch')),.9*b('mouthFrown')); e=max(-.5,min(1,back if back>.12 else -.5*b('browOuterUp'))); w=n.split()
    if len(w)==2 and w[1] in('talk','quiet'): e=dict(anger=.85,fear=1,sadness=.55,contempt=.51 if w[1]=='talk' else 0,happiness=-.45,neutral=-.45 if w[1]=='talk' else 0)[w[0]]
    e=dict(Dead=.5,Asleep=.3).get(n,e); g={c:min(min(v,1)*M['gainAll']*M['gain'].get(c,1),1.05 if c=='jawOpen' else M['maxWeight']) for c,v in f.items() if not c.startswith('eyeLook') and c!='tongueOut'}; out[n]=dict(g,KinEarBackL=e,KinEarBackR=e)
json.dump(out,open('/home/user/kin/faces/all.json','w'))
