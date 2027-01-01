"""The two in the film: who casts and who is struck, frame by frame, on the pair kit's bodies (tools/mocap/pair).
python3 people.py <out folder> [seconds] [blast at, seconds]
Leaves their bones for every frame (hero.npz, foe.npz: D, X) for film.py, and points all over the skin of the one struck as the ice
finds it (skin.txt) for cone. The caster moves by the game's own CastMotion; the other one's stagger stands in for the game's clip."""
import os, sys, math
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE + '/../mocap/pair', HERE + '/../spellfx']
from pose import *
from cast import who
from casting import play
OUT, SECONDS, BLAST = sys.argv[1], float(sys.argv[2]) if len(sys.argv) > 2 else 6., float(sys.argv[3]) if len(sys.argv) > 3 else .625
FPS = 24; AT = (.0, float(os.environ.get('AWAY', '4.15'))); FAR = 1.15; HIT = float(os.environ.get('HIT', '.14')); TOOK = .47; BROKEN = float(os.environ.get('BREAK', '2.8'))
ease = lambda u: (lambda x: x * x * (3 - 2 * x))(max(0., min(1., u)))


def rot(ax, an):
    a = np.array(ax, float); a /= np.linalg.norm(a); K = np.array([[0, -a[2], a[1]], [a[2], 0, -a[0]], [-a[1], a[0], 0]])
    return np.eye(3) + math.sin(an) * K + (1 - math.cos(an)) * K @ K


def bend(b, D, X, a, m, e, to, pole):
    """A limb solved to `to`: a, m, e its joints; the middle one goes toward `pole`. Returns the end's place."""
    H = b['head']; u0, l0 = H[I[m]] - H[I[a]], H[I[e]] - H[I[m]]; l1, l2 = np.linalg.norm(u0), np.linalg.norm(l0)
    v = np.array(to, float) - X[I[a]]; q = min(np.linalg.norm(v), (l1 + l2) * .985); ax = v / np.linalg.norm(v); c = np.clip((l1 * l1 + q * q - l2 * l2) / (2 * l1 * q), -1, 1)
    p = np.array(pole, float); p -= ax * (p @ ax); p /= np.linalg.norm(p); el = ax * l1 * c + p * l1 * math.sqrt(1 - c * c); fw = ax * q - el; up = D[I[a]]
    D[I[a]] = between(up @ u0, el) @ up; D[I[m]] = between(D[I[a]] @ l0, fw) @ D[I[a]]; return X[I[a]] + ax * q


# Standing at ease, thrown back (one step behind, an arm before the face), and coming to again. y of a foot: from where the body stood.
EASY = dict(go=0., sink=.02, lean=0., twist=0., nod=0., side=0., fl=(.0, 0.), fr=(.04, 0.), hl=(.24, -.10, -.50), hr=(-.24, -.14, -.48))
THROWN = dict(go=FAR, sink=.13, lean=.34, twist=-.30, nod=-.38, side=.10, fl=(FAR - .34, 0.), fr=(FAR + .44, 0.), hl=(.10, -.40, .26), hr=(-.52, .22, .02))
UP = dict(go=FAR + .12, sink=.05, lean=-.16, twist=.12, nod=.16, side=0., fl=(FAR - .10, 0.), fr=(FAR + .44, 0.), hl=(.30, -.22, -.40), hr=(-.30, -.16, -.40))


def body_at(b, p):
    """Faces -y, driven along +y. Hands: from the shoulders, metres; + x is the body's left."""
    H = b['head']; D = [np.eye(3) for _ in BONES]; hip = H[I['pelvis']] * [0, 0, 1] + np.array([p['side'], p['go'], -p['sink']])
    for n, k in (('pelvis', .25), ('spine_01', .5), ('spine_02', .8), ('spine_03', 1.)): D[I[n]] = rot((0, 0, 1), p['twist'] * k) @ rot((1, 0, 0), -p['lean'] * k)
    D[I['neck_01']] = rot((0, 0, 1), p['twist'] * .4) @ rot((1, 0, 0), -p['lean'] * .6 - p['nod'] * .5); D[I['head']] = rot((0, 0, 1), p['twist'] * .2 + p['nod'] * -.5) @ rot((1, 0, 0), -p['lean'] * .3 - p['nod'])
    for sd in 'lr': D[I['clavicle_' + sd]] = D[I['spine_03']]
    X = fk(b, D, hip)
    for sd, o in (('l', 1), ('r', -1)):
        fy, fz = p['f' + sd]; foot = H[I['foot_' + sd]]; heel = max(0., fy - p['go'] - .15) * .9 + fz * 1.5; to = np.array([foot[0] * 1.15, foot[1] + fy, foot[2] + fz + math.sin(heel) * .13])
        bend(b, D, X, 'thigh_' + sd, 'calf_' + sd, 'foot_' + sd, to, (.15 * o, -1, .1)); D[I['foot_' + sd]] = rot((0, 0, 1), .12 * o) @ rot((1, 0, 0), heel); D[I['ball_' + sd]] = rot((0, 0, 1), .12 * o)
    for sd in 'lr':
        o = 1 if sd == 'l' else -1; T = X[I['upperarm_' + sd]]; h = p['h' + sd]; D[I['upperarm_' + sd]] = D[I['spine_03']]
        bend(b, D, X, 'upperarm_' + sd, 'lowerarm_' + sd, 'hand_' + sd, T + np.array(h), (.9 * o, .35, -.7)); g = D[I['lowerarm_' + sd]]; D[I['hand_' + sd]] = g; kn = g @ (H[I['index_01_' + sd]] - H[I['pinky_01_' + sd]]); kn /= np.linalg.norm(kn)
        for n in BONES:
            if n.endswith('_' + sd) and n[:-5] in ('index', 'middle', 'ring', 'pinky', 'thumb'): D[I[n]] = rot(kn, (.22 if n[:-5] != 'thumb' else .08) * int(n[-3]) * (-o)) @ g
    return np.array(D), fk(b, D, hip)


