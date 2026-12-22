from lib import *
import glob,sys
# loudness per 100ms for charge, seams for loops, similarity of takes, tail curve of shots
def env(x,w=.1): 
    k=kfilt(x); h=int(w*R); m=len(k)//h; return 10*np.log10((k[:m*h].reshape(m,h)**2).mean(1)+1e-12)-.7
def cen(x,w=.1):
    h=int(w*R); o=[]
    for i in range(len(x)//h):
        X=np.abs(np.fft.rfft(x[i*h:(i+1)*h]*np.hanning(h)))**2; f=np.fft.rfftfreq(h,1/R); o.append((X*f).sum()/X.sum())
    return o
for c in ['Charge/Charge_01','Overcharge/Overcharge_01','Shot_Low/Shot_Low_01','Shot_Full/Shot_Full_01']:
    x=load(f'out/{c}.wav'); print(c,'loud',' '.join(f'{v:.0f}' for v in env(x))); print('   centroid',' '.join(f'{v:.0f}' for v in cen(x)))
c0,c1=load('out/Charge/Charge_01.wav')[int(1.1*R):int(1.2*R)],load('out/HoldLoop/HoldLoop_01.wav')
print('charge end L',env(c0),'hold',env(c1).mean(),'spread',np.ptp(env(c1)))
for c in ['HoldLoop','OverchargeLoop']:
    x=load(f'out/{c}/{c}_01.wav'); s=np.abs(np.diff(np.r_[x[-200:],x[:200]])); print(c,'seam step',s[199].round(4),'typical max step',np.abs(np.diff(x)).max().round(4),'level across seam',env(np.r_[x[-R//2:],x[:R//2]]).round(1))
for d in sorted(glob.glob('out/*')):
    X=[load(p) for p in sorted(glob.glob(d+'/*.wav'))]; best=0
    for i in range(len(X)):
        for j in range(i):
            n=min(len(X[i]),len(X[j])); N=1<<18; a=np.fft.irfft(np.fft.rfft(X[i][:n],N)*np.conj(np.fft.rfft(X[j][:n],N))); best=max(best,np.abs(a).max()/np.sqrt((X[i][:n]**2).sum()*(X[j][:n]**2).sum()))
    L=[loud(x) for x in X]; print(f"{d:22s} takes {len(X)} spread {np.ptp(L):.2f} LU maxcorr {best:.2f} DC {max(abs(x.mean()) for x in X):.5f} ends {max(max(abs(x[0]),abs(x[-1])) for x in X):.4f}")
