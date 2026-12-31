"""A gun as the player sees it, moving: held, walked with, aimed, fired in bursts, fired from the hip, reloaded.
python3 film.py Gun_AssaultRifle out.mp4 [--size 640 360] [--fps 24] [--jobs 2] [--rate shots a second] [--plan tactical]"""
import argparse, os, subprocess, sys, math
import numpy as np
def story(gun,body,fps,rate,plan):
    """(what to draw, field of view, label) for every frame."""
    import fp
    v=fp.View(gun,body); v.settle(60); dt=1/60; aim=0.; due=0.; out=[]; bow=gun in fp.BOWS
    single=rate<=2; acts=[('held',.9,{}),('walking',1.5,dict(speed=3)),('aimed',.7,dict(want=1)),('fired, aimed',1.5 if not single else 1.9,dict(want=1,fire=1)),('aimed',.35,dict(want=1)),('fired from the hip',1.3 if not single else 1.6,dict(fire=1)),('held',.4,{})]
    if bow: acts=[('held',.7,{}),('drawn',1.5,dict(want=1,pull=1)),('loosed',.3,dict(want=1,fire=1)),(plan,0,dict(plan=plan)),('walking',1.2,dict(speed=3))]
    elif fp.RELOADS.get(gun,{}).get(plan): acts.append((plan+' reload',0,dict(plan=plan)))
    acts.append(('held',.5,{})); t=nx=0.; pull=0.
    for name,sec,a in acts:
        n=int(sec*60) if sec else 0
        if a.get('plan') and fp.RELOADS.get(gun,{}).get(plan): n=int(v.load(plan)*60)
        due=0.
        for _ in range(n):
            aim=min(aim+dt*5,1) if a.get('want') else max(aim-dt*5,0); shots=0
            pull=min(1,pull+dt/1.0) if a.get('pull') else 0.
            if a.get('fire'):
                if due<=0: shots=1; due+=1/rate if not bow else 9
                due-=dt
            d=v.step(dt,aim=aim*aim*(3-2*aim),speed=a.get('speed',0),shots=shots,pull=pull*pull*(3-2*pull)); t+=dt
            if t>=nx: nx+=1/fps; out.append((d,85+(52-85)*fp.zoom(gun)*aim*aim*(3-2*aim),name))
    return out
def part(a,k):
    import fp, look
    from cast import who
    import rend
    fp.defs(); body=who('man'); S=story(a.gun,body,a.fps,a.rate,a.plan); st=look.Stage(*a.size,a.spp); g=look.Gun(a.gun); fig=rend.Fig(body); st.sc.render.threads_mode='FIXED'; st.sc.render.threads=2
    for i,(d,f,_) in enumerate(S):
        if i%a.jobs==k and (not a.only or d.r and d.r['st'].get('hand')==a.only): st.fov(f); look.show(st,g,fig,body,d,f'{a.tmp}/{i:04d}.jpg')
if __name__=='__main__':
    p=argparse.ArgumentParser(); p.add_argument('gun'); p.add_argument('out'); p.add_argument('--size',nargs=2,type=int,default=[640,360]); p.add_argument('--fps',type=int,default=24); p.add_argument('--jobs',type=int,default=2); p.add_argument('--rate',type=float,default=9); p.add_argument('--plan',default='tactical'); p.add_argument('--spp',type=int,default=8); p.add_argument('--tmp',default=''); p.add_argument('--only',default='',help='draw again only the frames with the off hand there'); p.add_argument('--part',type=int,default=-1)
    a=p.parse_args(); a.tmp=a.tmp or f'/tmp/film_{a.gun}'
    if a.part>=0: part(a,a.part); sys.exit()
    os.makedirs(a.tmp,exist_ok=True); [os.remove(f'{a.tmp}/{f}') for f in os.listdir(a.tmp) if not a.only]
    q=[subprocess.Popen([sys.executable,__file__,*sys.argv[1:],'--tmp',a.tmp,'--part',str(k)],stdout=subprocess.DEVNULL) for k in range(a.jobs)]
    if any(x.wait() for x in q): raise SystemExit('a part failed')
    subprocess.run(['ffmpeg','-y','-loglevel','error','-framerate',str(a.fps),'-i',f'{a.tmp}/%04d.jpg','-c:v','libx264','-pix_fmt','yuv420p','-crf','18',a.out],check=True); print(a.out)
