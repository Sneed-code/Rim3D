"""Coil shotgun sounds: recorded layers (CC0 / CC-BY, see sources.json) + synthesis. numpy + ffmpeg only.
usage: python3 build.py [cue ...]      SNDLIB = the game's ThirdParty/Sounds folder"""
import sys, zlib, functools, json
from lib import *
T2=2*np.pi
used={}
CUE=None
@functools.lru_cache(maxsize=64)
def raw(p): return load(B+p)
def src(p,t=0,d=None):
    q=FA+p+'P.wav' if p[1:2]=='_' or '/' in p and p.split('/')[1][1:2]=='_' else p
    used.setdefault(q,set()).add(CUE); x=raw(q); return x[int(t*R):None if d is None else int((t+d)*R)].copy()
FA='oga-firearms/Prepared SFX Library/'
def fs(i,t=0,d=None): return src(f'freesound/{i}.mp3',t,d)
def ki(n,t=0,d=None): return src(f'kenney-impact/Audio/impact{n}.ogg',t,d)
def tm(d): return np.arange(int(d*R))/R
def ph(f): return T2*np.cumsum(f)/R
def nz(x): return x/(np.abs(x).max()+1e-12)
def onset(x,k=.12):
    i=np.argmax(np.abs(x)>=k*np.abs(x).max()); return x[max(0,i-6):]
def dec(x,tau,a=0): return x*np.exp(-np.maximum(0,np.arange(len(x))/R-a)/tau)
def add(y,x,t=0,g=1):
    k=int(t*R); m=min(len(x),len(y)-k)
    if m>0: y[k:k+m]+=g*x[:m]
def fade(x,a=.0002,b=.02):
    x=x.copy(); n=max(1,int(a*R)); m=max(1,int(b*R)); x[:n]*=np.linspace(0,1,n); x[-m:]*=.5+.5*np.cos(np.linspace(0,np.pi,m)); return x
def rate(x,r):
    "variable speed read, r = speed per output sample (wraps)"
    p=np.cumsum(r)%(len(x)-2); return np.interp(p,np.arange(len(x)),x)
