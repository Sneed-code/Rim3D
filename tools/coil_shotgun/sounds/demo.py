"""stereo listening demos: python3 demo.py (after build.py)"""
from build import *
rng=np.random.default_rng(5)
def rd(c,k=1): return load(f'out/{c}/{c}_{k:02d}.wav')
def mix(ev,d):
    y=np.zeros(int(d*R))
    for t,x,g in ev: add(y,x,t,g)
    # small outdoor space: two decorrelated early-reflection sets, direct sound stays centred
    o=[]
    for s in (1,2):
        q=np.random.default_rng(s); w=np.zeros(len(y)); lp=band(y,150,3800)
        for _ in range(14): t=q.uniform(.018,.33); k=int(t*R); w[k:]+=lp[:-k]*q.choice([-1,1])*.17*np.exp(-t/.13)
        o.append(y+w)
    o=np.stack(o,1); p=np.abs(o).max(); return o*(.89/p)
def seq():
    ev=[]; t=.2
    def put(c,k=1,g=1.,at=None): ev.append((t if at is None else at,rd(c,k),g))
    put('Prime',1,.6); t=1.3; put('Shot_Low',1); t=2.4; put('Shot_Low',2); t=3.6
    put('Charge',1,.62); t+=1.2; h=rd('HoldLoop'); ev.append((t,fade(np.r_[h,h][:int(1.5*R)],.05,.01),.62)); t+=1.49; put('Shot_Full',1); put('Vent',1,.7,t+.75); t+=3.
    put('Charge',2,.62); t+=1.2; put('Overcharge',1,.62); t+=1.6; ev.append((t,fade(rd('OverchargeLoop')[:int(1.*R)],.03,.01),.62)); t+=.99; put('Shot_Full',2); put('Vent',2,.7,t+.75); t+=3.
    put('Dry',1,.7); t+=.6; put('Dry',2,.7); t+=.9; put('CellOut',1,.75); t+=1.; put('CellIn',1,.75); t+=1.1; put('Prime',2,.7); t+=.9; put('Charge',3,.62); t+=1.2; put('Shot_Full',3); return ev,t+2.8
if __name__=='__main__':
    ev,d=seq(); write('demo/tech_shotgun_demo.wav',mix(ev,d)); print(d)
    A=AST+'Guns_Sounds_A/'
    def a(c,k): return load(A+f'{c}/{c}_{k:02d}.wav')
    ev=[]; t=.2
    for c,k,g,dt in [('TechShotgun_PrimeSwitch',1,.6,1.1),('Shot_TechShotgun',1,1,1.1),('Shot_TechShotgun',2,1,1.2),('TechShotgun_ChargeUp',1,.62,2.5),('Shot_TechShotgun',3,1,.75),('TechShotgun_Vent',1,.7,2.),('Dry_TechShotgun',1,.7,.8),('TechShotgun_CellOut',1,.75,.8),('TechShotgun_CellIn',1,.75,.9),('TechShotgun_PrimeSwitch',2,.7,.8),('TechShotgun_ChargeUp',2,.62,2.5),('Shot_TechShotgun',4,1,0)]:
        ev.append((t,a(c,k),g)); 
        if c.startswith('Shot'): ev.append((t,a('ShotTailOut_TechShotgun',1+k%3),.6)); ev.append((t,a('ShotMech_TechShotgun',1+k%3),.3))
        t+=dt
    write('demo/astra_tech_shotgun_demo.wav',mix(ev,t+2.8))
