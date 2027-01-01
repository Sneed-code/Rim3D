"""What the game's body build needs from the shaping scripts: how a kin's head, hands and feet differ from the pawn's own body, and
how each face movement differs on that head. Writes kin_<kin>_<sex>.npz (metres, sparse). Holds shapes taken from the animal
models, so it stays out of Git (docs/design/kin.md)."""
from pan1 import *; from face import *; import paws,os,sys
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','makehuman')); import head_only      # a head step moves nothing of the body
def sparse(out,name,d,least=2e-5):
    i=np.where(np.abs(d).max(1)>least)[0]; out[name+'_i']=i.astype('i4'); out[name+'_d']=d[i].astype('f4')
def write(sex,folder='.'):
    G=settle(design(sex)); G['Y']=over_eye(G,G['Y']); D=G['D']; V,Y,near=G['V'],G['Y'],G['near']; c=G['c']; J=carry(G); out={}; V0=D['body_co'].astype(float)*100; B={b:p*100 for b,p in zip(D['bones'],D['bh'])}; g=list(D['body_g']); W=D['body_w']
    F=fields(G,sex); out['body']=D['body_co']; EAR,DENT,HOLE=ear_of(G,sex=='CreatorFemale'); sparse(out,'KinHead',(Y+DENT-V)/100*head_only.held(D['body_co'],c)[:,None])
    hy,ph,t1=paws.hands(V0,W,g,B,None); fy,pf,t2=paws.feet(V0,G['A'],B,W,g); sparse(out,'KinBody',(paws.build(V0,W,g,B,KIN,sex=='CreatorFemale')-V0)/100); sparse(out,'KinHands',(hy-V0)/100); sparse(out,'KinFeet',(fy-V0)/100)
    sparse_keys=[]
    for k in D['body_keys']:
        if not k.startswith('Face_AK_'): continue
        d=D['body_d'][list(D['body_keys']).index(k)]*100.; Z=over_eye(G,Y+moved(G,J,{k[8:]:SHARE.get(k[8:],1.)-REST.get(k[8:],0)}))-Y; diff=(Z-d)*near[:,None]
        if np.abs(diff).max()>.02: sparse(out,'Face_'+k[8:],diff/100,1e-4); sparse_keys.append(k[8:])
    out['faces']=np.array(sparse_keys)
    e=D['eyes_co']; out['eyes']=e; out['eyes_d']=(eyes_of_kin(G)/100+c-e).astype('f4')
    out['c']=c; out['nose']=(F['nose']*near).astype('f4'); out['pad']=np.maximum(ph,pf).astype('f4'); out['bare']=np.maximum(F['bare'],HOLE).astype('f4'); out['corner']=G['corner']; out['nz']=G['nz']; out['ny']=G['ny']
    # the animal's teeth in place, and the skin on the way to them
    te=[q for q in teeth(G) if q['kind']!='tongue']; P=[];T_=[];low=[];col=[];n=0
    kc=dict(tooth=(.72,.66,.52),gum=(.20,.07,.07),tongue=(.42,.13,.13))
    for q in te: P.append(q['p']/100+c); T_.append(q['f']+n); low.append(np.full(len(q['p']),q['low'])); col.append(q['c'] if 'c' in q else np.ones((len(q['p']),1))*kc[q['kind']]); n+=len(q['p'])
    out.update(teeth=np.vstack(P).astype('f4'),teeth_t=np.vstack(T_).astype('i4'),teeth_low=np.concatenate(low),teeth_c=np.vstack(col).astype('f4')); h=hinge(G,1.); q=np.vstack(P)*100-c*100; out['teeth_open']=((h(q)-q)*out['teeth_low'][:,None]/100).astype('f4')
    # the tongue and how it gets from its rest, on a shut jaw, to each pose on that pose's own open one (the open jaw takes it part of the way)
    from tongue import tongue,JAW
    to=tongue(G,te,sex); out.update(tongue=(to['p']/100+c).astype('f4'),tongue_f=np.array([f for f in to['f'] if len(f)==4]),tongue_ends=np.array([f for f in to['f'] if len(f)>4]),tongue_c=to['c'].astype('f4'),tongue_t=to['t'].astype('f4'),tongue_x=to['x'].astype('f4'),tongue_open=(to['open']/100).astype('f4'),tongue_Side=(to['side']/100).astype('f4'))
    for k,jaw in JAW.items(): out['tongue_'+k]=((to['poses'][k]-to['p']-jaw*to['open'])/100).astype('f4')
    # the lower teeth and the tongue go with the jaw forward and sideways too, no further than its lips do
    for u in('jawForward','jawLeft','jawRight'):
        mv=jawmove(G,J,{u:SHARE[u]}); q=(out['teeth']-c)*100; out['teeth_'+u]=((mv(q)-q)*out['teeth_low'][:,None]/100).astype('f4'); out['tongue_'+u]=((mv(to['p'])-to['p'])/100).astype('f4')
    w=sex=='CreatorFemale'; Q,EF,o_,vv,aa,up,can_=[EAR[k] for k in('Q','F','out','v','a','up','canal')]; out.update(hole=np.where(HOLE>0)[0].astype('i4'),ear=(Q/100+c).astype('f4'),ear_f=np.array(EF),ear_out=o_,ear_canal=can_.astype('f4'),ear_v=vv,ear_a=aa,ear_up=up)
    cp,cf=paws.claws(t1+t2); out.update(claw=(cp/100).astype('f4'),claw_f=np.array(cf),claw_bone=np.array([('ball_' if x[3].startswith('toe') else x[3]+'_03_')+x[4] for x in t1+t2]))
    out['whiskers']=(whiskers(G,np.random.default_rng(3),w)/100+c).astype('f4')
    np.savez_compressed(f'{folder}/kin_{KIN}_{sex}.npz',**out); print(KIN,sex,'faces',len(sparse_keys),sum(v.nbytes for v in out.values())//1024,'KB raw')
def eyes_of_kin(G): return G['ye']
if __name__=='__main__':
    from body import whiskers,ear_of
    import sys
    folder=sys.argv[1] if len(sys.argv)>1 else '.'
    for s in('CreatorFemale','CreatorMale'): write(s,folder)
