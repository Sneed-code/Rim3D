"""sheet_check.py: what every material sheet of both games must pass (check_surfaces.py --sheets runs it; forge.py and enrich.py aim for it).
 marks   something to see at 2-8 mm AND at 8-40 mm: tone, gloss or bumps. Soft clouds have only the broad band and fail.
 own     no material may be another one's scan in another colour (twins): their fine marks are laid over each other at every shift.
 spot    no single mark so strong that the eye finds it again at every repeat.
 light   gives back 2 to 85 % of the light: neither a black hole nor paper white.
 foreign no pattern of another family: streaks both ways are cloth, strong streaks one way are wood. Clay, stone and plaster have neither.
 listed  every sheet has a row in assets/materials.json, so its size in life is known."""
import sys,glob,os,json; import numpy as np; from PIL import Image
HERE=os.path.dirname(os.path.abspath(__file__)); LIST=next(p for p in(HERE+'/../../assets/materials.json',HERE+'/materials.json') if os.path.exists(p))
DOC=json.load(open(LIST)); CAT={r['name']:r for r in DOC['materials']}; TILE={k:r['metres'] for k,r in CAT.items()}
N=1024; TWIN=.34
EASY={'marble','glaze','paper','wax'}      # polished or smooth: lower, never free. Everything else has the full limit
WOVEN={'Silk','Velvet','Cloth','Cotton','Felt','Fleece','Suede','SailCloth','Terracotta','Pottery','PotteryPale','PaintedSteel','RedPaint'}      # fine dyed cloth, nap, sieved clay: threads and grit under 2 mm carry it; forced to the full limit they turn blotchy; whole paint on steel looks like zinc
_f=np.fft.rfftfreq(N)[None,:]**2+np.fft.fftfreq(N)[:,None]**2
def bl(a,s): return np.fft.irfft2(np.fft.rfft2(a)*np.exp(-2*np.pi**2*s*s*_f),(N,N))
def limits(k): return (.030,.032) if CAT.get(k,{}).get('family') in EASY or k in WOVEN else (.045,.050)
def seen(o): return float(np.sqrt(o[0]**2+(.8*o[1])**2+(.35*o[2])**2))
def bands(f,T=None,col=None):
    """tone, gloss, bumps for 2-8, 8-40, 40-250 mm"""
    k=os.path.basename(f)[5:-14]; T=T or TILE.get(k,2.); im=lambda s:Image.open(f.replace('BaseColor',s)).convert('RGB') if s!='BaseColor' or col is None else col
    crop=lambda i:np.asarray(i.resize((2048,2048)) if i.size[0]!=2048 else i)[:N,:N].astype('f')/255      # full resolution, a quarter of the sheet
    c=crop(im('BaseColor')).mean(2); r=crop(im('ORM'))[...,1]; n=crop(im('Normal'))*2-1; px=T/2048*1000; c=c/max(.02,c.mean()); w=np.hanning(N)[:,None]*np.hanning(N)[None]*2.6; out=[]
    for lo,hi in((2,8),(8,40),(40,250)):
        a,b=max(.45,lo/px/2.5),hi/px/2.5
        if b<=a*1.3: out.append((9,9,9)); continue
        g=lambda x:float((((bl(x,a)-bl(x,b))*w)[64:-64,64:-64]).std()); out.append((g(c),g(r),float(np.hypot(g(n[...,0]),g(n[...,1])))))
    return k,out
def sig(f,M=256):
    a=np.asarray((f if not isinstance(f,str) else Image.open(f)).convert('L').resize((M,M),Image.BOX)).astype('f'); q=np.fft.fftfreq(M)[:,None]**2+np.fft.fftfreq(M)[None]**2; F=np.fft.fft2(a)*(1-np.exp(-2*np.pi**2*16*q)); F[0,0]=0; m=np.abs(F); F*=np.minimum(1,np.percentile(m,99.6)/(m+1e-9)); return (F/(np.sqrt((np.abs(F)**2).sum())+1e-9)).astype('c8')
