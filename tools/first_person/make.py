"""Makes data/defs/FirstPerson/ from holds/*.json: every gun's own first person hold with the hands closed on its real model.
python3 make.py [Gun_X ...]   (no names: all). Needs Astra's gun models (look.py glb), runs in the cloud.
holds/*.json: name -> the hold's fields (docs/design/first-person.md); "like": the entry it starts from; "Gun_X" entries are guns,
"families": the reload families a new gun of that kind gets this hold for; everything else is only there to be started from."""
import copy, glob, json, os, sys
import numpy as np
import fp, fit
from fp import REPO, HERE, GUNS, RELOADS, Reload
OUT=REPO+'/data/defs/FirstPerson/'
SIZES=(1.,.88,.78,1.14,1.35)  # the hands every spot is closed with: the 1.80 m man's, a small woman's .. a giant's (handSize of FirstPersonView.h)
def deep(a,b):
    r=copy.deepcopy(a)
    for k,v in b.items(): r[k]=deep(r[k],v) if isinstance(v,dict) and isinstance(r.get(k),dict) else copy.deepcopy(v)
    return r
def source():
    s={}
    for f in sorted(glob.glob(HERE+'/holds/*.json')):
        for k,v in json.load(open(f)).items():
            if k in s: raise SystemExit(f'{k} is in two files')
            s[k]=v
    return s
def whole(s,n,seen=()):
    if n in seen: raise SystemExit('circle at '+n)
    v=s[n]; r=whole(s,v['like'],seen+(n,)) if v.get('like') else {}
    r=deep({k:x for k,x in r.items() if k!='families'},v); r.pop('like',None)
    for k in v.get('without',[]): r.get('points',{}).pop(k,None)
    r.pop('without',None); return r
def moment(gun,point):
    """The gun's parts and the hand's point as they are when the hand is first at work there."""
    best=None
    if point=='G_BoltHandle':  # the right hand's, on steps that say "grip"
        for plan in('empty','tactical','cycle'):
            r=Reload(gun,plan) if gun in RELOADS else None; t=0
            for st in(r.steps if r else []):
                if r.bolt(st): x=r.at(t+min(.13,st['s']*.5)); return x['bolt'],x['parts']
                t+=st['s']
        return None
    for plan in('empty','tactical'):
        r=Reload(gun,plan) if gun in RELOADS else None; t=0
        for st in(r.steps if r else []):
            if st.get('hand')==point:
                x=r.at(t+min(.13,st['s']*.9) if st.get('clip') else t+st['s']); c=(x['hand'],x['parts'])
                if st.get('clip'): return c
                best=best or c
            t+=st['s']
    return best
def solid(gun,parts):
    V=[];F=[];k=0; pose=RELOADS.get(gun.name,{}).get('pose',{})
    for n in gun.parts:
        p,q,on=parts.get(n,(np.zeros(3),np.eye(3),n not in pose))
        if not on or not gun.parts[n]: continue
        v,f=gun.verts([n]); V.append(v@q.T+p); F.append(f+k); k+=len(v)
    return fit.Solid(np.concatenate(V),np.concatenate(F))
def wrist(n,body,side=0):
    """For another place of the off hand, at the hip and aimed: (how far past its range the wrist is asked, how far it is bent to and fro,
    how far aside), the last two as the hand asks for them, degrees."""
    fp.defs(); v=fp.View(n,body)
    def one(d,f,p):
        l=d.gunturn.T@(d.arm[0].wrist-d.arm[0].elbow); f=np.array(f)/np.linalg.norm(f); p=np.array(p)-f*(np.array(p)@f); p/=np.linalg.norm(p); s=np.cross(f,p)
        g=lambda x:d.gunturn.T@(x-d.gunat); return d.arm[0].bent,float(np.degrees(np.arctan2(l@p,l@f))),float(np.degrees(np.arctan2(l@s,l@f))),g(d.arm[0].elbow),g(d.arm[0].wrist)
    def bent(at,fingers,palm,swing): fp.L.fp_off(v.h,fp.dp(np.array([*at,*fingers,*palm,swing],float))); return one(v.settle(3,dt=.5),fingers,palm),one(v.settle(3,dt=.5,aim=1),fingers,palm)
    return bent
def forearm(n,body):
    """Where the shooting arm's forearm points, in the gun's own frame, at the hip and aimed."""
    fp.defs(); v=fp.View(n,body); o=[]
    for a in(0,1): d=v.settle(3,dt=.5,aim=a); l=d.gunturn.T@(d.arm[1].wrist-d.arm[1].elbow); o.append(l/np.linalg.norm(l))
    return o
def over(gun,hand,q,shape,a,z):
    """The gun with its first hand on it, for the second one to close on."""
    M,at=hand.place(q['point'],q['fingers'],q['palm']); return fit.Flesh(gun,hand,shape,M,at+np.array(a,float),z)
def guard(gun,trigger):
    """The trigger guard's underside: (how far ahead, height)."""
    z=[p[2] for x in(-.5,.5,1.5) for p in[fit.ray(gun,(trigger[0]+x,0,trigger[2]-12),(0,0,1))] if p is not None]; return trigger[0]+.5,float(np.median(z))
