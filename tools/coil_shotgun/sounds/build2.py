"""Second sound set (sneed 2026-12-22): electric charge, buckshot shots, pellets landing. The first set (build.py) stays as it is.
usage: SNDLIB=<ThirdParty/Sounds>/ python3 build2.py [cue ...]   run in the folder that holds out/"""
import build as b
from build import *
OUT = 'out2'
GUNS = [('Model 12/K_22', .83), ('Mossberg/N_26', .77), ('Nova/O_17', .68), ('CD/H_21', .45), ('Model 12/K_17', .89), ('Nova/O_21', .42), ('Mossberg/N_26', 7.93), ('Nova/O_17', 3.69), ('CD/H_16', .59), ('Mossberg/N_30', 1.68)]


def comb(x, ms, fb):
    "resonant tube: a few decaying repeats"
    y = x.copy(); k = int(ms*R/1000); g = fb; n = k
    while abs(g) > .02 and n < len(x): y[n:] += g*x[:-n]; g *= fb; n += k
    return y


def pulses(f, sharp):
    "0..1 arc gate opening once a cycle, like a Tesla coil singing"
    p = (ph(f)/T2) % 1; return np.exp(-p*sharp)


def arcbed(rng, d):
    "steady real arc noise: Tesla coil and high-voltage arc recordings"
    n = int(d*R); a = nz(band(fs('362975', .2+rng.uniform(0, 2), d+.1), 900))[:n]; c = nz(band(fs('210878', .3+rng.uniform(0, 1), d+.1), 500))[:n]; return a+.7*c


def voice(rng, whine, buzz, bright, d):
    "coil whine + arc buzz, everything per sample"
    t = tm(d); q = rng.uniform(0, 6, 6); p = ph(whine); arc = arcbed(rng, d)
    w = np.sin(p+q[0]+.25*np.sin(ph(buzz)))+.55*np.sin(1.5*p+q[1])+.35*np.sin(2*p+q[2])+.16*np.sin(3*p+q[3])
    pb = ph(buzz); sw = sum(np.sin(k*pb+q[4]*0)/k**(1.55-.55*bright) for k in range(1, 22)); sw = band(sw, 90, 5200)
    g = pulses(buzz/2, 7.); return w, sw, arc*g


def charge2(rng, k):
    d = 1.27; t = tm(d); u = np.clip(t/1.2, 0, 1); st = sum(1/(1+np.exp(-(t-x)/.007)) for x in BANKS)
    wh = 380*(2960/380/1.12**3)**(u**.85)*1.12**st; wh = np.minimum(wh, 2960*1.02)
    bz = 55*(4/1.06**3)**(u**1.1)*1.06**st; br = u**1.3
    w, sw, ar = voice(rng, wh, bz, br, d); am = .72+.28*np.cos(ph(9+22*u**2))
    y = .21*w*(.25+.75*u**.9)*am+.30*sw*(.20+.80*u**1.3)+.55*ar*(.10+.90*u**1.6)
    y += .32*np.sin(ph(41+41*u))*u**1.2          # weight under it
    e = comb(band(y, 700), 1.9, .45); y = y+.25*e
    for i, x in enumerate(BANKS):
        add(y, clunk(rng, .5, 1.15+.08*i), x, .30+.07*i); s = fs('160421', .31+.1*i, .08); add(y, band(nz(s), 1600)*np.exp(-tm(.08)/.02), x+.001, .42+.12*i)
    # the last bank locks: bright, unmistakable "ready"
    add(y, ping(rng, 1480, .10, .15), 1.12, .16); add(y, ping(rng, 2217, .08, .15), 1.135, .10)
    y = y*(.10+.90*u**.75); add(y, click(rng), 0, .25)
    return fade(drive(comp(y, .34, 2.2), 1.35), .003, .06)