def alike(p,Q):      # against a pile of others at once: any shift, also turned by a quarter or mirrored
    M=len(p); f=lambda X:np.abs(np.fft.ifft2(p[None]*np.conj(X)).reshape(len(X),-1)).max(1)*M*M; return np.maximum(f(Q),f(Q.transpose(0,2,1)))
def spot(f):
    im=f.convert('L').resize((512,512),Image.BOX); a=np.asarray(im).astype('f'); a/=max(a.mean(),4); q=np.fft.fftfreq(512)[:,None]**2+np.fft.fftfreq(512)[None]**2; g=lambda s:np.fft.ifft2(np.fft.fft2(a)*np.exp(-2*np.pi**2*s*s*q)).real; d=g(5)-g(50); return float(np.abs(d).max()/max(np.percentile(np.abs(d),90),.012)),float(np.abs(d).max())
RAW={'IronRust','Verdigris','Lead','CastIron'}      # rust and patina hide the metal; lead and raw castings never get bright
HAMMERED={'Plate','Copper'}      # armour and kettles; a girder or a plate of a crane is rolled flat
def metal(f,k,im,tone,broad,gloss,dent):
    """metal has to read as metal: smooth ground that mirrors NEXT TO dull ground, the grain in the dull part, the marks in the shine and not as sand in the colour"""
    r=np.asarray(Image.open(f.replace('BaseColor','ORM')).convert('RGB').resize((1024,1024),Image.BOX)).astype('f')[...,1]/255; a,b=np.percentile(r,[15,88]); why=[]
    if a>.36 and k not in RAW: why.append(f'no shine: the smoothest parts are still {a:.2f} rough (at most .36)')
    if b-a<.20 and k not in RAW: why.append(f'one gloss all over ({a:.2f} to {b:.2f}): rubbed and dull places must differ by .20')
    if tone>.072 and k not in RAW: why.append(f'reads as sand or cork: marks of 2-8 mm in the COLOUR {tone:.3f} (at most .072), put them in the shine')
    if dent>.042 and k not in HAMMERED|RAW: why.append(f'crumpled foil: dents of 8-40 mm all over {dent:.3f} (at most .042); big plates are flat')
    if np.hypot(broad,gloss)>.128 and k not in RAW: why.append(f'camouflage: patches of 4 to 25 cm in colour {broad:.3f} and shine {gloss:.3f} (together at most .128); on a big smooth part they stand out and repeat')
    return why
LAID={'BrickRed','Firebrick','RoofTile','ScaleHide'}      # courses of bricks, tiles, rows of scales: straight lines both ways belong to them
LINES={'cloth','mail','wood','thatch','paint','bone'}      # woven, grown or brushed: lines are their own
def lines(T,*A):
    """how much more there is along each of the two axes than in the other directions, for 2-8 and 8-40 mm: ((across,down),(across,down))"""
    M=len(A[0]); w=np.hanning(M)[:,None]*np.hanning(M)[None]; P=sum(np.abs(np.fft.fft2((a-a.mean())*w))**2 for a in A); q=np.fft.fftfreq(M)*M/T/1000; fx,fy=np.meshgrid(q,q); r=np.hypot(fx,fy); an=np.degrees(np.arctan2(fy,fx))%180; o=[]
    for lo,hi in((2,8),(8,40)):
        b=(r>1/hi)&(r<1/lo); H=np.array([P[b&(np.abs((an-t+90)%180-90)<5)].mean() for t in range(0,180,10)]); m=np.median(H)+1e-9; o.append((H[0]/m,H[9]/m))
    return o