def make(names):
    import look, rend
    from cast import who
    s=source(); rend.start(64,64,1); body=who('man'); r=fp.rest(body); hands=[[fit.Hand(r,side,z) for z in SIZES] for side in(0,1)]; os.makedirs(OUT,exist_ok=True); fam={}
    for n in s:
        if n.startswith('Gun_') and (not names or n in names):
            w=whole(s,n); fp.own(n,w); base=w.pop('hands'); g=look.Gun(n,512); still=solid(g,{}); shapes={}; first={}; G=GUNS[n]; say=[]
            P=RELOADS.get(n,{}).get('points',{})
            for k,sp in [('main',w['main']),('off',w['off'])]+sorted(w.get('points',{}).items()):
                if not sp or sp.get('shape')=='': continue
                at,so=(np.array(G.get('grip',[0,0,0]),float),still) if k=='main' else (np.array(G.get('offHand') or G.get('grip',[0,0,0]),float),still) if k=='off' else (None,None)
                if at is None:
                    m=moment(n,k)
                    if not m: w['points'].pop(k); continue
                    at,so=np.array(m[0],float),solid(g,m[1])
                side=1 if k in('main','G_BoltHandle') else 0; side=1-side if w.get('draw') else side; q=dict(sp,point=at); b=base[sp.get('shape','Relaxed')]
                b={'bend':b['bend'],'aside':b['aside'],'thumb':b['thumb']}
                for z in('reach','press'):
                    if isinstance(sp.get(z),str): q[z]=P[sp[z]]
                if sp.get('fit',True):
                    if k=='main' and sp.get('high'): q['guard']=guard(still,np.array(q['reach'],float)); q=fit.high(so,hands[side][0],q,b,1.,forearm(n,body)); say.append(q.pop('say'))
                    if k=='off' and sp.get('pair'): so=first[1.]; q['guard']=guard(still,np.array(first['reach'],float))
                    if k=='off' and any(sp.get(v) for v in('foreEnd','bar','pair')): q,so=(fit.bar if sp.get('bar') else fit.pair if sp.get('pair') else fit.grip)(so,hands[side][0],q,b,1.,wrist(n,body)); w['off']['swing']=q['swing']; say.append(q.pop('say',''))
                    shape,a,worst=fit.fit(so,hands[side][0],q,b,1.0); say.append(f'{k} moved {np.linalg.norm(np.array(a)-np.array(sp["at"])):.1f} in {max(0,-worst):.1f}'+(f' trigger {q["off"]:.1f}' if 'off' in q else '')); rows=[]; got={1.:shape}
                    if k=='main': first.update({1.:over(still,hands[side][0],q,shape,a,1.),'reach':q.get('reach')})
                    for z,hand in list(zip(SIZES,hands[side]))[1:]:
                        qz=dict(q)
                        if 'want' in q: qz['want']=list(np.array(q['want'])*(z if sp.get('bar') else 1)+[0 if sp.get('bar') else (hands[side][0].broad*(z-1)*.5),0,0])
                        if sp.get('high'): qz['want']=list(np.array(q['want'])-np.array(q['palm'])*2.*max(0,z-1)-np.array([1.6*(z-1),0,3.2*(z-1)])); qz['slide']=True; qz['upto']=(0,)
                        if sp.get('pair'):  # over the bigger hand's own first hand
                            so=first[z]; qz['want']=list(np.array(q['want'])+np.array(q['palm'])*-2.5*max(0,z-1)-[0,0,2.0*(z-1)])
                        s_,a_,_=fit.fit(so,hand,qz,b,z,got[{.78:.88,.88:1.,1.14:1.,1.35:1.14}[z]]); got[z]=s_
                        if k=='main': first[z]=over(still,hand,qz,s_,a_,z)
                        rows+=[z]+[round(float(v),2) for v in np.array(a_)-np.array(a)]+s_['bend']+s_['aside']+s_['thumb']
                    shape['sizes']=rows
                else: shape,a=b,sp['at']
                shapes[k]=shape; w_=dict(at=a,fingers=q['fingers'],palm=q['palm'],shape=k)
                if q.get('swing'): w_['swing']=q['swing']
                if k in('main','off'): w[k]=w_
                else: w['points'][k]=w_
            pch=w['pouch']; c=pch.get('shape'); pch['shape']=c if c in shapes else 'pouch'
            if pch['shape']=='pouch': shapes['pouch']=base.get(c or 'Relaxed',base['Relaxed'])
            families=w.pop('families',[]); w['shapes']=shapes; w.pop('comment',None)
            d=dict(defName=n,source='ours (docs/design/first-person.md), made by tools/first_person/make.py',**w); write(n,d)
            for f in families: write('FP_'+f,dict(d,defName='FP_'+f))
            for o in [o for q in g.parts.values() for o in q]: look.bpy.data.objects.remove(o,do_unlink=True)
            print(n,'; '.join(say),flush=True)
def write(n,d):
    def j(v,ind):
        if isinstance(v,dict): return '{\n'+',\n'.join('  '*(ind+1)+json.dumps(k)+': '+j(x,ind+1) for k,x in v.items())+'\n'+'  '*ind+'}'
        return json.dumps(v)
    open(OUT+n+'.json','w').write('[\n  '+j(d,1)+'\n]\n')
if __name__=='__main__': make(sys.argv[1:])
