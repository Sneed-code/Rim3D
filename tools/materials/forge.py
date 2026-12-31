"""forge.py [NAME ...]: makes the sheets of assets/materials.json (T_KD_<name>_BaseColor/Normal/ORM, 2048 px) from each material's OWN scan. OUT=<dock folder> (holds textures/).
One function per family; a row in catalogue.py says whose scan, size, colour. mats.py keeps the older recipes. Scans: fetch.py <id>."""
import os,sys,json,numpy as np
HERE=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0,HERE); OUT=os.environ.get('OUT','/home/user/astra/dock'); os.chdir(OUT)
from PIL import Image
import mats as K
from mats import scan,blur,nz,noise,ss,mix,fromh,N
CAT={r['name']:r for r in json.load(open(HERE+'/../../assets/materials.json' if os.path.exists(HERE+'/../../assets/materials.json') else HERE+'/materials.json'))['materials']}
def turned(A,k):
    k%=4
    for _ in range(k): A={q:np.rot90(x) if q!='n' else np.dstack([-np.rot90(x)[...,1],np.rot90(x)[...,0],np.rot90(x)[...,2]]) for q,x in A.items()}
    return A
def z(a): return (a-a.mean())/(a.std()+1e-6)
def slope(n,t):
    """bumps of a set steepness: a scan's own are often too weak to see"""
    s=float(np.hypot(n[...,0],n[...,1]).mean()); n=n*np.array([t/max(s,1e-4)]*2+[1]); return n/np.linalg.norm(n,axis=2,keepdims=True)
def base(r,A,tone,flat=1):
    """the scan's own marks at every size (no broad patches: they repeat) on the wanted colour, with a share of its own colour changes"""
    l=A['c'].mean(2); d=l-blur(l,110)*flat; d=np.clip(z(d),-3.6,3.2); c0=A['c']; m=c0.reshape(-1,3).mean(0); hue=(c0-l[...,None])-(m-m.mean()); hue=hue-np.dstack([blur(hue[...,i],110) for i in range(3)])*flat
    t=np.array(r['color']); return np.clip(t*(1+tone*d)[...,None]+hue*r.get('hue',.5)*min(1.,t.mean()/max(m.mean(),.05)),.008,.96),d
def save(name,c,n,R,mt=0.,ao=None):
    n=n/np.linalg.norm(n,axis=2,keepdims=True); f=lambda v:np.full((N,N),v,'f') if np.isscalar(v) else v; ao=f(1. if ao is None else ao)
    for k,x in(('BaseColor',c),('Normal',n*.5+.5),('ORM',np.dstack([ao,np.clip(R,.05,.98),f(mt)]))): Image.fromarray((np.clip(x,0,1)*255+.5).astype('u1')).save(f'textures/T_KD_{name}_{k}.jpg',quality=94,subsampling=0)
def wood(r):
    A=turned(scan(r['scan']),r.get('turn',0)); c,d=base(r,A,r.get('tone',.15)); l=A['c'].mean(2); fine=np.clip(z(l-blur(l,5)),-3,3); w=noise(120)
    # pores: short dark lines along the board where the scan is darkest; soft early wood lies lower
    st=np.fft.irfft2(np.fft.rfft2(K.rng.random((N,N)).astype('f'))*np.exp(-2*np.pi**2*(np.fft.fftfreq(N)[:,None]**2*9**2+np.fft.rfftfreq(N)[None]**2*.6**2)),(N,N)); por=ss(1.7,2.9,z(st)-.35*d)*ss(.2,.6,noise(40))
    c=c*(.93+.14*w)[...,None]*(1+.045*fine)[...,None]*(1-.42*por)[...,None]
    n=slope(A['n'],r.get('bump',.13))+fromh((.22*d+.20*fine)*r.get('relief',1.)-1.1*por,.55)*[1,1,0]; save(r['name'],c,n,r.get('rough',.5)+.05*(noise(35)-.5)*2-.035*d+.18*por-.02*fine)
