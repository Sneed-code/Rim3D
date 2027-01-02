"""Do rule-made clothes keep off an orc's skin? Each garment is made on the plain body and on each shape alone, as mh_garments.py does, and the moves are added as
the game adds them. Prints the skin that comes through, cm2, on the plain body and on every kind of orc. SEX=m python3 cloth.py [garment ...]"""
import sys,numpy as np,lab as L,ref,kinds as K
sys.path.insert(0,L.R+'tools/clothes'); import shape,cuts
s=ref.SEX; S=L.S; B=L.base(s); F=np.array([q for q in L.H.faces if max(q)<S]); T=np.concatenate([F[:,[0,1,2]],F[:,[0,2,3]]]) if F.shape[1]==4 else F
raw=np.load(L.O+'uvskin.npy') if False else None
_,pl,PJ=shape.plain(s); UP=np.array([0,0,PJ['pelvis'][2]-L.joints(B)['pelvis'][2]]); B=B+UP; X=np.full((S,3),9.); d,i=L.cKDTree(pl).query(B[:S],k=3); ok=d[:,0]<.035; w=1/np.maximum(d,1e-6); X[ok]=(pl[i]*w[...,None]).sum(1)[ok]/w.sum(1)[ok,None]
shape.on_plain=lambda uv,sex:X
arms=np.array([L.BN[k].startswith(shape.ARMS) for k in L.W[:S].argmax(1)])
R={p:L.asset('mh_races',f'{s}_orc_{p}') for p in('head','body','hands','feet')}
def make(d,g): P=B+d; return shape.build(P[:S],T,{b:v for b,v in L.joints(P).items()},arms,None,g)
def poke(b,c,f,face,bary,under,skinned):
    "cm2 of covered skin above its own spot of cloth, and how far; not between the legs, where the game cuts the skin away"
    n,a=nrm(b,T); o=((np.einsum('ij,ijk->ik',bary,c[f[face]])-b[T].mean(1)[under])*n[under]).sum(1); w=(o<-.0007)&skinned; return a[under][w].sum()*1e4,-o[skinned].min(initial=0)*1e3
def nrm(p,t): n=np.cross(p[t[:,1]]-p[t[:,0]],p[t[:,2]]-p[t[:,0]]); a=np.linalg.norm(n,axis=1); return n/np.maximum(a,1e-12)[:,None],a/2
q=np.array([[a,b,1-a-b] for a in np.linspace(.03,.94,5) for b in np.linspace(.03,.94,5) if a+b<=.98])
import mh_build_keys as MK
def under_map(body,g,f,u):
    "the spot of cloth over each covered bit of skin"
    c=np.einsum('kj,njd->nkd',q,g[f]).reshape(-1,3); d,i=L.cKDTree(c).query(body[T].mean(1)[u]); return i//len(q),q[i%len(q)],np.clip(d,0,MK.CLEAR)
def through(body,g,f,under=None):
    c=np.einsum('kj,njd->nkd',q,g[f]).reshape(-1,3); n=np.repeat(nrm(g,f)[0],len(q),0); m=body[T].mean(1); bn,ar=nrm(body,T); t=L.cKDTree(c); d,i=t.query(m); off=((m-c[i])*n[i]).sum(1); same=(n[i]*bn).sum(1)>.5
    if under is None: return (d<.05)&(off<0)&same
    return (ar*((off>.0007)&(d<.03)&same&under)).sum()*1e4,off[under&same&(d<.03)].max(initial=0)*1e3
names=sys.argv[1:] or [n for n,c in cuts.CUTS.items() if c['sex']==s]; kinds=K.KINDS if s=='m' else K.KINDSF
for g in names:
    base=make(np.zeros((L.NV,3)),g); f=np.array(base['f']); f=f if f.shape[1]==3 else np.concatenate([f[:,[0,1,2]],f[:,[0,2,3]]]); mv={}
    def move(n,d):
        if n not in mv: mv[n]=make(d,g)['p']-base['p']
        return mv[n]
    under=through(B[:S],base['p'],f); row=[('plain',)+through(B[:S],base['p'],f,under)]
    race=sum(R.values()); face,bary,want=under_map(B[:S],base['p'],f,under); move('race',R['head']+R['body'])
    jt=L.joints(B); mid=B[:S][T].mean(1)[under]; top=jt['thigh_l'][2]; skinned=~((np.abs(mid[:,0])<.06)&(mid[:,2]<top+.02)&(mid[:,2]>top-.19))
    for i,w in enumerate(L.MR.RACES['orc']['wear'][s]):
        b=(B+race+sum(K.T(s,n)*v for n,v in w.items()))[:S]; now=mv['race']+sum(move(n,K.T(s,n))*v for n,v in w.items())
        if not i: e=MK.evened(now,f,MK.seams(base['p']))-now; mv['race']=mv['race']+e; now=now+e
        l=MK.lift_clear(b[T].mean(1)[under],nrm(b,T)[0][under],base['p']+now,f,face,bary,want,skinned); l=MK.evened(l,f,MK.seams(base['p']),6); l=l+MK.evened(MK.lift_clear(b[T].mean(1)[under],nrm(b,T)[0][under],base['p']+now+l,f,face,bary,want,skinned),f,MK.seams(base['p']),4); z=np.linalg.norm(l,axis=1); l*=np.minimum(1,MK.RACE_LIFT/np.maximum(z,1e-9))[:,None]; l=MK.together(l,MK.seams(base['p'])); mv['race']=mv['race']+l; print(g,'lift mm',round(z.max()*1e3,1))
    for kind in(None,*kinds):
        k=dict(kinds[kind]) if kind else {}; k.pop('height',0); us=K.USUAL[s]; own=dict(us); 
        for a in us: own[a]=min(max(us[a]+k.pop(a,0),-1),1 if a=='frame' else 2)
        m={n:v for n,v in K.morphs(**own,**k).items() if v}
        body=B+race+sum(K.T(s,n)*v for n,v in m.items()); cloth=base['p']+move('race',R['head']+R['body'])+sum(move(n,K.T(s,n))*v for n,v in m.items())
        row.append((kind or 'usual',)+poke(body[:S],cloth,f,face,bary,under,skinned))
        man=B+sum(K.T(s,n)*v for n,v in m.items()); row.append(('(human)',)+poke(man[:S],cloth-move('race',0),f,face,bary,under,skinned))
    print(g,*[f'{n} {a:.0f}cm2 {b:.0f}mm;' for n,a,b in row],flush=True)
    import os
    if os.environ.get('SEE'):      # as the game draws it: no skin where the cloth covers it on the plain body
        m={n:v for n,v in K.morphs(**K.USUAL[s]).items() if v}; body=(B+race+sum(K.T(s,n)*v for n,v in m.items()))[:S]; cloth=base['p']+sum(move(n,K.T(s,n))*v for n,v in m.items()); keep=L.H.faces; raw=make(R['head']+R['body'],g)['p']-base['p']
        L.H.faces=np.concatenate([T[~under],f+S]); L.H.faces=np.c_[L.H.faces,L.H.faces[:,2]]
        L.clay([dict(p=np.concatenate([body,cloth+c]),out=f'/tmp/see_{g}_{k}{v}.png',view=(v,5),centre=(0,1.1),scale=420,size=(460,580),sub=0) for k,c in(('a',raw),('b',mv['race'])) for v in(25,180)]); L.H.faces=keep
