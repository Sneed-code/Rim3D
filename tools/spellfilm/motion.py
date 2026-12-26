"""Rough films of knell, frostbolt, starless maw and blink on plain ground: who moves how, frame by frame.
  python3 motion.py <spell> <out folder>
The caster moves by the game's own CastMotion over a real take; whoever a knell throws is a limp body in MuJoCo (pip install mujoco) that gets
the push the game gives (kg x speed of the pulse), so the light fly farther. Leaves <spell>.npz (bones) and <spell>.json (the rest) for film.py and comp.py."""
import json, math, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE + '/../mocap/pair', HERE + '/../spellfx']
from pose import I, fk, place, skin
from body import BONES
import casting as C
from cast import who
from rule import Solid
SPELL, OUT = sys.argv[1], sys.argv[2]; FPS = 24; BEGIN = .5  # seconds into the film the cast begins
N = {'knell': 66, 'frostbolt': 84, 'maw': 144, 'blink': 60}[SPELL]
ease = C.ease


def hero(name, way, quick=1.):
    at0 = C.Take.at
    if quick != 1: C.Take.at = lambda s, t: at0(s, t * quick)
    K = C.play(who('woman'), name, way, fps=96, seconds=.6 - BEGIN + N / FPS + .1); C.Take.at = at0; A, X = [], []
    for i in range(N):
        D, x = Solid.back(K[int(round((.6 - BEGIN + i / FPS) * 96))][1]); D, x = place(np.asarray(D), np.asarray(x), (0, 0, 0), math.pi); A.append(D); X.append(x)
    return np.array(A), np.array(X)


def palm(D, X, side): return X[I['hand_' + side]] * .35 + X[I['middle_01_' + side]] * .65 + (X[I['middle_01_' + side]] - X[I['hand_' + side]]) * .5


def idle(k, at, t0=0.):
    T = C.Take(who(k), 'stand'); A = [T.at(t0 + i / FPS) for i in range(N)]
    return np.array([a[0] for a in A]), np.array([a[1] for a in A]) + np.array([at[0], at[1], 0])


SHARE = dict(pelvis=.16, spine=.30, head=.08, uarm=.03, larm=.023, thigh=.10, calf=.055)


def group(b):
    b = b.lower(); s = b[-2:]
    if b in ('pelvis', 'root'): return 'pelvis'
    if b.startswith(('spine', 'clavicle')): return 'spine'
    if b.startswith(('neck', 'head')): return 'head'
    if b.startswith('upperarm'): return 'uarm' + s
    if b.startswith('thigh'): return 'thigh' + s
    if b.startswith(('calf', 'foot', 'ball')): return 'calf' + s
    return 'larm' + s