def stone(r):
    A=scan(r['scan']); A=turned(A,r.get('turn',0)); c,d=base(r,A,r.get('tone',.13),r.get('flat',1)); l=A['c'].mean(2); fine=np.clip(z(l-blur(l,5)),-3,3); w=ss(.35,.75,noise(110))
    c=c*(.95+.10*w)[...,None]; po=.18 if r['family']=='marble' else 1.; n=slope(A['n'],r.get('bump',.15)*(.4 if po<1 else 1))+fromh((.12*fine+.12*d)*po,.5)*[1,1,0]
    if r.get('rings'):      # thrown on the wheel: fine rings from the fingers, sandy body, a few dark specks
        q_=K.rng.random(N).astype('f'); fr=np.fft.rfftfreq(N); g=np.fft.irfft(np.fft.rfft(q_)*np.exp(-2*np.pi**2*30*fr**2)*(1-np.exp(-2*np.pi**2*900*fr**2)),N); g=np.repeat((g/g.std())[:,None],N,1)*(.4+.6*noise(130))*r['rings']; sa=z(blur(K.rng.random((N,N)).astype('f'),1.5)); sp=ss(2.7,3.4,z(blur(K.rng.random((N,N)).astype('f'),2.6)))
        c=c*(1+.035*sa+.022*g)[...,None]*(1-.40*sp)[...,None]; n=n+fromh(.10*g+.20*sa-.7*sp,1.)*[1,1,0]
    q=.35 if r['family']=='marble' else 1.
    save(r['name'],c,n,r.get('rough',.8)+.10*(noise(30)-.5)-.04*q*d-.03*fine,0,A['a']*.6+.4)
