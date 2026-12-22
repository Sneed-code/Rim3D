"""Clips for the coil shotgun as plain numbers: millimetres and degrees away from rest, 30 fps.
channel -> [(frame, (x, y, z), pitch about Y)]; glow channels hold brightness 0..1."""
from math import sin, pi
RUN = {'Coil1': 16, 'Coil2': 62, 'Coil3': 108}   # forward stroke at full charge
LOCK = {'Coil3': 11, 'Coil2': 22, 'Coil1': 34}   # frame each coil locks: same beats as the charge sound (0.36, 0.74, 1.12 s)
JAW = {'JawTop': 9, 'JawBottom': -7}
IDLE = {'Glow1': .10, 'Glow2': .05, 'Glow3': .05, 'GlowCell': .45}
FULL = {'Glow1': 1., 'Glow2': 1., 'Glow3': 1., 'GlowCell': .8}
TRIG = 15.


def z(v): return (0, 0, v)
def x(v): return (v, 0, 0)


def held(n, shake, rad=0., glow=1.):
    "loop at full charge: rings tremble, jaws breathe, light pulses; first and last frame match"
    c = {b: [(f, (r+shake*sin(2*pi*f*k/n+i), 0, 0), 0) for f in range(n+1)] for i, (b, r) in enumerate(RUN.items()) for k in (5+2*i,)}
    c |= {b: [(f, z(s*(1+.5*shake*sin(2*pi*f/n)*.2)), 0) for f in range(0, n+1, 3)] for b, s in JAW.items()}
    c['Radiator'] = [(f, z(rad*(1-.12*sin(2*pi*f*2/n))), 0) for f in range(0, n+1, 2)]
    c['Trigger'] = [(0, x(0), TRIG), (n, x(0), TRIG)]
    for g, v in FULL.items(): c[g] = [(f, glow*v*(1+.16*sin(2*pi*f*(3 if rad else 1)/n))) for f in range(n+1)]
    return c


def charge():
    c = {b: [(LOCK[b]-8, x(0), 0), (LOCK[b]-1, x(r*1.05), 0), (LOCK[b]+1, x(r*.985), 0), *([(LOCK[b]+3, x(r), 0)] if LOCK[b] < 33 else []), (36, x(r), 0)] for b, r in RUN.items()}
    c |= {b: [(0, z(0), 0), (11, z(s*.3), 0), (22, z(s*.62), 0), (34, z(s*1.08), 0), (36, z(s), 0)] for b, s in JAW.items()}
    c['Trigger'] = [(0, x(0), 0), (2, x(0), TRIG), (36, x(0), TRIG)]
    for i, l in enumerate((11, 22, 34)): g = f'Glow{i+1}'; c[g] = [(0, IDLE[g]), (l-3, IDLE[g]+.12), (l, 1.5), (min(36, l+3), 1.) if l < 34 else (36, 1.)]
    c['GlowCell'] = [(0, .45), (36, .8)]
    return c


def shot(full):
    k = 1. if full else .45; n = 34 if full else 22
    c = {b: [(0, x(r if full else 0), 0), (2, x(-7*k), 0), (5, x(3*k), 0), (8, x(0), 0), (n, x(0), 0)] for b, r in RUN.items()}
    c |= {b: [(0, z(s if full else 0), 0), (1, z(s*1.9*k), 0), (5, z(-s*.12), 0), (9, z(0), 0), (n, z(0), 0)] for b, s in JAW.items()}
    c['Bolt'] = [(0, x(0), 0), (3, x(-88*k), 0), (6, x(-88*k), 0), (12 if full else 9, x(0), 0), (n, x(0), 0)]
    c['Cell'] = [(0, z(0), 0), (2, z(-1.6*k), 0), (6, z(0), 0), (n, z(0), 0)]
    c['Radiator'] = [(0, z(0), 0), (3, z(0), 0), (6, z(11*k), 0), (8, z(10*k), 0), (n-8, z(10*k), 0), (n, z(0), 0)]
    c['Trigger'] = [(0, x(0), TRIG), (3, x(0), TRIG), (8, x(0), 0), (n, x(0), 0)]
    for g in FULL: c[g] = [(0, FULL[g] if full else IDLE[g]), (1, 2.4*k), (4, .35*k), (12, IDLE[g]*.5), (n, IDLE[g])]
    return c


# the cell sits 9 degrees off vertical: it leaves along its own axis, then tips away
def d(s, side=0, fwd=0): return (s*.156+fwd, side, -s*.988)
CELL_OUT = [(0, d(0), 0), (4, d(0), 0), (6, d(7), 0), (8, d(9), 0), (13, d(120), -3), (18, d(290, -20, -40), -14)]
CELL_IN = [(0, d(260, -20, 30), -10), (7, d(75), -3), (10, d(52), 0), (13, d(8), 0), (14, d(-1.5), 0), (16, d(0), 0)]
PRIME = [(0, x(0), 0), (3, x(0), 0), (9, x(-96), 0), (11, x(-96), 0), (14, x(3), 0), (16, x(0), 0), (20, x(0), 0)]
LATCH = [(0, x(0), 0), (3, x(0), -11), (8, x(0), -11), (11, x(0), 0)]


def shift(k, f): return [(a[0]+f, *a[1:]) for a in k]


def clips():
    c = {'Charge': charge(), 'ChargeHold': held(30, .5), 'Overcharge': held(30, 1.8, 7., 1.45), 'Fire': shot(0), 'FireFull': shot(1),
         'CellOut': {'Cell': CELL_OUT, 'MagRelease': LATCH, 'GlowCell': [(0, .45), (6, .45), (8, .06), (18, .03)]},
         'CellIn': {'Cell': CELL_IN, 'GlowCell': [(0, .9), (13, .9), (14, 1.6), (18, .45)]},
         'Prime': {'Bolt': PRIME, 'ChargingHandle': PRIME, 'Glow1': [(0, .1), (14, .1), (15, .9), (20, .1)], 'Glow2': [(0, .05), (15, .05), (16, .9), (20, .05)], 'Glow3': [(0, .05), (16, .05), (17, .9), (20, .05)]},
         'Dry': {'Trigger': [(0, x(0), 0), (3, x(0), TRIG), (7, x(0), TRIG), (12, x(0), 0)], 'Coil3': [(0, x(0), 0), (3, x(0), 0), (5, x(5), 0), (8, x(0), 0), (12, x(0), 0)], 'Glow1': [(0, .1), (3, .3), (5, .02), (6, .2), (8, .02), (12, .1)]}}
    r = {}
    for name, at in (('CellOut', 0), ('CellIn', 30), ('Prime', 52)):
        for b, k in c[name].items(): r.setdefault(b, []).extend(shift(k, at))
    c['Reload'] = r; return c


def ease(k, f):
    "value of one channel at a frame, smooth between keys"
    if f <= k[0][0]: return k[0][1:]
    for a, b in zip(k, k[1:]):
        if f <= b[0]:
            t = (f-a[0])/(b[0]-a[0]) if b[0] > a[0] else 1.; t = t*t*(3-2*t)
            if len(a) == 2: return (a[1]+(b[1]-a[1])*t,)
            return tuple(p+(q-p)*t for p, q in zip(a[1], b[1])), a[2]+(b[2]-a[2])*t
    return k[-1][1:]


def length(c): return max(k[-1][0] for k in c.values())