def thrown(k, D, X, kg, kgms, pushes):
    """Limp from the first push on; `pushes`: (frame, way) each, on the chest."""
    hit = pushes[0][0]; pushes = [(f, np.array(w, float) / np.linalg.norm(w)) for f, w in pushes]
    import mujoco
    D0, X0 = D[hit], X[hit]; J = lambda n: X0[I[n]]; side = J('thigh_l') - J('thigh_r'); side /= np.linalg.norm(side); v = lambda a: ' '.join(f'{q:.5f}' for q in a)
    def body(n, at, parent, ends, r, joint, kids=''):
        m = SHARE[n.split('_')[0]] * kg / len(ends)
        return f'<body name="{n}" pos="{v(at - parent)}">{joint}' + ''.join(f'<geom type="capsule" fromto="{v(a - at)} {v(b - at)}" size="{r}" mass="{m}"/>' for a, b in ends) + kids + '</body>'
    ball = lambda deg, st, da: f'<joint type="ball" range="0 {deg}" limited="true" stiffness="{st}" damping="{da}"/>'
    hinge = lambda lo, hi: f'<joint type="hinge" axis="{v(side)}" range="{lo} {hi}" limited="true" stiffness="3" damping="2.5"/>'
    P, big = J('pelvis'), (kg / 65) ** .5; parts = ''; up = ''; low = ''
    for s in 'lr':
        fo = J('ball_' + s); low += body('thigh_' + s, J('thigh_' + s), P, [(J('thigh_' + s), J('calf_' + s))], .068 * big, ball(65, 8, 6), body('calf_' + s, J('calf_' + s), J('thigh_' + s), [(J('calf_' + s), J('foot_' + s)), (J('foot_' + s), fo)], .045, hinge(0, 125)))
        up += body('uarm_' + s, J('upperarm_' + s), J('spine_01'), [(J('upperarm_' + s), J('lowerarm_' + s))], .042 * big, ball(95, 3, 1.6), body('larm_' + s, J('lowerarm_' + s), J('upperarm_' + s), [(J('lowerarm_' + s), J('hand_' + s)), (J('hand_' + s), J('middle_03_' + s))], .032, hinge(-125, 5)))
    top = J('head') + (J('head') - J('neck_01')) * .9; chest = (J('upperarm_l') + J('upperarm_r')) / 2 - [0, 0, .06]
    up += body('head', J('neck_01'), J('spine_01'), [(J('head') + [0, 0, .06], top + [0, 0, .02])], .088, ball(38, 14, 2.2))
    across = lambda w: (chest - side * w, chest + side * w)
    spine = body('spine', J('spine_01'), P, [(J('spine_01') + [0, 0, .04], chest - [0, 0, .05]), across(.10 * big)], .105 * big, ball(32, 30, 9), up)
    xml = f'''<mujoco><compiler angle="degree"/><option timestep="0.002" gravity="0 0 -9.81" integrator="implicitfast"/><default><geom friction="0.9 0.02 0.002" condim="4" solref="0.008 1"/></default><worldbody><geom type="plane" size="40 40 1"/>
    <body name="pelvis" pos="{v(P)}"><freejoint/><geom type="capsule" fromto="{v(-side * .06 * big)} {v(side * .06 * big)}" size="{.10 * big}" mass="{SHARE['pelvis'] * kg}"/>{spine}{low}</body></worldbody></mujoco>'''
    m = mujoco.MjModel.from_xml_string(xml); d = mujoco.MjData(m); ids = {n: mujoco.mj_name2id(m, mujoco.mjtObj.mjOBJ_BODY, n) for n in ('pelvis', 'spine', 'head', 'uarm_l', 'uarm_r', 'larm_l', 'larm_r', 'thigh_l', 'thigh_r', 'calf_l', 'calf_r')}
    G = [group(b) for b in BONES]; b = who(k); D, X = D.copy(), X.copy(); each = round(1 / FPS / .002)
    for f in range(hit, N):
        if f > hit:
            for s in range(each):
                d.xfrc_applied[:] = 0
                for h, push in pushes:
                    if not 0 <= (f - h - 1) / FPS + s * .002 < .04: continue
                    F = push * kgms / .04;  # most of it on the chest, the rest goes through the hips
                    d.xfrc_applied[ids['spine'], :3] = F * .62; d.xfrc_applied[ids['pelvis'], :3] = F * .38
                mujoco.mj_step(m, d)
        else: mujoco.mj_forward(m, d)
        R = {n: d.xmat[i].reshape(3, 3).copy() for n, i in ids.items()}; D[f] = [R[G[i]] @ D0[i] for i in range(len(BONES))]; X[f] = fk(b, D[f], d.xpos[ids['pelvis']].copy())
        low_ = X[f][:, 2].min() - .02
        if low_ < 0: X[f][:, 2] -= low_
    print(k, kg, 'kg flies', round(float(np.linalg.norm(X[-1][I['pelvis']][:2] - X0[I['pelvis']][:2])), 2), 'm'); return D, X


