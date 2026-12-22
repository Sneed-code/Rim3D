import numpy as np, subprocess, os, wave
R=48000
B=os.environ.get('SNDLIB',os.path.expanduser('~/mnt/Rim3D/game/Content/ThirdParty/Sounds/'))
AST=os.path.expanduser('~/mnt/Rim3D_Codex/_backlog/')
def load(p,ch=1,r=R):
    b=subprocess.run(['ffmpeg','-v','error','-i',p,'-ac',str(ch),'-ar',str(r),'-f','f32le','-'],capture_output=True).stdout
    x=np.frombuffer(b,np.float32).astype(float); return x if ch==1 else x.reshape(-1,ch)
def poly(s,n):
    p=np.ones_like(s)
    for k in range(n//2): p=p*(s*s+2*np.sin(np.pi*(2*k+1)/(2*n))*s+1)
    if n%2: p=p*(s+1)
    return p
def band(x,lo=0,hi=0,n=2):
    m=len(x); N=1<<int(np.ceil(np.log2(m+R//4))); f=np.fft.rfftfreq(N,1/R)+1e-9
    H=np.ones(len(f),complex); s=1j*f
    if lo: H*= (s/lo)**n/poly(s/lo,n)
    if hi: H*= 1/poly(s/hi,n)
    return np.fft.irfft(np.fft.rfft(x,N)*H,N)[:m]
def db(x): return 20*np.log10(max(x,1e-9))
def kfilt(x):
    N=1<<int(np.ceil(np.log2(len(x)+4800))); f=np.fft.rfftfreq(N,1/R); z=np.exp(-2j*np.pi*f/R)
    H1=(1.53512485958697-2.69169618940638*z+1.19839281085285*z*z)/(1-1.69065929318241*z+0.73248077421585*z*z)
    H2=(1-2*z+z*z)/(1-1.99004745483398*z+0.99007225036621*z*z)
    return np.fft.irfft(np.fft.rfft(x,N)*H1*H2,N)[:len(x)]
def loud(x,win=.4):
    "max K-weighted loudness of a win s window, LUFS (mono)"
    k=kfilt(x); w=int(win*R); k=np.pad(k,(0,max(0,w-len(k)))); c=np.cumsum(np.r_[0,k*k]); return -0.691+10*np.log10(((c[w:]-c[:-w])/w).max()+1e-12)
def tp(x):
    N=len(x); X=np.fft.rfft(x); return db(np.abs(np.fft.irfft(X,4*N)*4).max())
BANDS=[(20,60),(60,150),(150,500),(500,2000),(2000,6000),(6000,20000)]
def bal(x):
    X=np.abs(np.fft.rfft(x))**2; f=np.fft.rfftfreq(len(x),1/R); T=X.sum()+1e-20
    return ' '.join(f'{10*np.log10(X[(f>=a)&(f<b)].sum()/T+1e-9):4.0f}' for a,b in BANDS)
def rise(x):
    e=np.abs(x); i=e.argmax(); p=e[i]; s=max(0,i-R//5); y=e[s:i+1]; a=np.argmax(y>=.1*p); b=np.argmax(y>=.7*p); return (b-a)/R*1000
def t60(x):
    "time from peak until 50 ms rms stays 40 dB below loudest 50 ms"
    h=R//100; m=len(x)//h; e=np.sqrt((x[:m*h].reshape(m,h)**2).mean(1)); e=np.convolve(e,np.ones(5)/5,'same'); i=e.argmax(); w=np.where(e>e[i]*.01)[0]; return (w[-1]-i)*.01
def rep(n,x): print(f'{n:34s} {len(x)/R:5.2f}s pk{tp(x):5.1f} L{loud(x):6.1f} rise{rise(x):6.2f} t40{t60(x):5.2f} | {bal(x)} | crest {db(np.abs(x).max()/np.sqrt((x*x).mean())):.0f}')