def hold2(rng, k):
    L = 2.; d = L+.4; o = np.ones(int(d*R)); t = tm(d); w, sw, ar = voice(rng, 2960*o, 220*o, .55, d)
    y = (.15*w+.22*sw)*(.86+.14*np.cos(T2*8*t))+.26*ar+.26*np.sin(T2*82*t); return loopify(band(y, 40, 8000), L, same=True)


def cracks(rng, n, spread, full):
    "each pellet: a few milliseconds cut from a real report, its own gun, pitch, moment and level"
    y = np.zeros(int((spread+.06)*R)); at_ = np.sort(np.r_[0, spread*rng.random(n-1)**1.25])
    for i, a in enumerate(at_):
        g = GUNS[rng.integers(len(GUNS))]; s = shell(g, .035); s = band(pitch(s, rng.uniform(.9, 1.55)), rng.uniform(700, 1500)); s = nz(s)*np.exp(-np.arange(len(s))/R/rng.uniform(.0025, .0055))
        add(y, s, a, 1. if i == 0 else rng.uniform(.65, 1.)*(1-.25*a/spread))
    return y


def shot2(rng, k, full):
    d = 2.6 if full else 1.25; y = np.zeros(int(d*R)); t = tm(d); g = [GUNS[(k+j*3) % len(GUNS)] for j in range(3)]
    add(y, cracks(rng, 16 if full else 12, .080 if full else .058, full), 0, 1.0)
    # three real shotguns a few milliseconds apart: wide, ragged blast instead of one clean shell
    r = np.zeros(int(1.2*R))
    for j, a in enumerate((0, .006, .015)): add(r, band(shell(g[j], 1.1), 110, 3400), a+rng.uniform(0, .003), (1, .8, .65)[j])
    e = tm(1.2); r = r*(np.exp(-e/(.12 if full else .075))+.22*np.exp(-e/.4)); add(y, r, .0006, .95)
    # the load tearing the air as it spreads
    n = band(rng.standard_normal(int(.35*R)), 1300, 7500); e2 = tm(.35); add(y, nz(n)*(1-np.exp(-e2/.004))*np.exp(-e2/(.05 if full else .03)), .003, .30)
    # chest: fast drop, short
    j = rng.uniform(.93, 1.08); f = j*(50+120*np.exp(-t/(.03 if full else .018))); add(y, drive(np.sin(ph(f)), 1.6)*(1-np.exp(-t/.0008))*np.exp(-t/(.15 if full else .055)), 0, .62 if full else .42)
    # electricity: coil snap, recorded plasma and arc burst, all tied to the blast
    s = comb(band(nz(fs('160421', .3+.17*k, .12)), 1200), 1.3, .5)*np.exp(-tm(.12)/.022); add(y, nz(s), 0, .50 if full else .34)
    pl = nz(onset(band(fs('450768', 0, .9), 260, 7000), .2)); pl = pitch(pl, .78 if full else 1.05); add(y, pl*np.exp(-np.arange(len(pl))/R/(.16 if full else .05)), .001, .40 if full else .20)
    add(y, zap(rng, 5200, 180, .022 if full else .010, .3, 2.2), .0005, .22 if full else .15)
    if full:
        # the coils let go: whine and buzz fall away together
        w, sw, ar = voice(rng, 180+2780*np.exp(-t/.20), 38+182*np.exp(-t/.22), .8, d); z = (1-np.exp(-t/.012))
        add(y, (.10*w*np.exp(-t/.24)+.20*sw*np.exp(-t/.20)+.55*ar*np.exp(-t/.26))*z, .01, .85)
        add(y, arcs(rng, 1.5, lambda v: 60*(1-v)**2+2, 1500, lambda v: (1-v)**1.4), .10, .20)
        b2 = nz(onset(fs('621003', 0, 1.9), .15)); add(y, band(b2, 70, 2400)*np.exp(-np.arange(len(b2))/R/.45), .006, .50)
    for j2, (p, a) in enumerate(((RF[k % 6], 0.), (RF[(k+3) % 6], .013))):
        L = 2.3 if full else 1.1; q = band(shell(p, L), 80, 3000); add(y, q*np.clip(tm(L)/.10, 0, 1), a, (1.2, .8)[j2]*(1. if full else .6))
    y = .86*y+.14*comb(band(y, 350, 5000), 3.7, .5)       # coil barrel ringing round the blast
    y = comp(nz(y), .15 if full else .24, 3.6 if full else 2.8, .10 if full else .06); return fade(drive(nz(y), 2.2 if full else 1.8), .00004, .3)


