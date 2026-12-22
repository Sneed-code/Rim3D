"""is it buckshot? count separate cracks in the first 80 ms, and how even they are"""
import sys, glob
from lib import *
def onsets(x):
    y=np.abs(band(x,2000)); h=24; m=len(y)//h; e=y[:m*h].reshape(m,h).max(1); i0=np.argmax(e>.1*e.max()); e=e[i0:i0+160]; pk=e.max(); c=[]
    for i in range(1,len(e)-1):
        if e[i]>.12*pk and e[i]>=e[i-1] and e[i]>e[i+1] and e[i]>1.5*e[max(0,i-4):i].min() and (not c or i-c[-1]>2): c.append(i)
    return len(c), (c[-1]*.5 if c else 0), 10*np.log10((e[4:80]**2).mean()/pk**2)
for n,g in [('first set low','out/Shot_Low'),('first set full','out/Shot_Full'),('NEW low','out2/Shot_Low'),('NEW full','out2/Shot_Full'),('Astra tech',sys.argv[1]+'Shot_TechShotgun'),('Astra pump',sys.argv[1]+'Shot_PumpShotgun')]:
    r=np.array([onsets(load(p)) for p in sorted(glob.glob(g+'/*.wav'))]); print(f'{n:15s} cracks {r[:,0].mean():4.1f}  last at {r[:,1].mean():4.0f} ms  level over next 40 ms {r[:,2].mean():5.1f} dB')