def foreign(f,k,im):
    """a pattern that belongs to another family: streaks both ways read as cloth, strong ones one way as wood (the first Terracotta passed every other limit and looked woven)"""
    fam=CAT.get(k,{}).get('family'); T=TILE.get(k,2.)
    if fam in LINES or k in LAID: return []
    small=lambda i:np.asarray(i.resize((1024,1024),Image.BOX)).astype('f'); n=small(Image.open(f.replace('BaseColor','Normal')).convert('RGB'))/127.5-1; why=[]
    o,b=lines(T,small(im.convert('L'))),lines(T,n[...,0],n[...,1]); x=max(min(v) for v in o)
    if x>(2. if fam=='metal' else 1.45): why.append(f'woven: streaks both ways, {x:.1f} times what the other directions have (at most 1.45); only cloth and mail may')      # metal: scratches cross
    for q,where in((o,'colour'),(b,'bumps')):
        w=max(max(v) for v in(q[:1] if k in THROWN and where=='bumps' else q))      # wheel rings of 8-40 mm belong to a pot, finer ones look like boards
        if fam in STREAKFREE and w>(3. if fam=='wax' else ONEWAY): why.append(f'grain like wood in the {where}: streaks one way {w:.1f} times the other directions (at most {3. if fam=="wax" else ONEWAY})')
    return why
THROWN={'Pottery','PotteryPale','Terracotta'}
STREAKFREE={'wax','clay','stone','marble','plaster','ground','glaze'}; ONEWAY=6.
def light(f): a=np.asarray(f.convert('RGB').resize((64,64),Image.BOX)).astype('f')/255; return float(((a**2.2)@np.array([.2126,.7152,.0722])).mean())
def one(f):
    im=Image.open(f).convert('RGB'); k,o=bands(f,None,im); s=[seen(x) for x in o]; L=limits(k); why=[]
    if k not in CAT: why.append('not in assets/materials.json')
    if s[0]<L[0] or s[1]<L[1] or s[0]<.4*s[2]: why.append(f'soft clouds: marks 2-8 mm {s[0]:.3f} (needs {max(L[0],.4*s[2]):.3f}), 8-40 mm {s[1]:.3f} (needs {L[1]:.3f})')
    if CAT.get(k,{}).get('family')=='metal': why+=metal(f,k,im,o[0][0],*o[2][:2],o[1][2])
    why+=foreign(f,k,im); r,a=spot(im); li=light(im)
    if r>4.2 and a>.30: why.append(f'one mark stands out ({r:.1f} times the rest): it shows at every repeat')
    if not .004<=li<=.85: why.append(f'gives back {li*100:.1f} % of the light')
    return k,s,why,sig(im),(r,a,li)
def check(folders,jobs=3,skip=('Food_',),show=False):
    """{name: [why not]}"""
    from multiprocessing import Pool
    fs={}; [fs.setdefault(os.path.basename(f)[5:-14],f) for d in folders for f in sorted(glob.glob(d+'/T_KD_*_BaseColor.jpg'))]; fs={k:f for k,f in fs.items() if not k.startswith(skip)}
    with Pool(jobs) as p: R=list(p.imap(one,fs.values(),4))
    W={k:list(w) for k,_,w,_,_ in R}; same=DOC.get('sameStuff',{}); S={k:g for k,_,_,g,_ in R}
    ks=list(S); X=np.stack([S[k] for k in ks]) if ks else None
    from concurrent.futures import ThreadPoolExecutor
    with ThreadPoolExecutor(jobs) as p: V=list(p.map(lambda i:alike(X[i],X[i+1:]) if i+1<len(ks) else [],range(len(ks))))
    for i,a in enumerate(ks):
        for b,v in zip(ks[i+1:],V[i]):
            if v<=TWIN or same.get(a,'').startswith(b) or same.get(b,'').startswith(a): continue
            W[a].append(f'the same scan as {b} ({v:.2f})'); W[b].append(f'the same scan as {a} ({v:.2f})')
    if show: [print(f"{'FAIL' if W[k] else 'pass'} {k:15} {CAT.get(k,{}).get('family','?'):8} fine {s[0]:.3f} middle {s[1]:.3f} broad {s[2]:.3f} spot {x[0]:.1f}/{x[1]:.2f} light {x[2]*100:.0f} %  {'; '.join(W[k])}") for k,s,_,_,x in sorted(R,key=lambda r:(not W[r[0]],r[0]))]
    return W