HIT = dict(Metal=(['impactMetal_light', 'impactPlate_light', 'impactMetal_medium', 'impactTin_medium'], ['423106', '423107'], (1.0, 1.7), 250), Stone=(['impactMining', 'impactGeneric_light', 'impactPlate_light'], ['381617', '319223', '319228'], (.9, 1.5), 200), Dirt=(['footstep_grass', 'footstep_snow', 'impactSoft_medium'], ['150837', '150838', '150839'], (.9, 1.5), 90))


def hits(rng, k, kind):
    "the pattern landing: 12 separate small strikes scattered in time, then what they throw up"
    y = np.zeros(int(1.0*R)); ks, fr, (p0, p1), lo = HIT[kind]
    for i, a in enumerate(np.sort(np.r_[0, .012+.17*rng.random(11)**1.3])):
        s = onset(ki2(ks[rng.integers(len(ks))], rng.integers(5)), .15) if rng.random() < .55 else onset(fs(fr[rng.integers(len(fr))]), .15)
        s = band(pitch(s[:int(.4*R)], rng.uniform(p0, p1)), lo); s = nz(s)*np.exp(-np.arange(len(s))/R/rng.uniform(.018, .06)); add(y, s, a, rng.uniform(.35, 1.)*(1-.3*a/.18))
        c = band(rng.standard_normal(int(.012*R)), 2500); add(y, nz(c)*np.exp(-tm(.012)/.0015), a, rng.uniform(.15, .45))
    for i in range(16):
        s = nz(pitch(band(ki2(ks[0], rng.integers(5)), 1500)[:int(.12*R)], rng.uniform(1.5, 2.4))); add(y, s, .15+.55*rng.random()**1.5, .03+.05*rng.random())
    if kind == 'Metal' and k % 3 == 1: add(y, band(fs('30932', 0, .7), 600), .06, .35)
    return fade(drive(nz(y), 1.6), .0001, .15)


def ki2(n, i): return src(f'kenney-impact/Audio/{n}_00{i}.ogg')


CUES2 = {'Charge': (charge2, 3, -1), 'HoldLoop': (hold2, 1, -9), 'Shot_Low': (lambda r, k: shot2(r, k, 0), 5, -1), 'Shot_Full': (lambda r, k: shot2(r, k, 1), 5, -1)}
for _m in HIT: CUES2['PelletHits_'+_m] = ((lambda m: lambda r, k: hits(r, k, m))(_m), 3, -3)


def write_all(only):
    for c in only or CUES2:
        b.CUE = c; fn, n, pk = CUES2[c]; T = []
        for k in range(n):
            x = fn(np.random.default_rng(zlib.crc32(f'v2{c}{k}'.encode())), k); T.append(x*10**((pk-tp(x))/20) if 'Loop' in c else master(x, pk))
        low = min(map(loud, T))
        for k, x in enumerate(T): x = x*10**(min(0, low+.8-loud(x))/20); write(f'{OUT}/{c}/{c}_{k+1:02d}.wav', x); rep(f'{c}_{k+1}', x)


if __name__ == '__main__':
    write_all(sys.argv[1:]); json.dump({k: sorted(v) for k, v in used.items()}, open('used2.json', 'w'), indent=1) if not sys.argv[1:] else None
