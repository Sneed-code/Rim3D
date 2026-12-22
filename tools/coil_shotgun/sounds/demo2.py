"""demo of the second set: python3 demo2.py <Astra Guns_Sounds_A/>"""
from demo import *
A = sys.argv[1]
def r2(c, k=1): return load(f'out2/{c}/{c}_{k:02d}.wav')
def ast(c, k=1): return load(f'{A}TechShotgun_{c}/TechShotgun_{c}_{k:02d}.wav')
ev = []; t = .2
def put(x, g=1., dt=0): 
    global t
    ev.append((t, x, g)); t += dt
def hit(m, k, a=.09): ev.append((t+a, r2('PelletHits_'+m, k), .34))
put(ast('PrimeSwitch'), .55, 1.0)
hit('Metal', 1); put(r2('Shot_Low', 1), .8, 1.3); hit('Stone', 1); put(r2('Shot_Low', 2), .8, 1.6)
put(r2('Charge', 1), .62, 1.2); h = r2('HoldLoop'); put(fade(h[:int(1.2*R)], .04, .01), .62, 1.19); hit('Metal', 2, .1); put(r2('Shot_Full', 1), 1, .8); put(ast('Vent', 1), .6, 2.2)
put(r2('Charge', 2), .62, 1.19); hit('Dirt', 1, .1); put(r2('Shot_Full', 2), 1, 2.8)
# held too long: the first set's overcharge, which sneed liked
put(r2('Charge', 3), .62, 1.2); put(rd('Overcharge', 1), .62, 1.59); hit('Stone', 2, .1); put(r2('Shot_Full', 3), 1, .8); put(ast('Vent', 2), .6, 2.4)
put(ast('CellOut', 1), .8, .8); put(ast('CellIn', 1), .8, .9); put(ast('PrimeSwitch', 2), .7, .8); put(r2('Charge', 1), .62, 1.19); hit('Metal', 3, .1); put(r2('Shot_Full', 4), 1, 0)
write('demo2/buckshot_tech_demo.wav', mix(ev, t+2.8)); print(round(t+2.8, 1), 's')