def pitch(x,f): return np.interp(np.arange(0,len(x)-1,f),np.arange(len(x)),x)
def comp(x,thr=.25,ratio=3,rel=.06):
    h=48; m=-(-len(x)//h); e=np.abs(np.pad(x,(0,m*h-len(x)))).reshape(m,h).max(1); o=np.empty(m); s=0; r=np.exp(-h/R/rel)
    for i in range(m): s=max(e[i],s*r); o[i]=s
    g=np.where(o>thr,(np.maximum(o,1e-9)/thr)**(1/ratio-1),1); return x*np.interp(np.arange(len(x)),np.arange(m)*h,g)
def drive(x,k):
    "tanh with 4x oversampling"
    N=len(x); X=np.fft.rfft(x); u=np.fft.irfft(X,4*N)*4; return np.fft.irfft(np.fft.rfft(np.tanh(u*k)/np.tanh(k))[:N//2+1],N)/4
def master(x,pk=-1): 
    x=band(x,22,0); return x*10**((pk-tp(x))/20)
def arcs(rng,d,dens,lo=1500,g=lambda u:1):
    "grains cut from Tesla-coil, high-voltage arc and spark recordings; dens(u)=grains/s"
    y=np.zeros(int(d*R)); pool=[('362975',9),('210878',4),('266106',2.2)]; t=0
    while t<d:
        u=t/d; i,L=pool[rng.integers(3)]; L2=rng.uniform(.008,.045); s=fs(i,rng.uniform(.3,L),L2+.02); s=band(pitch(s,rng.uniform(.8,1.7)),lo); s=nz(s)*np.hanning(2*len(s))[len(s):]
        add(y,s,t,rng.uniform(.25,1)*g(u)); t+=rng.exponential(1/max(dens(u),.5))
    return y
def clunk(rng,w=1.,f=1.):
    "relay + heavy steel contact with body"
    y=np.zeros(int(.35*R)); a=[(K22,3.353),(K22,4.261),(K17,3.147),(K17,3.994),(K22,4.82)][rng.integers(5)]
    add(y,nz(onset(src(a[0],a[1]-.005,.13))),0,.8); add(y,dec(nz(pitch(onset(ki(f'Metal_medium_00{rng.integers(5)}',0,.3)),f*rng.uniform(.72,.85))),.05),.001,.5)
    add(y,dec(nz(pitch(onset(ki(f'Plate_heavy_00{rng.integers(5)}',0,.3)),f*rng.uniform(.6,.75))),.07),.002,.45*w)
    t=tm(.2); add(y,np.sin(ph(rng.uniform(62,88)+70*np.exp(-t/.02)))*np.exp(-t/.045),0,.32*w); return fade(y)
K22='Model 12/K_22'; K17='Model 12/K_17'; W24='Tikka/W_24'
def click(rng,f=1.):
    a=[(W24,4.04),(W24,4.36),(W24,4.60),(K22,3.28),(K17,3.08)][rng.integers(5)]; return fade(nz(pitch(onset(band(src(a[0],a[1],.09),500)),f*rng.uniform(.95,1.1))),b=.03)
def ping(rng,f,tau=.12,d=.6):
    t=tm(d); return sum(a*np.sin(T2*f*r*t+rng.uniform(0,6))*np.exp(-t/(tau/r**.5)) for r,a in [(1,1),(2.76,.5),(5.4,.28),(8.93,.12)])
F0=110.; WH=2960.; BANKS=(.36,.74,1.12)
def core(rng,f0,wh,bright,am,grit,eng):
    "the coil voice. all arguments are per-sample arrays"
    n=len(f0); p=ph(f0); dr=rng.uniform(0,6,8)
    # growl: FM pair, detuned, folded harmonics get opened by 'bright'
    g=np.sin(p+dr[0]+(1.2+3.2*bright)*np.sin(p*2+dr[1]))+.8*np.sin(p*1.0+T2*.5*np.arange(n)/R+(1+2.5*bright)*np.sin(p*3+dr[2]))
    lowp=band(g,55,700); hip=band(g,700,5200)
    sub=np.sin(p*.5+dr[3])
    pw=ph(wh); w=np.sin(pw+dr[4]+.35*np.sin(p*.25))+.45*np.sin(pw*1.5+dr[5])+.22*np.sin(pw*2.0125+dr[6])
    # recorded machine, speeded up with the coils: gives the spool real irregularity
    e=nz(band(fs('186937',.4,4.2),140,3500)); m=rate(e,eng)
    return am*(.55*lowp+.95*bright*hip+.24*sub)+grit*m*(.5+.5*am)+.20*(.35+.65*bright)*w
def charge(rng,k):
    d=1.27; t=tm(d); u=np.clip(t/1.2,0,1); st=sum(1/(1+np.exp(-(t-b)/.012)) for b in BANKS)
    f0=F0*.5*(1+.10*u+st*.18+.36*u**2.2); f0*=F0/f0[int(1.2*R)]; f0=np.minimum(f0,F0)*(1+.002*rng.standard_normal())
    wh=WH*(.2+.8*(1-np.exp(-2.3*u))/(1-np.exp(-2.3)))
    am_r=6+18*u**1.4; am=1-(.6-.25*u)*(.5+.5*np.cos(ph(am_r)))
    br=.12+.88*u**1.5
    y=core(rng,f0,wh,br,am,.42*np.ones_like(t),.45+1.25*u**1.2)*(.16+.84*u**1.15)
    y=.55*y+band(arcs(rng,d,lambda v:3+42*v**2,g=lambda v:.15+.5*v),1200)*.34
    for i,b in enumerate(BANKS):
        add(y,clunk(rng,.8+.25*i,.95+.07*i),b,.44+.1*i); add(y,ping(rng,WH/3*[.75,1,1.5][i]/2,.16),b+.002,.055+.012*i)
        add(y,band(nz(fs('160421',.31+rng.uniform(0,.1),.07)),1800)*np.exp(-tm(.07)/.02),b+.001,.16+.05*i)
    add(y,click(rng),0,.35)
    y=drive(comp(y,.3,2.2),1.25); return fade(y,.002,.07)
def loopify(x,L,xf=.35,same=False):
    n=int(L*R); m=int(xf*R); y=x[:n].copy(); a=np.sin(np.linspace(0,np.pi/2,m)); b=1-a*a if same else np.sqrt(1-a*a); a=a*a if same else a; y[:m]=x[:m]*a+x[n:n+m]*b; return y
def hold(rng,k):
    # sneed took the old "zzzz" out, so this is low, breathing and quiet: little above 5 kHz
    L=2.; d=L+.4; t=tm(d); o=np.ones_like(t)
    y=core(rng,F0*o,WH*(1+.0015*np.sin(T2*1.5*t)),.42*o,1-.22*(.5+.5*np.cos(T2*12*t))-.05*(.5+.5*np.cos(T2*1*t)),.3*o,1.7*o)
    y=.5*y+arcs(rng,d,lambda v:5,g=lambda v:.3)*.2; y=drive(y,1.1); return loopify(band(y,30,7000),L,same=True)  # tones fit the loop exactly, so a straight crossfade keeps their level
def over(rng,k,loop=False):
    d=2.4 if loop else 1.6; t=tm(d); u=np.ones_like(t) if loop else t/d
    nw=np.interp(t,np.linspace(0,d,int(d*14)+2),rng.standard_normal(int(d*14)+2))
    f0=F0*(1+.42*u**1.6)*(1+.035*u*nw); wh=WH*(1+.38*u**1.5)*(1+.012*u*nw)
    g=(ph(24-8*u+5*nw*u)/T2)%1; am=np.where(g<.62,1,1-.75*u); am=band(am,0,90)
    y=core(rng,f0,wh,.75+.5*u,am,.55+.3*u,1.7+.9*u)*(.62+.38*u)
    y=.55*y+arcs(rng,d,lambda v:(90 if loop else 25+80*v),g=lambda v:(.8 if loop else .3+.6*v))*.42
    # warning: two-tone coil chirp, eighth-of-a-second pulses
    pu=((t*8)%1<.4)*1.; y+=.10*(.4+.6*u)*band(pu,0,120)*np.sin(ph(np.where((t*4)%1<.5,1760,2217)*o1(t)))
    s=fs('79577',1.0,d+.1); y+=.16*u**2*nz(band(s,2500))[:len(t)]
    y=drive(comp(y,.35,2),1.6); return loopify(y,2.) if loop else fade(y,.004,.06)
def o1(t): return np.ones_like(t)
SH=[('Model 12/K_22',.83),('Mossberg/N_26',.77),('Nova/O_17',.68),('Mossberg/N_26',4.56),('Nova/O_17',3.69),('Model 12/K_17',7.04)]
RF=[('Mosin Nagant/M_26',1.12),('Mosin Nagant/M_26',6.09),('SKS/U_19',2.60),('SKS/U_19',8.0),('Mosin Nagant/M_26',10.73),('SKS/U_19',12.77)]
def shell(p,d):
    x=nz(onset(src(p[0],p[1]-.02,d+.03),.2)); n=int(d*R); return np.pad(x,(0,max(0,n-len(x))))[:n]
def zap(rng,a,b,tau,d,idx=3):
    t=tm(d); f=b+(a-b)*np.exp(-t/tau); p=ph(f*rng.uniform(.95,1.05)); return np.sin(p+idx*np.exp(-t/(tau*2))*np.sin(p*1.414))*np.exp(-t/(tau*1.8))
def pellets(rng,n,spread):
    y=np.zeros(int((spread+.03)*R))
    for i in range(n):
        L=int(R*rng.uniform(.0003,.0009)); w=np.r_[np.linspace(1,-1,L),np.zeros(8)]; w=w+.5*rng.standard_normal(len(w))*np.exp(-np.arange(len(w))/L)
        a=spread*rng.random()**1.4; add(y,w,a,rng.uniform(.4,1)*np.exp(-a/spread))
    return y
def shot(rng,k,full):
    d=2.6 if full else 1.0; y=np.zeros(int(d*R)); t=tm(d)
    s1,s2=SH[k%6],SH[(k+2)%6]; r1=RF[k%6]
    # 1 crack: real reports, tops only, very short
    c=dec(band(shell(s1,.3),1100),.022 if not full else .03,.002)+.8*dec(band(shell(r1,.3),1800),.016,.001)
    add(y,c,0,.85 if full else .75)
    # 2 body: real shotgun mids and lows
    b=dec(band(shell(s1,.8),90,1700),.08 if not full else .16,.01)+.7*dec(band(shell(s2,.8),80,1200),.06 if not full else .16,.01)
    add(y,b,.0008,.8 if not full else 1.0)
    # 3 magnet: rail snap falling through the mids, one for each bank that lets go
    st=[(0,1.)] if not full else [(0,1.),(.017,.7),(.036,.55)]
    for i,(a,g) in enumerate(st):
        add(y,zap(rng,4200-500*i,230-40*i,.011+.004*i,.14),a,.5*g); add(y,band(nz(fs('160421',.3+.12*k%.9,.09)),1500)*np.exp(-tm(.09)/.018),a+.0005,.35*g)
    # 4 pressure
    j=rng.uniform(.9,1.12); f=j*((58+95*np.exp(-t/.016)) if not full else (47+110*np.exp(-t/.032))); add(y,np.sin(ph(f)+rng.uniform(-.3,.3))*(1-np.exp(-t/.0012))*np.exp(-t/(.045 if not full else .13)),0,.40 if not full else .55)
    # punch: the 110-300 Hz shove small speakers can still play
    add(y,drive(np.sin(ph(j*(118+190*np.exp(-t/.02)))+rng.uniform(-.4,.4)),2.)*np.exp(-t/(.035 if not full else .075)),.0006,.34 if not full else .5)
    if full:
        can=nz(onset(fs('621003',0,1.8),.15)); add(y,dec(band(can,85,3200),.3),.004,.6)
        add(y,dec(nz(onset(fs('441373',0,.5),.2)),.12),.002,.35)
    # 5 the load leaving: 12 small shock waves
    add(y,pellets(rng,12 if not full else 26,.03 if not full else .075),.0015,.34)
    # 6 coil ringing down after the discharge
    q=np.exp(-t/(.10 if not full else .42)); w=np.sin(ph((900 if not full else 2960)*np.exp(-t/(.5 if not full else .38))+140)); add(y,w*q*(1-np.exp(-t/.02)),0,.05 if not full else .075)
    add(y,ping(rng,rng.uniform(610,690)*(1 if not full else .62),.07 if not full else .2,.9),.003,.06)
    if full:
        add(y,arcs(rng,1.3,lambda v:70*(1-v)**2+2,g=lambda v:(1-v)**1.5),.05,.20)
        s=band(fs('79577',1.2,1.4),2200); n=len(s)/R; e=tm(len(s)/R+.001)[:len(s)]; add(y,nz(s)*np.exp(-e/.33)*(1-np.exp(-e/.12)),.16,.10)
        tail=band(shell(r1,2.2),50,2600); add(y,tail*np.clip(tm(2.2)[:len(tail)]/.09,0,1),.0,1.25)
        tail=band(shell(SH[(k+3)%6],2.),50,2200); add(y,tail*np.clip(tm(2.)[:len(tail)]/.12,0,1),.021,.6)
    else:
        tail=band(shell(r1,.95),70,2600); add(y,tail*np.clip(tm(.95)[:len(tail)]/.06,0,1),0,.8)
    add(y,clunk(rng,.6),.085 if not full else .15,.16 if not full else .13)
    a=np.abs(y).max(); y=y/a
    y=comp(y,.13 if full else .28,4.2 if full else 2.6,.10 if full else .05); y=drive(nz(y),2.6 if full else 1.7)
    return fade(y,.00004,.35 if full else .2)
def seat(p,t,d,rng): return fade(nz(pitch(src(p,t,d),rng.uniform(.9,1.02))),.004,.03)
def vent(rng,k):
    d=.95; y=np.zeros(int(d*R)); add(y,click(rng),0,.6); add(y,clunk(rng,.5,1.15),.012,.5)
    s=nz(band(fs('79577',.6+.35*k,.9),1100,9500)); e=tm(.9)[:len(s)]; add(y,s*(1-np.exp(-e/.012))*(.75*np.exp(-e/.09)+.35*np.exp(-e/.3)),.02,.75)
    t=tm(.5); add(y,np.sin(ph(900*np.exp(-t/.16)+90))*np.exp(-t/.15),.02,.07); add(y,ping(rng,1650*rng.uniform(.95,1.05),.05),.13,.05)
    add(y,clunk(rng,.35,1.3),.70,.35); return fade(drive(y,1.3),b=.05)
def drag(rng,d,up=1):
    x=src('cues/Gun_Switch/%d.wav'%rng.integers(3),0,.5); y=nz(band(rate(nz(x),np.ones(int(d*R))*rng.uniform(1.1,1.5)),350,7000)); s=nz(band(src(K22,4.70,.13),700)); add(y,pitch(s,.8),d*.25,.5)
    u=np.linspace(0,1,len(y)); return y*np.sin(np.pi*u)**.6
def cellout(rng,k):
    y=np.zeros(int(.72*R)); add(y,click(rng),0,.7); add(y,clunk(rng,.4,1.2),.03,.6)
    t=tm(.42); add(y,(np.sin(ph(420*np.exp(-t/.13)+45))+.4*np.sin(ph(1260*np.exp(-t/.13)+140)))*np.exp(-t/.14),.035,.18)
    s=nz(band(fs('79577',.9+.2*k,.16),1800)); add(y,s*np.exp(-tm(.16)[:len(s)]/.045),.05,.28)
    add(y,drag(rng,.3),.12,.33); add(y,nz(pitch(onset(ki(f'Soft_medium_00{k%5}',0,.2)),.9)),.44,.3); return fade(drive(y,1.2),b=.1)
def cellin(rng,k):
    y=np.zeros(int(1.0*R)); add(y,nz(onset(ki(f'Plate_light_00{k%5}',0,.12))),0,.22); add(y,drag(rng,.2),.02,.4)
    add(y,clunk(rng,1.2,.85),.225,1.); add(y,clunk(rng,.5,1.25),.275,.4)
    add(y,band(nz(fs('160421',1.74,.08)),1800)*np.exp(-tm(.08)/.02),.235,.22)
    t=tm(.6); f=rng.uniform(.88,1.12)*(55+75*(1-np.exp(-t/rng.uniform(.09,.16)))); w=np.sin(ph(f*2)+1.5*np.sin(ph(f*4)))+.35*np.sin(ph(f*13.5)); add(y,w*np.sin(np.pi*np.clip(t/.6,0,1))**.8*np.exp(-t/.3),.27,.12)
    return fade(drive(y,1.3),b=.15)
def prime(rng,k):
    "the coil sleeve racked back, then home"
    y=np.zeros(int(.62*R)); a=[(K22,3.281,4.698),(K17,3.08,3.917),(K22,4.23,4.77)][k%3]
    add(y,nz(src(a[0],a[1],.2)),0,.8); add(y,clunk(rng,.6,1.05),.085,.55); add(y,nz(src(a[0],a[2],.25)),.24,.9); add(y,clunk(rng,1.,.9),.335,.8)
    add(y,ping(rng,493,.18),.337,.07); add(y,band(nz(fs('160421',.4,.05)),2000)*np.exp(-tm(.05)/.012),.34,.12); return fade(drive(y,1.25),b=.1)
def dry(rng,k):
    y=np.zeros(int(.42*R)); add(y,click(rng,1.05),0,.9); add(y,click(rng,.85),.021,.55); add(y,nz(onset(ki(f'Wood_medium_00{k%5}',0,.12))),.002,.2)
    t=tm(.3); add(y,(np.sin(ph(300*np.exp(-t/.05)+70))+.3*np.sin(ph(1500*np.exp(-t/.05)+300)))*np.exp(-t/.05),.03,.07)
    add(y,arcs(rng,.2,lambda v:18*(1-v)+1,2500,lambda v:1-v),.05,.05); return fade(drive(y,1.2),b=.08)
CUES={'Charge':(charge,3,-1),'HoldLoop':(hold,1,-6),'Overcharge':(over,2,-1),'OverchargeLoop':(lambda r,k:over(r,k,True),1,-3),'Shot_Low':(lambda r,k:shot(r,k,0),5,-1),'Shot_Full':(lambda r,k:shot(r,k,1),5,-1),
 'Vent':(vent,3,-3),'CellOut':(cellout,3,-3),'CellIn':(cellin,3,-2),'Prime':(prime,3,-2),'Dry':(dry,3,-4)}
def write(p,x):
    os.makedirs(os.path.dirname(p),exist_ok=True); r=np.random.default_rng(0); q=x*32767+r.random(x.shape)-r.random(x.shape)
    w=wave.open(p,'wb'); w.setnchannels(1 if x.ndim==1 else 2); w.setsampwidth(2); w.setframerate(R); w.writeframes(np.clip(np.round(q),-32768,32767).astype('<i2').tobytes()); w.close()
if __name__=='__main__':
    for c in sys.argv[1:] or CUES:
        CUE=c; fn,n,pk=CUES[c]
        takes=[]
        for k in range(n):
            x=fn(np.random.default_rng(zlib.crc32(f'{c}{k}'.encode())),k); x=x*10**((pk-tp(x))/20) if 'Loop' in c else master(x,pk); takes.append(x)
        low=min(map(loud,takes))
        for k,x in enumerate(takes):
            x=x*10**(min(0,low+.8-loud(x))/20); write(f'out/{c}/{c}_{k+1:02d}.wav',x); rep(f'{c}_{k+1}',x)
    if not sys.argv[1:]: json.dump({k:sorted(v) for k,v in used.items()},open('used.json','w'),indent=1)
