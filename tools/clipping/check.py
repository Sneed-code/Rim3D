"""Plays clips on small, average, big and heavy people and says how deep anything goes into anything: python3 check.py [clips]."""
import sys, json, time, os
from multiprocessing import Pool
from rule import *
from cast import who
from pose import *
CAST=['smallwoman','man','bigman','bigwoman','giant','giantobese','obesewoman','fullwoman']; FPS=30
_s={}
def solid(k):
    if k not in _s: _s[k]=person(who(k))
    return _s[k]
def frames(b,n):
    c=Clip(n); r=Retarget(b,c)
    for f in np.arange(0,c.L-1,30/FPS): yield r.at(f)
def name(s,i,other=None): return BONES[s.bone[i]] if 0<=i<len(s.bone) else 'ground' if i<0 else 'other:'+BONES[other.bone[i-len(s.bone)]]
def single(a):
    n,k=a; b=who(k); s=solid(k); s.reset(); B=[];A=[];W=[];M=[];J=[];q=[];T=0;C=0
    for D_,X in frames(b,n):
        P=s.pose(D_,X); d,i,j=s.clip(P); t=time.perf_counter(); Q,o=s.step(P,dt=1/FPS); T+=time.perf_counter()-t; C+=o[3]
        e,i2,j2=s.clip(Q); B.append(d);A.append(e);W.append((e,name(s,i2),name(s,j2),d,name(s,i),name(s,j)));M.append(o[2]);J.append((X,Q[:,:3]))
    B,A=np.array(B),np.array(A); P0=np.array([x[0] for x in J]);P1=np.array([x[1] for x in J]); w=W[int(B.argmax())]; jump=lambda P:float(np.linalg.norm(np.diff(P,2,axis=0),axis=2).max()) if len(P)>2 else 0
    a=W[int(A.argmax())]
    return dict(clip=n,body=k,before=B.max(),after=A.max(),fb=float((B>.02).mean()),fa=float((A>.02).mean()),what=w[4]+' in '+w[5],left=a[1]+' in '+a[2],moved=max(M),jump0=jump(P0),jump1=jump(P1),us=T/len(B)*1e6,tests=C/len(B),n=len(B))
PAIRS=[('bigman','smallwoman'),('tallman','bigwoman'),('smallwoman','bigman'),('man','woman'),('bigman','bigwoman'),('giantobese','smallwoman'),('giant','obesewoman')]
def two(a):
    """A pair by the game's pair rule (PairFit), then each out of the other: both give way, half each."""
    from pairs import Two,MOT,clip
    m,ka,kb=a; A_,B_=who(ka),who(kb); S=[solid(ka),solid(kb)]; [s.reset() for s in S]; d=MOT[m]; w=Two(m,A_,B_,fps=FPS,**(dict(seat=.42) if m=='Cuddle' else {}))
    secs=min(clip(d['clip']).L/FPS/d.get('rate',1),12.); last=None; B=[];A=[];W=[];J=[[],[]];K=[[],[]]; mv=0
    for i in range(int(secs*FPS)):
        P=[s.pose(q[1],q[2]) for s,q in zip(S,w.at_(i/FPS))]; T=[s.tubes(p) for s,p in zip(S,P)]; bef=S[0].clip(P[0],T[1]); lone=max(S[0].clip(P[0])[0],S[1].clip(P[1])[0])
        L_=last or T; Q=[]
        for k in(0,1): q,o=S[k].step(P[k],L_[1-k],.5,dt=1/FPS,trunk=[int(x<0) for x in S[1-k].limb]); Q.append(q); mv=max(mv,o[2]); J[k].append(P[k][:,:3]); K[k].append(q[:,:3])
        last=[s.tubes(q) for s,q in zip(S,Q)]; aft=S[0].clip(Q[0],last[1]); x=max(bef[0],lone); y=max(aft[0],S[0].clip(Q[0])[0],S[1].clip(Q[1])[0]); B.append(x);A.append(y); W.append((name(S[0],aft[1])+' in '+name(S[0],aft[2],S[1]),name(S[0],bef[1])+' in '+name(S[0],bef[2],S[1])))
    B,A=np.array(B),np.array(A); jump=lambda P:float(max(np.linalg.norm(np.diff(np.array(p),2,axis=0),axis=2).max() for p in P))
    return dict(clip=m,body=ka+'+'+kb,before=B.max(),after=A.max(),fb=float((B>.02).mean()),fa=float((A>.02).mean()),what=W[int(B.argmax())][1],left=W[int(A.argmax())][0],moved=mv,jump0=jump(J),jump1=jump(K),us=0,tests=0,n=len(B))
LIMIT,SHARE=.02,.02  # a clip passes when what is left is under 2 cm, or over it for less than one frame in fifty
def gate(R):
    """Names every run over the limit that isn't in known.json ; the exit code says if there were any."""
    known=json.load(open(HERE+'/known.json')); over=lambda r,cm,share: r['after']>cm and r['fa']>share
    bad=[r for r in R if over(r,LIMIT,SHARE) and not(r['clip'] in known and r['after']<=known[r['clip']]['cm']/100 and r['fa']<=known[r['clip']]['share'])]
    for r in bad: print(f"FAIL {r['clip']} on {r['body']}: {100*r['after']:.1f} cm left, {100*r['fa']:.0f}% of frames over 2 cm, {r['left']}")
    print('no clipping:','FAILED' if bad else 'passed',len(R),'runs'); sys.exit(bool(bad))
if __name__=='__main__':
    if sys.argv[1:2]==['pairs']:
        from pairs import MOT
        for k in set(sum(PAIRS,())): solid(k)
        with Pool(4) as p: R=p.map(two,[(m,a,b) for m in (sys.argv[2:] or [m for m in MOT if MOT[m].get('partner') and os.path.exists(f"{WORK}/clips/{MOT[m]['clip']}.npz")]) for a,b in PAIRS],chunksize=1)
        json.dump(R,open(WORK+'/check_pairs.json','w')); R.sort(key=lambda r:-r['before']); f=lambda x:'%5.1f'%(100*x)
        for r in R: print(f"{r['clip']:16}{r['body']:22}{f(r['before'])}{f(r['after'])} |{f(r['fb'])}{f(r['fa'])} |{f(r['moved'])} |{f(r['jump0'])}{f(r['jump1'])} | {r['what']} -> {r['left']}")
        gate(R)
    names=sys.argv[1:] or sorted(x[:-4] for x in os.listdir(WORK+'/clips') if x.endswith('.npz'))
    for k in CAST: solid(k)
    with Pool(4) as p: R=p.map(single,[(n,k) for n in names for k in CAST],chunksize=4)
    json.dump(R,open(WORK+'/check.json','w'))
    R.sort(key=lambda r:-r['before']); f=lambda x:'%5.1f'%(100*x)
    print('cm  before after | % frames before after | moved | jerk clip rule | us')
    for r in R[:45]: print(f"{r['clip']:24}{r['body']:11}{f(r['before'])}{f(r['after'])} |{f(r['fb'])}{f(r['fa'])} |{f(r['moved'])} |{f(r['jump0'])}{f(r['jump1'])} | {r['us']:.0f}  {r['what']} -> {r['left']}")
    m=lambda k:np.mean([r[k] for r in R]); print('ALL',len(R),'before',f(m('before')),'after',f(m('after')),'frames',f(m('fb')),f(m('fa')),'clips over 2 cm',sum(r['before']>.02 for r in R),sum(r['after']>.02 for r in R),'us',m('us').round(1),'tests',m('tests').round(0))
    gate(R)