def crate(at, size, kg, kgms, way, hit, high):
    import mujoco
    s = np.array(size) / 2; m = mujoco.MjModel.from_xml_string(f'<mujoco><option timestep="0.002"/><default><geom friction="0.6 0.02 0.002" condim="4"/></default><worldbody><geom type="plane" size="40 40 1"/><body pos="{at[0]} {at[1]} {s[2]}"><freejoint/><geom type="box" size="{s[0]} {s[1]} {s[2]}" mass="{kg}"/></body></worldbody></mujoco>'); d = mujoco.MjData(m); o = []; w = np.array(way, float); w /= np.linalg.norm(w)
    for f in range(N):
        if f > hit:
            for q in range(round(1 / FPS / .002)):
                d.xfrc_applied[1] = 0
                if (f - hit - 1) / FPS + q * .002 < .04: F = w * kgms / .04; d.xfrc_applied[1, :3] = F; d.xfrc_applied[1, 3:] = np.cross([0, 0, high], F)
                mujoco.mj_step(m, d)
        else: mujoco.mj_forward(m, d)
        o.append([float(x) for x in (*d.xpos[1], *d.xquat[1])])
    return o


people, info = {}, dict(frames=N, fps=FPS, streaks=[[] for _ in range(N)], glints=[[] for _ in range(N)], rings=[[] for _ in range(N)], things=[], shard=None, cam=[], stairs=0)
def cams(at, to, lens): info['cam'] = [[at, to, lens]] * N
def streak(a, b, leaves, pace, room, kind, seed, lasts, i, long_=None, head=None, tail=None):
    """As ArcaneFxSubsystem draws it: the way it has come, then what hangs in the air."""
    t = i / FPS - leaves; L = float(np.linalg.norm(np.subtract(b, a)))
    if t <= 0 and head is None: return
    h = min(L, t * pace) if head is None else head; ta = max(0, t - L / pace) if tail is None else tail
    if ta > lasts or h <= 0: return
    u = np.clip((ta - .6 * lasts) / (.4 * lasts), 0, 1); e = np.add(a, (np.subtract(b, a)) * h / L) if ta == 0 else b
    info['streaks'][i].append([*map(float, a), *map(float, e), min(h, float(np.linalg.norm(np.subtract(e, a)))), float(ta), pace, room, kind, seed, float(1 - u * u * (3 - 2 * u))])


if SPELL == 'knell':
    # All three for one: each finds him where the last has thrown him, and shoves him on; as far as in the game (9 m in the smoke's sim half).
    D, X = hero('knell', 'stand'); people['woman'] = D, X; SEA = (.10, 1., .46); foe = idle('man', (.5, 8.6), 2.); body = foe; pushes = []; info['sky'] = .13
    for k in range(3):
        leaves = BEGIN + .2 + .17 * k + .085; f = int(math.ceil(leaves * FPS)); a = palm(D[f], X[f], 'l' if k == 1 else 'r'); at = lambda t: body[1][min(N - 1, int(round(t * FPS)))][I['spine_03']] + [0, -.14, .02]
        hits = leaves + .13
        for _ in range(4): b = at(hits); hits = leaves + float(np.linalg.norm(b - a)) / 60
        L = float(np.linalg.norm(b - a)); w = (b - a) / L; pushes.append((int(round(hits * FPS)), w + [0, 0, .22])); body = thrown('man', *foe, 78, 245, pushes)
        for i in range(N):
            streak(a, b, leaves, 60, .62, 0, 3. + 7 * k, .8, i); t = i / FPS
            streak(b - w * 1.3, b + w * 1.3, 0, 60, 1.2, 4, 2. + 5 * k, .95, i, head=2.6, tail=t - hits) if t >= hits else None
            if 0 <= t - leaves < .16: info['glints'][i].append([*map(float, a), *SEA, 48 * (1 - (t - leaves) / .16) ** 2])
            if leaves <= t < hits + .2: info['glints'][i].append([*map(float, a + w * max(0, min(L, (t - leaves) * 60) - .45)), *SEA, 34 * math.exp(-16 * max(0, t - hits))])
            if 0 <= t - hits < .30: info['glints'][i].append([*map(float, b - w * .35), *SEA, 95 * (1 - (t - hits) / .30) ** 2])
            for t0, p, r0, r1, s, st in ((leaves, a, .06, .85, .16, .9), (hits, b, .10, 2.1, .24, 1.)):
                u = (t - t0) / s
                if 0 <= u < 1: info['rings'][i].append([*map(float, p), r0 + (r1 - r0) * u, st * (1 - u)])
    people['man'] = body
    for i in range(N):
        t = i / FPS - BEGIN; feet = X[i][I['pelvis']] * [1, 1, 0]
        if t >= 0: streak(feet, feet + [0, 0, 2.3], 0, 60, .9, 3, 4., 1., i, head=2.3, tail=t)
        if 0 <= t < .75: info['glints'][i].append([*map(float, (palm(D[i], X[i], 'l') + palm(D[i], X[i], 'r')) / 2), *SEA, 30 * (1 - t / .75) ** 2])
    info['things'].append(dict(model='wooden_crate_02', size=[.8, .8, .8], at=[[-1.7, 7.6, .4, .97, 0, 0, .24]] * N)); info['cam'] = [[(5.4, -2.6, 1.75), (-.55 + .5 * u, 5.6 + 4.4 * u, 1.05), 27 + 6 * u] for u in (float(ease(min(1, max(0, (i / FPS - .95) / 1.1)))) for i in range(N))]