def mix(a, b, u): return {k: tuple(x + (y - x) * u for x, y in zip(a[k], b[k])) if isinstance(a[k], tuple) else a[k] + (b[k] - a[k]) * u for k in a}


def step(a, b, u, high): return (a + (b - a) * ease(u), high * math.sin(math.pi * max(0., min(1., u))))


def foe_at(t):
    """t: seconds from the blast."""
    if t < BROKEN:
        u = max(0., min(1., (t - HIT) / TOOK)); p = mix(EASY, THROWN, 1 - (1 - u) ** 2.6); p['go'] = FAR * (1 - (1 - u) ** 2)
        for k in ('hl', 'hr', 'twist', 'nod'): v = 1 - (1 - max(0., min(1., (t - HIT) / .30))) ** 2; p[k] = tuple(x + (y - x) * v for x, y in zip(EASY[k], THROWN[k])) if isinstance(EASY[k], tuple) else EASY[k] + (THROWN[k] - EASY[k]) * v
        # The right foot catches him, the left is dragged after.
        p['fr'] = step(EASY['fr'][0], THROWN['fr'][0], (t - HIT - .03) / .27, .13); p['fl'] = step(EASY['fl'][0], THROWN['fl'][0], (t - HIT - .16) / .29, .05)
        if t < HIT: b = math.sin(t * 2.1); p['sink'] += .004 * b; p['lean'] += .01 * b
        return p
    u = t - BROKEN; p = mix(THROWN, UP, ease((u - .04) / .55)); q = mix(UP, dict(EASY, go=FAR + .16, fl=(FAR + .10, 0.), fr=(FAR + .44, 0.)), ease((u - .7) / .9))
    if u > .7: p = q
    p['lean'] -= .20 * math.exp(-u / .16) * min(1, u / .04)  # the blow itself, from behind the ice
    if .35 < u < .7: p['fl'] = (p['fl'][0], .05 * math.sin(math.pi * (u - .35) / .35))
    return p


N = int(SECONDS * FPS) + 1
hero = who('woman'); K = play(hero, 'cold', 'stand', fps=48, seconds=min(SECONDS, 5.5) + .2); T0 = .6 + .6 - BLAST; DD, XX = [], []
from rule import Solid
for i in range(N):
    P = K[min(len(K) - 1, max(0, int(round((T0 + i / FPS) * 48))))][1]; D, X = Solid.back(P); D, X = place(np.asarray(D), np.asarray(X), (0, 0, 0), math.pi); DD.append(D); XX.append(X)
hs = np.array([(x[I['hand_l']] + x[I['hand_r']]) / 2 for x in XX]); k = int(round((BLAST + .1) * FPS)); off = np.array([-hs[k][0], .34 - hs[k][1], 0]); XX = [x + off for x in XX]
np.savez(OUT + '/hero.npz', D=np.array(DD), X=np.array(XX)); print('hands as it goes', hs[k] + off)
foe = who('man'); A = [body_at(foe, foe_at(i / FPS - BLAST)) for i in range(N)]
np.savez(OUT + '/foe.npz', D=np.array([a[0] for a in A]), X=np.array([a[1] for a in A]) + [AT[0], AT[1], 0])
D, X = body_at(foe, foe_at(BROKEN - .1)); X = X + [AT[0], AT[1], 0]
P = []; R = np.random.default_rng(3)
for p, v in zip(foe['parts'], skin(foe, D, X)):
    f = p['f']; t = np.concatenate([f[:, :3], f[:, [0, 2, 3]]]); a, b, c = v[t[:, 0]], v[t[:, 1]], v[t[:, 2]]
    ar = np.linalg.norm(np.cross(b - a, c - a), axis=1) / 2; n = R.poisson(ar / (.011 ** 2)); k = np.repeat(np.arange(len(t)), n); u, w = R.random(len(k)), R.random(len(k)); q = u + w > 1; u[q] = 1 - u[q]; w[q] = 1 - w[q]
    P.append(a[k] + (b[k] - a[k]) * u[:, None] + (c[k] - a[k]) * w[:, None])
P = np.concatenate(P); g = np.unique(np.round(P / .012).astype(int), axis=0, return_index=True)[1]; P = P[g]
np.savetxt(OUT + '/skin.txt', P, fmt='%.4f'); print('skin', len(P), P.min(0), P.max(0))
