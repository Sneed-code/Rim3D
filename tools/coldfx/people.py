"""The two in the film: who casts and who is struck, from the pair kit's bodies (tools/mocap/pair). python3 people.py <out folder>
Leaves for each their posed skin (npz, for film.py) and, for the one struck, points all over it (skin.txt, for cone)."""
import os, sys, math
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE + '/../mocap/pair')
from pose import *
from cast import who
OUT = sys.argv[1]
AT = (0.05, 4.2)


def rot(ax, an):
    a = np.array(ax, float); a /= np.linalg.norm(a); K = np.array([[0, -a[2], a[1]], [a[2], 0, -a[0]], [-a[1], a[0], 0]])
    return np.eye(3) + math.sin(an) * K + (1 - math.cos(an)) * K @ K


def casting(b, reach=(.17, .50, -.10)):
    """Faces +y, a stride, both palms thrust out at the height of the chest, weight forward."""
    H = b['head']; turn = np.diag([-1., -1., 1.]); D = [turn.copy() for _ in BONES]
    lean = -.16
    for sd, th, ca in (('l', .42, -.30), ('r', -.34, -.22)):
        D[I['thigh_' + sd]] = rot((1, 0, 0), th) @ D[I['thigh_' + sd]]; D[I['calf_' + sd]] = rot((1, 0, 0), th + ca) @ turn
        D[I['foot_' + sd]] = rot((1, 0, 0), 0 if sd == 'l' else -.35) @ turn; D[I['ball_' + sd]] = turn.copy()
    for n, an in (('pelvis', lean * .4), ('spine_01', lean * .6), ('spine_02', lean * .8), ('spine_03', lean), ('neck_01', lean * .4), ('head', lean * .1)):
        D[I[n]] = rot((1, 0, 0), an) @ turn
    X = fk(b, D, H[I['pelvis']])
    for sd in 'lr':
        o = 1 if sd == 'r' else -1
        D[I['clavicle_' + sd]] = rot((0, 0, 1), .18 * o) @ D[I['spine_03']]
    X = fk(b, D, H[I['pelvis']])
    for sd in 'lr':
        o = 1 if sd == 'r' else -1; g = lambda x: H[I[x + '_' + sd]]
        u0 = g('lowerarm') - g('upperarm'); l0 = g('hand') - g('lowerarm'); l1, l2 = np.linalg.norm(u0), np.linalg.norm(l0)
        hv = np.array([-reach[0] * o * .35, reach[1], reach[2]]); q = min(np.linalg.norm(hv), (l1 + l2) * .97); ax = hv / np.linalg.norm(hv); hv = ax * q
        ca = np.clip((l1 * l1 + q * q - l2 * l2) / (2 * l1 * q), -1, 1); pole = np.array([o * .75, -.1, -.7]); pole -= ax * (pole @ ax); pole /= np.linalg.norm(pole)
        el = ax * l1 * ca + pole * l1 * math.sqrt(1 - ca * ca); fw = hv - el
        D[I['upperarm_' + sd]] = between(D[I['spine_03']] @ u0, el) @ D[I['spine_03']]; D[I['lowerarm_' + sd]] = between(D[I['upperarm_' + sd]] @ l0, fw) @ D[I['upperarm_' + sd]]
        f0 = frame(g('middle_01') - g('hand'), g('index_01') - g('pinky_01'), 0); up = np.array([.22 * o, .28, 1.]); up /= np.linalg.norm(up); p = np.array([0, 1., -.1]); p -= up * (p @ up); p /= np.linalg.norm(p)
        side = np.cross(up, p) * (1 if sd == 'r' else -1)
        # thumbs inward, palms ahead
        hd = frame(up, side, 0) @ f0.T; D[I['hand_' + sd]] = hd
        for n in BONES:
            if n.endswith('_' + sd) and n[:-5] in ('index', 'middle', 'ring', 'pinky', 'thumb'):
                j = int(n[-3]); kn = hd @ (g('index_01') - g('pinky_01')); kn /= np.linalg.norm(kn); D[I[n]] = rot(kn, (.10 if n[:-5] != 'thumb' else 0) * j * (1 if sd == 'r' else -1)) @ hd
    X = fk(b, D, H[I['pelvis']]); return np.array(D), X


def down(b, D, X):
    v = np.concatenate([q[np.unique(p['f'])] for p, q in zip(b['parts'], skin(b, D, X))]); return X - np.array([0, 0, v[:, 2].min()])


hero = who('woman'); D, X = casting(hero); X = down(hero, D, X); hs = (X[I['hand_l']] + X[I['hand_r']]) / 2
np.savez(OUT + '/hero.npz', D=D, X=X, hands=hs); print('hands', hs)
foe = who('man'); r = Retarget(foe, Clip(os.environ.get('CLIP', 'CaneStroke'))); D, X = r.at(float(os.environ.get('AT', '30'))); D, X = place(D, X, (0, 0, 0), float(os.environ.get('YAW', '0')))
X = X - np.array([X[I['pelvis']][0] - AT[0], X[I['pelvis']][1] - AT[1], 0]); X = down(foe, D, X); np.savez(OUT + '/foe.npz', D=D, X=X)
P = []; R = np.random.default_rng(3)
for p, v in zip(foe['parts'], skin(foe, D, X)):
    f = p['f']; t = np.concatenate([f[:, :3], f[:, [0, 2, 3]]]); a, b, c = v[t[:, 0]], v[t[:, 1]], v[t[:, 2]]
    ar = np.linalg.norm(np.cross(b - a, c - a), axis=1) / 2; n = R.poisson(ar / (.011 ** 2)); k = np.repeat(np.arange(len(t)), n); u, w = R.random(len(k)), R.random(len(k)); q = u + w > 1; u[q] = 1 - u[q]; w[q] = 1 - w[q]
    P.append(a[k] + (b[k] - a[k]) * u[:, None] + (c[k] - a[k]) * w[:, None])
P = np.concatenate(P); g = np.unique(np.round(P / .012).astype(int), axis=0, return_index=True)[1]; P = P[g]
np.savetxt(OUT + '/skin.txt', P, fmt='%.4f'); print('skin', len(P), P.min(0), P.max(0))
