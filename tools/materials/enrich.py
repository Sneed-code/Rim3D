"""enrich.py NAME ...: gives a KD_ sheet the real marks it lacks. Takes the fine (2-8 mm) and middle (8-40 mm) bands of a true scan of the same stuff and lays them into tone, gloss and bumps until gate_mat passes with room. Run by mats.py after every sheet; table SRC = whose marks."""
import sys,os,glob,numpy as np; from PIL import Image
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); import gate_mat as G
import os; L=os.environ.get('SCANS','/home/user/astra/texlib')+'/'; N=2048; f2=np.fft.rfftfreq(N)[None,:]**2+np.fft.fftfreq(N)[:,None]**2
bl=lambda a,s:np.fft.irfft2(np.fft.rfft2(a)*np.exp(-2*np.pi**2*s*s*f2),(N,N)).astype('f')
# whose marks: the material's own scan (assets/materials.json); these few have none that fits
SRC=dict(Marble=('Marble012',2.),Glaze=('Granite004A',1.),Lacquer=('Metal046B',1.),OakFine=('oak_veneer_01',1.2),Verdigris=('Metal018',1.),PowderCoat=('Metal027',.6))
def src(k):
    if k in SRC: return SRC[k]
    r=G.CAT.get(k,{}); return r.get('scan','worn_rock_natural_01'),r.get('metres',2.) if r.get('recipe')!='mats' else min(2.,r.get('metres',2.))
def go(k):
    T=G.TILE.get(k,2.); px=T/N*1000; P=os.environ.get('OUT','/home/user/astra/dock')+f'/textures/T_KD_{k}_%s.jpg'; s,Ts=src(k)
    im=lambda p:np.asarray(Image.open(p).convert('RGB').resize((N,N),3)).astype('f')/255
    fs=glob.glob(L+s+'/*'); q=lambda *w:next(p for x in w for p in fs if x in os.path.basename(p)); rep=max(1,round(T/Ts)); S=im(q('_Color','_Diffuse','_diff')).mean(2); R=im(q('_Rough')).mean(2)
    t_=G.CAT.get(k,{}).get('turn',0) if k not in SRC and (G.CAT.get(k,{}).get('family')=='wood' or G.CAT.get(k,{}).get('bare')=='wood') else 0; S,R=np.rot90(S,t_).copy(),np.rot90(R,t_).copy()      # the grain runs along the board
    if G.CAT.get(k,{}).get('even'): from forge import evened; e=evened(dict(c=np.dstack([S]*3),r=R)); S,R=e['c'][...,0],e['r']
    if rep>1: tl=lambda a:np.tile(np.asarray(Image.fromarray(a).resize((N//rep,N//rep),3)),(rep,rep)); S,R=tl(S),tl(R); S=np.pad(S,((0,N-S.shape[0]),(0,N-S.shape[1])),'wrap'); R=np.pad(R,((0,N-R.shape[0]),(0,N-R.shape[1])),'wrap')
    c,o,n=im(P%'BaseColor'),im(P%'ORM'),im(P%'Normal')*2-1
    for step in range(5):
        _,out=G.one(P%'BaseColor'); se=[G.seen(x) for x in out]; Lm=G.limits(k); want=(max(Lm[0]*1.2,.46*se[2]),Lm[1]*1.2); need=[max(0.,w-h) for w,h in zip(want,se)]
        if need[0]<=0 and need[1]<=0 or se[0]>=want[0]*.99 and se[1]>=want[1]*.99: break
        add=np.zeros((N,N),'f')
        for (lo,hi),nd,h in zip(((2,8),(8,40)),need,se):
            if nd<=0: continue
            b=bl(S,max(.45,lo/px/2.5))-bl(S,hi/px/2.5); b=np.clip(b/b.std(),-3.5,3.5); add+=b*np.sqrt((h+nd)**2-h*h)*.8
        metal=G.CAT.get(k,{}).get('family')=='metal' and k not in('IronRust','Verdigris') or k in('Enamel','Porcelain','Plastic','Wax','PaintedSteel','RedPaint')
        if metal: dull=np.clip((o[...,1]-.3)/.25,.0,1.); c=np.clip(c*(1+add*(.10+.35*dull))[...,None],.01,.97); o[...,1]=np.clip(o[...,1]-add*(1.05+.35*dull),.09,.95); add=add*(.10+.25*dull)      # metal carries its marks in the shine, most where it is dull
        else: c=np.clip(c*(1+add)[...,None],.01,.97); o[...,1]=np.clip(o[...,1]-add*.55,.06,.97); add=add*(.2 if G.CAT.get(k,{}).get('family')=='marble' else 1)      # polished stone: marks to see, not to feel
        gx=(np.roll(add,-1,1)-np.roll(add,1,1))*1.6; gy=(np.roll(add,-1,0)-np.roll(add,1,0))*1.6; n[...,0]-=gx; n[...,1]+=gy; n/=np.linalg.norm(n,axis=2,keepdims=True)
        for a,x in((c,'BaseColor'),(o,'ORM'),(n*.5+.5,'Normal')): Image.fromarray((np.clip(a,0,1)*255).astype('u1')).save(P%x,quality=93)
    print(k,'steps',step,[round(x,3) for x in se])
if __name__=='__main__':
    for k in sys.argv[1:]: go(k)