elif SPELL == 'frostbolt':
    D, X = hero('frost', 'stand'); at = (-.4, 10.); P = idle('man', at, 1.); leaves = BEGIN + 1.0 + .13; f = int(round(leaves * FPS)); a = palm(D[f], X[f], 'r') + [0, .05, .05]; b = P[1][f][I['spine_03']] + [.03, -.15, .02]; w = b - a; L = float(np.linalg.norm(w)); w /= L; hits = leaves + L / 45; hf = int(round(hits * FPS)); sh = []
    for i in range(N):
        t = i / FPS; streak(a, b, leaves, 45, .5, 1, 5., 1.4, i)
        if t < leaves:
            g = min(1, max(0, (t - BEGIN) / .6)); half = .24 * g; p = palm(D[i], X[i], 'r'); s0 = np.array([0, 1., .04]); sh.append([*map(float, p + s0 * .25 * half + [0, 0, .06 + .06 * g]), 0, 1., .04, half if half > .01 else 0, t * 70])
        elif t < hits: sh.append([*map(float, a + w * (t - leaves) * 45), *map(float, w), .24, t * 900])
        else: sh.append([0] * 8)
        if 0 <= t - hits < .14: info['glints'][i].append([*map(float, b - w * .2), .42, .74, 1., 14 * (1 - (t - hits) / .14) ** 2])
        if sh[-1][6] > 0: info['glints'][i].append([*sh[-1][:2], sh[-1][2] + .04, .42, .74, 1., 4. * sh[-1][6] / .24])
        u = (t - hits) / .2
        if 0 <= u < 1: info['rings'][i].append([*map(float, b), .1 + 1. * u, .5 * (1 - u)])
    # Struck: he is pushed a little and shut in as he stands.
    FD, FX = P; go = np.array([.05, .16, 0])
    for i in range(hf, N): u = 1 - (1 - min(1, (i - hf) / 6)) ** 2; FD[i] = FD[hf]; FX[i] = FX[hf] + go * u
    people['man'] = FD, FX; people['woman'] = D, X; info['shard'] = sh; info['hit'] = hits; info['struck'] = [float(q) for q in b + go]; info['way'] = [float(q) for q in w]; cams((5.5, -2., 1.7), (-1.93, 4.7, 1.1), 29); info['cam'][54:] = [[(1.5, 7.4, 1.55), (-.35, 10.15, 1.), 33]] * (N - 54)
    bd = who('man'); pts = []; R = np.random.default_rng(3)
    for p, v in zip(bd['parts'], skin(bd, FD[-1], FX[-1])):
        q = p['f']; t = np.concatenate([q[:, :3], q[:, [0, 2, 3]]]); A, B, C_ = v[t[:, 0]], v[t[:, 1]], v[t[:, 2]]; n = R.poisson(np.linalg.norm(np.cross(B - A, C_ - A), axis=1) / 2 / .011 ** 2); k = np.repeat(np.arange(len(t)), n); u, z = R.random(len(k)), R.random(len(k)); o = u + z > 1; u[o] = 1 - u[o]; z[o] = 1 - z[o]; pts.append(A[k] + (B[k] - A[k]) * u[:, None] + (C_[k] - A[k]) * z[:, None])
    pts = np.concatenate(pts); pts = pts[np.unique(np.round(pts / .012).astype(int), axis=0, return_index=True)[1]]; np.savetxt(OUT + '/skin.txt', pts, fmt='%.4f', header=' '.join(map(str, info['struck'] + info['way'])), comments='')