def tiles(sid,name,W=640):
    """a sheet without joints from a scan of laid tiles (8K, about 1/4 mm a pixel): pieces from the middle of the tiles, joined along ragged soft edges. No piece may hold a joint: its rows and columns stay even"""
    Image.MAX_IMAGE_PIXELS=None; d=f"{K.L}/{sid}_8k/{sid}_"; op=lambda k,g=0:np.asarray(Image.open(d+k+'.jpg').convert('L' if g else 'RGB')).astype('f4')/255; c=op('Diffuse'); M=len(c); R=K.rng; low=np.asarray(Image.fromarray((c.mean(2)*255).astype('u1')).resize((M//8,M//8),Image.BOX)).astype('f'); w=W//8; C=[]
    for _ in range(9000):
        y,x=R.integers(0,M//8-w,2); q=low[y:y+w,x:x+w]; m=np.median(q); C.append((max(np.abs(q.mean(0)-m).max(),np.abs(q.mean(1)-m).max())/m,y*8,x*8))
    C.sort(); P=[]
    for e,y,x in C:
        if all(abs(y-b)>W*.45 or abs(x-a)>W*.45 for b,a in P): P.append((y,x))
        if len(P)>=60 or e>.16: break
    src=dict(c=c,n=op('nor_gl')*2-1,r=op('Rough',1),h=op('Displacement',1)); o={k:np.zeros((N,N)+v.shape[2:],'f') for k,v in src.items()}; g=5; st=N/g; yy,xx=np.mgrid[:W,:W]; ed=np.minimum(np.minimum(yy,W-1-yy),np.minimum(xx,W-1-xx)); j=0
    for i in range(g):
        for k in range(g):
            y,x=P[j%len(P)]; j+=1; a=noise(16)[:W,:W]*70+noise(4)[:W,:W]*18; m=ss(0,22,ed-a+8)*(ed>0); Y=(np.arange(W)+int(i*st))%N; X=(np.arange(W)+int(k*st))%N; ix=np.ix_(Y,X)
            for q,v in src.items():
                t=v[y:y+W,x:x+W]; 
                if q!='n': t=t-np.median(t,(0,1))+(np.median(v,(0,1)))      # tiles differ in tone, the body does not
                o[q][ix]=mix(o[q][ix],t,m)
    print(name,sid,len(P),'clean pieces'); o['a']=np.ones((N,N),'f'); return o
def pottery(r):
    """fired clay: the scan of a fired tile gives body, grit and burnt specks; on top turning rings (bumps, hardly colour), pits where grit fell out, darkening from the kiln. Never a scan with streaks both ways: that reads as cloth"""
    A=tiles(r['scan'],r['name']); mm=2.048/r['metres']; c,d=base(r,A,r.get('tone',.09)); l=A['c'].mean(2); fine=np.clip(z(l-blur(l,3)),-3,3); t=np.array(r['color'])
    fr=np.fft.rfftfreq(N); line=lambda a,b:(lambda g:np.repeat((g/g.std())[:,None],N,1))(np.fft.irfft(np.fft.rfft(K.rng.random(N))*(np.exp(-2*np.pi**2*(a*mm)**2*fr**2)-np.exp(-2*np.pi**2*(b*mm)**2*fr**2)),N).astype('f')); wo=((noise(9*mm)-.5)*2.4*mm).astype(int); yy,xx=np.mgrid[:N,:N]; row=lambda g:g[(yy+wo)%N,xx]
    ring=row(line(1.9,6.))*(.35+.65*noise(22*mm)); comb=row(line(.28,.8))*ss(.45,.8,noise(13*mm)); u=r.get('rings',1.)
    a=blur(K.rng.random((N,N)).astype('f'),.32*mm); pit=ss(3.1,3.7,z(a))*ss(.25,.6,noise(20*mm)); a=blur(K.rng.random((N,N)).astype('f'),.75*mm); pit=np.maximum(pit,ss(3.6,4.0,z(a)))
    burn=ss(.52,.92,noise(24*mm)*.75+noise(6*mm)*.25)*r.get('burn',.3); wash=ss(.6,.95,noise(17*mm))
    mid=np.clip(z(blur(l,1.6*mm)-blur(l,8*mm))+.6*z(noise(2.6*mm)),-3,3); gr=np.clip(z(blur(l,.5*mm)-blur(l,2*mm)),-3,3)      # mottle of the body, a thumb wide and a grain wide
    c=mix(c,c*np.array([.52,.50,.52]),burn)*(1+.017*mid+.012*gr)[...,None]*(1+.05*wash)[...,None]*(1+.006*ring*u)[...,None]*(1-.42*pit)[...,None]
    n=slope(A['n'],r.get('bump',.08))+fromh(ring*u*.42+comb*u*.02+.10*fine+.14*gr+.35*mid-1.5*pit,.5)*[1,1,0]
    save(r['name'],c,n,r.get('rough',.78)+.05*np.clip(d,-2,2)*-.5+.10*(noise(8*mm)-.5)-.10*burn+.10*pit-.018*mid-.02*gr,0,1-.35*pit)
marble=clay=thatch=rust=ground=stone
def hair(n,lo,hi,ang,seed,bend=.0):
    """n single thin scratches, ang = main direction in degrees (spread 25), lo..hi pixels long; drawn once, wraps round"""
    from PIL import ImageDraw; R=np.random.default_rng(seed); q=Image.new('L',(N,N)); D=ImageDraw.Draw(q)
    for _ in range(n):
        x,y=R.random(2)*N; t=np.radians(ang+R.normal()*25 if R.random()<.8 else R.random()*180); L=lo*(hi/lo)**(R.random()**2); u=np.linspace(-.5,.5,7); c=R.normal()*bend; px=x+L*(u*np.cos(t)-c*u*u*np.sin(t)); py=y+L*(u*np.sin(t)+c*u*u*np.cos(t)); v=int(60+195*R.random()**2)
        for ox in(-N,0,N):
            for oy in(-N,0,N):
                if -L<x+ox<N+L and -L<y+oy<N+L: D.line(list(zip(px+ox,py+oy)),fill=v,width=1)
    return np.asarray(q).astype('f')/255
def metal(r):
    """Metal reads as metal through its SHINE, not through its colour: smooth rubbed ground (gloss 'rough') with fine scratches, next to dull tarnished ground (gloss 'dull') that carries the scan's own skin.
    tarnish = share of the sheet that is dull; hammer / cast = the shape the tool or the mould left; rust = share with rust in the lows; green = verdigris in the lows"""
    A=turned(scan(r['scan']),r.get('turn',0)); l=A['c'].mean(2); d=np.clip(z(l-blur(l,40)),-3,3); fine=np.clip(z(l-blur(l,4)),-3,3); seed=int(K.rng.integers(1<<30)); mm=2.048/r['metres']      # pixels per mm
    pa=r.get('patch',1.); f=z(noise(26*pa*mm))*.55+z(noise(9*pa*mm))*.4+r.get('speck',.38)*d; f=f-f.mean(); e=np.quantile(f,1-r['tarnish']); so=r.get('soft',1.); k=ss(e-.60*so,e+.66*so,f)      # an edge that follows the scan's marks
    q=hair(int(2600*r['metres']**2),8*mm+4,90*mm,r.get('ang',12),seed,.3); q2=hair(int(5200*r['metres']**2),3*mm+3,22*mm,r.get('ang',12)+70,seed+1,.8); sc=r.get('scratch',.3); lines=np.clip(q+q2*.8,0,1)
    b=r.get('brush',0.); br=0.
    if b: g=K.rng.random((N,N)).astype('f'); br=z(np.fft.irfft2(np.fft.rfft2(g)*np.exp(-2*np.pi**2*(np.fft.fftfreq(N)[:,None]**2*.7**2+np.fft.rfftfreq(N)[None]**2*70**2)),(N,N)))+.6*z(np.fft.irfft2(np.fft.rfft2(np.roll(g,99,0))*np.exp(-2*np.pi**2*(np.fft.fftfreq(N)[:,None]**2*2.6**2+np.fft.rfftfreq(N)[None]**2*150**2)),(N,N))); br=np.clip(br/1.17,-3,3)*b
    low=ss(1.2,2.6,-fine-.4*d)*k                                              # pits only where it is dull
    t1,t2=np.array(r['color']),np.array(r['tarnishColor']); c=mix(t1*np.ones((N,N,3)),t2*np.ones((N,N,3)),k*(.80+.20*noise(14*mm)))
    c=c*(1+(.012+1.15*r.get('skin',.030)*k)*d+(.008+r.get('skin',.030)*k)*fine+.012*br*(1-k))[...,None]*(1-13.*r.get('skin',.030)*low)[...,None]; c=mix(c,np.minimum(t1*1.10,.95)*np.ones((N,N,3)),np.clip(lines*sc*k*1.2,0,.7))
    R=(r['rough']+.030*d+.022*fine+.045*br+lines*.34*sc)*(1-k)+(r.get('dull',.56)+.055*d+.045*fine-.30*lines*sc)*k+.10*low
    h=-lines*sc*.45+.10*br+k*(.16*fine+.14*d)-.9*low; m=1-.12*k; big=0.
    if r.get('hammer'): 
        P=np.random.default_rng(seed+2).random((int((r['metres']*1000/r['hammer'])**2),2))*N; from scipy.spatial import cKDTree; X=np.stack(np.meshgrid(np.arange(0,N,2),np.arange(0,N,2)),-1).reshape(-1,2); dd,_=cKDTree(P,boxsize=N).query(X); dd=dd.reshape(N//2,N//2).astype('f')/(r['hammer']*mm*.62); H=np.asarray(Image.fromarray(np.minimum(dd,1.4)**2).resize((N,N),3)); big=blur(H,2.6*mm)*r['hammer']*mm*.020*r.get('beat',1.)*(ss(.55,.85,noise(60*mm)) if r.get('beat',1.)<1 else 1)      # overlapping flat dents of the hammer
    if r.get('cast'): big=(z(noise(1.5*mm))*.32+z(noise(4.2*mm))*.55)*mm*r['cast']      # skin of the mould: soft grains and dents, no dust
    if r.get('spangle'):
        P=np.random.default_rng(seed+3).random((int((r['metres']*1000/14)**2),2))*N; from scipy.spatial import cKDTree; X=np.stack(np.meshgrid(np.arange(N),np.arange(N)),-1).reshape(-1,2)+np.stack([(noise(3*mm)-.5)*9*mm,(noise(3*mm)-.5)*9*mm],-1).reshape(-1,2); _,ix=cKDTree(P,boxsize=N).query(np.mod(X,N-1e-3),workers=2); v=np.random.default_rng(seed+4).random(len(P)).astype('f')[ix].reshape(N,N)-.5; c=c*(1+r['spangle']*v)[...,None]; R=R+.12*v      # zinc crystals: each one shines another way
    if r.get('rust'):
        g=ss(np.quantile(f,1-r['rust']*1.0),np.quantile(f,1-r['rust']*.45),f+.25*fine); u=scan('Rust007'); w=np.clip(z(u['c'].mean(2)-blur(u['c'].mean(2),60)),-3,3); rc=mix(np.array([.30,.165,.10])*np.ones((N,N,3)),np.array([.44,.235,.12])*np.ones((N,N,3)),ss(-1,1.4,w)); c=mix(c,rc,g*.92); R=mix(R,.80+.05*w,g); m=m*(1-g); h=h+g*(.9+.35*w)
    if r.get('green'): g=ss(.50,.9,k*.5+.6*noise(11*mm)*k+.05*fine)*r['green']; c=mix(c,np.array([.25,.36,.31])*np.ones((N,N,3))*(1+.07*fine)[...,None],g); R=mix(R,.75+.04*fine,g); m=m*(1-.8*g)
    save(r['name'],c,slope(A['n'],.02+.03*k.mean())*[1,1,1]+fromh(h,.42)*[1,1,0]+(fromh(big,1.)*[1,1,0] if not np.isscalar(big) else 0),np.clip(R,.09,.93),m,1-.4*low)
def paint(r):
    A=turned(scan(r['scan']),r.get('turn',0)); l=A['c'].mean(2); d=np.clip(z(l-blur(l,60)),-3,3); fine=np.clip(z(l-blur(l,5)),-3,3); t=np.array(r['color']); brush=np.fft.irfft2(np.fft.rfft2(K.rng.random((N,N)).astype('f'))*np.exp(-2*np.pi**2*(np.fft.fftfreq(N)[:,None]**2*40**2+np.fft.rfftfreq(N)[None]**2*1.6**2)),(N,N)); brush=z(brush)*(1. if r.get('bare')=='wood' else .15)      # wood is painted with a brush, steel is sprayed
    B=scan('Metal027'); g=np.clip(z(B['n'][...,0]),-3,3); ch=np.zeros((N,N),'f')
    if r.get('mask')=='red': sat=A['c'][...,0]-A['c'][...,1]; ch=ss(.55,.32,sat/np.percentile(sat,80))*r.get('chips',1.)
    if r.get('mask')=='green': gr=A['c'][...,1]; ch=ss(.62,.42,gr/np.percentile(gr,75))*r.get('chips',1.)
    cz=0.; en=r['family']=='glaze' or r.get('craze')
    if en: mm=2.048/r['metres']; pt=ss(.35,.75,noise(90)); cz=np.maximum(K.crackle(int(r['metres']*70),7)*pt,K.crackle(int(r['metres']*190),8,.07)*.6*(1-pt))*r.get('craze',.5); sq=hair(int(1500*r['metres']**2),6*mm,60*mm,20,int(K.rng.integers(1<<30)),.4); d=d*.3; brush=brush*.25
    own=(1-ch)*(d*.035+fine*.035)*(.15 if en else 1); c=t*((.95+.10*noise(120)) if not en else (.985+.03*noise(120)-.22*cz))[...,None]*(1+own+.022*brush+.03*g*(1-ch))[...,None]; R=r.get('rough',.40)+.10*(noise(28)-.5)-.03*fine+.03*brush+.03*g
    mt=0.; h=.10*brush+.12*g+.10*fine
    if en: R=r['rough']+.03*g+.30*cz+r.get('lines',1.)*.30*sq+.04*fine; h=-.35*cz-r.get('lines',1.)*.12*sq+.03*g
    if r.get('under'):
        U=scan('Metal015' if r['bare']=='metal' else 'rough_wood'); u=U['c'].mean(2); u=np.clip(z(u-blur(u,60)),-3,3); edge=ss(.15,.5,ch)*ss(.95,.6,ch); c=mix(c,np.array(r['under'])*(1+.16*u)[...,None],ch); c=c*(1-.22*edge)[...,None]; R=mix(R,.5+.06*u,ch); mt=ch*.85 if r['bare']=='metal' else 0.; h=h-1.6*blur(ch,1.2)+.25*u*ch
    save(r['name'],c,slope(A['n'],r.get('bump',.05))+fromh(h,.5)*[1,1,0],R,mt)
def glaze(r): r.setdefault('mask',None); paint(r)
def cloth(r):
    A=scan(r['scan']); c,d=base(r,A,r.get('tone',.12)); l=A['c'].mean(2); fine=np.clip(z(l-blur(l,4)),-3,3); w=noise(140); f=ss(.5,.9,noise(60))
    c=c*(.94+.12*w)[...,None]*(1+.05*fine)[...,None]*(1-.07*f)[...,None]; n=slope(A['n'],r.get('bump',.24))
    if r.get('quilt'):      # sewn in diamonds: padded between the seams, a stitch every 4 mm
        k=r['quilt']; y,x=np.mgrid[:N,:N].astype('f')/N*k; u,v=np.abs((x+y)%1-.5),np.abs((x-y)%1-.5); e=.5-np.maximum(u,v); st=ss(.035,.012,e); pad=np.sqrt(np.clip(np.cos(np.pi*u)*np.cos(np.pi*v),0,1)); al=np.where(u>v,x-y,x+y); dash=ss(-.2,.2,np.sin(al*2*np.pi*12)); c=c*(1-.38*st*(1-dash)-.10*st+.08*pad)[...,None]; n=n+fromh(pad*20+st*dash*2.2,1.)*[1,1,0]
    if r.get('threads'):      # tight plain weave: threads of so many mm, each with its own thickness and tone; soft creases and salt marks, no pattern of its own
        k=int(r['metres']*1000/r['threads']/2)*2; y,x=np.mgrid[:N,:N].astype('f')/N*k; u=K.rng.normal(size=(2,k)).astype('f'); wx=(noise(9)-.5)*.5; y=y+wx; x=x+np.roll(wx,501,0); i,j=np.floor(x).astype(int)%k,np.floor(y).astype(int)%k; fx,fy=x%1-.5,y%1-.5; over=(i+j)%2==0; tw=np.where(over,np.sqrt(np.clip(1-3.4*fx**2,0,1))*np.cos(np.pi*fy*.8),np.sqrt(np.clip(1-3.4*fy**2,0,1))*np.cos(np.pi*fx*.8)); tv=np.where(over,u[0][i],u[1][j]); sl=z(noise(26)); t=np.array(r['color'])
        cr=1-np.abs(z(noise(60)))*1.; cr=np.clip(cr,0,1)**5*ss(.4,.8,noise(90)); salt=ss(.62,.9,noise(55)*.7+noise(12)*.3); c=t*((.84+.20*tw)*(1+.055*tv)*(1+.022*np.clip(sl,-2.5,2.5))*(1+.048*np.clip(z(noise(9)),-2.5,2.5))*(1-.05*cr))[...,None]; c=mix(c,np.minimum(t*1.16,.95)*np.ones_like(c),salt*.16); n=fromh(tw*(1+.12*tv)*1.15+cr*2.2,.5); d=d*0; fine=fine*0+z(noise(1.2))*.5
    save(r['name'],c,n+fromh(.12*fine,.5)*[1,1,0],r.get('rough',.86)+.06*(noise(30)-.5)-.03*fine-.08*r.get('gloss',0)*d,r.get('metal',0),A['a']*.7+.3)
mail=cloth
def evened(A):
    """takes streaks along the two axes out of a scan (cloth behind it, stripes of the camera): no direction keeps more than the others have"""
    q=np.fft.fftfreq(N)*N; fx,fy=np.meshgrid(q,q); r=np.hypot(fx,fy); an=np.minimum(np.degrees(np.arctan2(np.abs(fy),np.abs(fx))),90-np.degrees(np.arctan2(np.abs(fy),np.abs(fx)))); b=np.clip(np.log2(np.maximum(r,1))*3,0,32).astype(int); near=an<14; g=np.ones((N,N),'f'); F=np.fft.fft2(A['c'].mean(2)); P=np.abs(F)
    for i in range(33):
        m=b==i
        if (m&~near).sum()>20 and (m&near).sum(): g[m&near]=np.minimum(1.,np.median(P[m&~near])/(P[m&near]*.9+1e-9))
    f=lambda a:np.fft.ifft2(np.fft.fft2(a)*g).real.astype('f'); return {k:(np.dstack([f(v[...,i]) for i in range(v.shape[2])]) if v.ndim==3 else f(v)) for k,v in A.items()}
def leather(r):
    A=turned(scan(r['scan']),r.get('turn',0)); A=evened(A) if r.get('even') else A; c,d=base(r,A,r.get('tone',.13)); l=A['c'].mean(2); fine=np.clip(z(l-blur(l,5)),-3,3); nb=A['n']; cav=np.clip(z(blur(A['h'],1.)-blur(A['h'],9)),-3,3); rub=ss(.55,.85,noise(75))
    c=c*(.92+.16*noise(130))[...,None]*(1+.05*fine+.05*cav+.09*rub)[...,None]; n=slope(nb,r.get('bump',.17))
    if r.get('pores'): po=z(np.fft.irfft2(np.fft.rfft2(K.rng.random((N,N)).astype('f'))*np.exp(-2*np.pi**2*(np.fft.fftfreq(N)[:,None]**2*7**2+np.fft.rfftfreq(N)[None]**2*.9**2)),(N,N))); po=ss(1.9,3.,po)*ss(.25,.7,noise(60)); c=c*(1-.45*po)[...,None]; n=n-fromh(po*.9,1.)*[1,1,0]      # pores along the bone
    save(r['name'],c,n+fromh(.10*fine+.10*d,.5)*[1,1,0],r.get('rough',.52)+.09*(noise(24)-.5)-.09*rub-.03*cav+.02*fine)
rubber=plastic=paper=bone=leather
def make(k):
    global scan
    import zlib; r=CAT[k]; K.rng=np.random.default_rng(zlib.crc32(k.encode())); K.O='textures/'
    if r.get('rep',1)>1:      # the scan is smaller than the sheet: laid twice
        n=r['rep']; real=K.scan; scan=lambda s:{q:np.tile(np.asarray(x)[::n,::n],(n,n)+(1,)*(x.ndim-2)) for q,x in real(s).items()} if s==r['scan'] else real(s)
    else: scan=K.scan
    if r.get('recipe')=='mats':
        if k in K.J: K.J[k]()
        else: return k+' kept'
    else: globals()[r.get('recipe') or r['family']](r)
    if r.get('recipe')!='pottery' and not r.get('threads') and not r['scan'].startswith('none'): import enrich; enrich.go(k)      # tiles have joints: their scan is no source of extra marks
    return k+' made'
if __name__=='__main__':
    from multiprocessing import Pool
    ks=sys.argv[1:] or [k for k in CAT if CAT[k].get('recipe')!='kept']
    with Pool(int(os.environ.get('N','3'))) as p: [print(x,flush=True) for x in p.imap_unordered(make,ks,1)]