elif SPELL == 'maw':
    # From the caster's side, then inside with the outlines of whoever is in it, then as the others see it.
    D, X = hero('maw', 'stand'); people['woman'] = D, X; people['man'] = idle('man', (-1.6, 10.2), 1.); people['bigwoman'] = idle('bigwoman', (2.2, 12.6), 3.); people['smallwoman'] = idle('smallwoman', (1.3, 9.), 2.); info['maw'] = dict(at=[0, 11., 0], opens=BEGIN + .9 + .2, reach=6)
    info['marks'] = dict(man=1, bigwoman=1, smallwoman=2, thing=3); info['things'].append(dict(model='wooden_crate_02', size=[1.7, .7, 1.05], at=[[-2.75, 12.25, .525, 1, 0, 0, 0]] * N))
    a = ((4.2, -4.2, 1.9), (.7, 5.5, 1.75), 26); c = ((-10.5, 13.5, 1.7), (0, 9.6, 2.), 22)
    def inside(i): u = (i - 78) / 40; return ((.9 - .5 * u, 5.0 + 1.2 * u, 1.7), (-.1, 11.2, 1.05), 21)
    info['cam'] = [a if i < 78 else inside(i) if i < 118 else c for i in range(N)]; info['see'] = [1 if i < 118 else 0 for i in range(N)]
else:
    V = 3.3; D, X = hero('blink', 'run', 1.22); g = np.array([-V * BEGIN + V * i / FPS for i in range(N)]); bf = int(round(BEGIN * FPS)); goes = 14.
    way = [np.array(p, float) for p in ((0, 0, 1), (0, 5.8, 1), (0, 9.4, 3.04), (0, 14., 3.04))]; hz = np.zeros(N); g[bf:] += goes; hz[bf:] = 2.04
    X = X + np.stack([np.zeros(N), g, hz], 1)[:, None]; people['woman'] = D, X; info['stairs'] = 1; t = [i / FPS - BEGIN for i in range(N)]
    up = np.array([0, 0, .95])
    for i in range(bf, N):
        come = max(t[i], .02) * 90; streak(way[0] - up, way[0] + up, 0, 14, .55, 2, 4., 1.2, i, head=1.9, tail=t[i])
        for k in range(1, 4):
            L = float(np.linalg.norm(way[k] - way[k - 1]))
            if come > 0: streak(way[k - 1], way[k], 0, 90, .72, 2, 6. + 5 * k, 1.2, i, head=min(L, come), tail=max(0, (come - L) / 90))
            come -= L
        if come > 0: streak(way[3] - up, way[3] + up, 0, 14, .55, 2, 9., 1.2, i, head=min(1.9, come * 14 / 90 + 1), tail=max(0, come / 90 - .065))
        for p, c, s in ((way[0], 9, .22), (way[3], 14, .35)):
            if t[i] < s: info['glints'][i].append([*map(float, p), .62, .50, 1., c * (1 - t[i] / s) ** 2])
        for p, r0, r1, s, st in ((way[0], 1.3, .12, .18, .7), (way[3], .15, 1.7, .30, .8)):
            u = t[i] / s
            if 0 <= u < 1: info['rings'][i].append([*map(float, p), r0 + (r1 - r0) * u, st * (1 - u)])
    cams((10., 0., 2.6), (1.3, 5., 2.1), 21)
np.savez(f'{OUT}/{SPELL}.npz', **{f'{k}_{n}': v for k, p in people.items() for n, v in zip('DX', p)}); json.dump(info, open(f'{OUT}/{SPELL}.json', 'w'))
