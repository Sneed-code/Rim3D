"""Rough films of knell, frostbolt, starless maw, blink, chain lightning, flight and psychic scream on plain ground: who moves how, frame by frame.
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
import ctypes
_L = None
def L_beat(seed, age):
    """leapBeat (ColonySim/Lightning.h): which stroke, how bright, its branches, what still glows."""
    global _L
    if _L is None:
        import subprocess, tempfile; S = HERE + '/../../game/Plugins/ColonySim/Source/ColonySim'; d = tempfile.mkdtemp(); open(d + '/b.cpp', 'w').write('#include "ColonySim/Lightning.h"\nextern "C" void beat(unsigned long long s, float a, float* o) { const colony::LeapBeat b = colony::leapBeat(s, a); o[0] = float(b.stroke); o[1] = b.lit; o[2] = b.side; o[3] = b.cool; }'); subprocess.check_call(['g++', '-std=c++20', '-O2', '-shared', '-fPIC', '-I' + S + '/Public', d + '/b.cpp', S + '/Private/Lightning.cpp', '-o', d + '/b.so']); _L = ctypes.CDLL(d + '/b.so')
    o = (ctypes.c_float * 4)(); _L.beat(ctypes.c_ulonglong(seed), ctypes.c_float(age), o); return list(o)


SPELL, OUT = sys.argv[1], sys.argv[2]; FPS = 24; BEGIN = .5  # seconds into the film the cast begins
N = {'knell': 66, 'frostbolt': 84, 'maw': 144, 'blink': 60, 'chain': 74, 'flight': 228, 'shock': 78, 'blast': 78, 'breath': 78, 'scream': 138, 'shadow': 80, 'nova': 96}[SPELL]
ease = C.ease


def hero(name, way, quick=1.):
    at0 = C.Take.at
    if quick != 1: C.Take.at = lambda s, t: at0(s, t * quick)
    K = C.play(who('woman'), {'flight': 'rise', 'blast': 'ring'}.get(name, name), way, fps=96, seconds=.6 - BEGIN + N / FPS + .1); C.Take.at = at0; A, X = [], []
    for i in range(N):
        D, x = Solid.back(K[int(round((.6 - BEGIN + i / FPS) * 96))][1]); D, x = place(np.asarray(D), np.asarray(x), (0, 0, 0), math.pi); A.append(D); X.append(x)
    return np.array(A), np.array(X)


def palm(D, X, side): return X[I['hand_' + side]] * .35 + X[I['middle_01_' + side]] * .65 + (X[I['middle_01_' + side]] - X[I['hand_' + side]]) * .5


def stands(b, D, x, side, ankle):
    """The leg reaches for `ankle` as a leg does: the knee bends, then the hip turns; the foot keeps the way it had."""
    t, c, f = I['thigh_' + side], I['calf_' + side], I['foot_' + side]; foot = D[KIDS[f]].copy(); hip = x[I['pelvis']].copy(); a, l = np.linalg.norm(x[c] - x[t]), np.linalg.norm(x[f] - x[c]); far = min(np.linalg.norm(ankle - x[t]), (a + l) * .999)
    u, v = (x[t] - x[c]) / a, (x[f] - x[c]) / l; now = math.acos(np.clip(u @ v, -1, 1)); want = math.acos(np.clip((a * a + l * l - far * far) / (2 * a * l), -1, 1)); ax = np.cross(u, v); ax /= np.linalg.norm(ax); D[KIDS[c]] = rot(ax, math.degrees(want - now)) @ D[KIDS[c]]; x = fk(b, D, hip)
    u = (x[f] - x[t]) / np.linalg.norm(x[f] - x[t]); v = (ankle - x[t]) / np.linalg.norm(ankle - x[t]); ax = np.cross(u, v); n = np.linalg.norm(ax)
    if n > 1e-6: D[KIDS[t]] = rot(ax / n, math.degrees(math.atan2(n, u @ v))) @ D[KIDS[t]]
    D[KIDS[f]] = foot; return fk(b, D, hip)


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


def rot(ax, deg):
    a = math.radians(deg); K = np.array([[0, -ax[2], ax[1]], [ax[2], 0, -ax[0]], [-ax[1], ax[0], 0.]]); return np.eye(3) + math.sin(a) * K + (1 - math.cos(a)) * K @ K


from body import PAR
def under(k, n): return k >= 0 and (k == n or under(PAR[k], n))
KIDS = {n: [k for k in range(len(BONES)) if under(k, n)] for n in range(len(BONES))}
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
elif SPELL == 'shadow':
    # Spells.cpp's own numbers: 28 m/s, leaving 9 degrees aside of where it is going and bending back on to it. The burst's smoke is live.cpp's (gas/).
    DEF = next(d for d in json.load(open(HERE + '/../../data/defs/Abilities/Abilities.json')) if d['defName'] == 'Shadowbolt')['spell']; BALL, REACH = DEF['ball'], DEF['radius'][1]
    D, X = hero('shadow', 'stand'); leaves = BEGIN + .45 + .13; f = int(round(leaves * FPS)); a = palm(D[f], X[f], 'r') + [0, .05, .05]; b = np.array([-.3, 11., 1.3]); P = idle('man', (b[0] - .08, b[1] + .28), 1.); w = b - a; L = float(np.linalg.norm(w)); w /= L; side = np.array([w[1], -w[0], 0]); hits = leaves + L / 28; hf = int(math.ceil(hits * FPS)); info['sky'] = .8
    on = lambda s: a + w * s + side * (math.tan(math.radians(9)) * s * (1 - s / L)); FD, FX = P[0].copy(), P[1].copy(); VIOLET = (.42, .16, 1.)
    for i in range(N):
        t = i / FPS; s = (t - leaves) * 28; q = (t - BEGIN) / .45
        if 0 < q and t < leaves:
            r = BALL[0] + (BALL[1] - BALL[0]) * min(1, q); p = palm(D[i], X[i], 'r') + [0, .02, .02 + r]; info['streaks'][i].append([*map(float, p - [.8, 0, 0]), *map(float, p + [.8, 0, 0]), 1., t - BEGIN, 0, r, 7, 3., 1.]); info['glints'][i].append([*map(float, p), *VIOLET, 1. * min(1, q)])
        elif t >= leaves:
            s1 = min(s, L); s0 = max(0, s1 - 6.); ta = max(0, t - hits)
            if ta < 1.1: u = np.clip((ta - .4) / .7, 0, 1); info['streaks'][i].append([*map(float, on(s0)), *map(float, on(s1)), s1, ta, 28, 4.5 * BALL[1], 6, 3., float(1 - u * u * (3 - 2 * u))])
            if ta == 0: info['glints'][i].append([*map(float, on(s1)), *VIOLET, 2.2])
            if 0 < ta < .5: info['glints'][i].append([*map(float, b - w * .3), *VIOLET, 5 * (1 - ta / .5) ** 2])
            if 0 < ta < .3: info['streaks'][i].append([*map(float, b - w * .7 * REACH), *map(float, b + w * .7 * REACH), 1.4 * REACH, ta, 28, .7 * REACH, 8, 3., 1.])
        u = (t - hits) / .24
        if 0 <= u < 1: info['rings'][i].append([*map(float, b), .1 + 1.05 * REACH * u, .9 * (1 - u)])
    # Push.h's shove: he goes back GIVES metres, on his own feet, a step at a time, while the chest is knocked round.
    bd = who('man'); GIVES = float(os.environ.get('GIVES', .85)); stood = {q: FX[hf][I['foot_' + q]].copy() for q in 'lr'}
    for i in range(hf - 1, N):
        q = i / FPS - hits
        if q < 0: continue
        up_ = lambda a0, a1: float(ease(np.clip((q - a0) / (a1 - a0), 0, 1)))
        hit_, fold, guard = up_(0, .12) * (1 - up_(.16, .46)), up_(.14, .38) * (1 - up_(.62, 1.05)), up_(.55, .95); D2 = FD[i].copy(); gone = GIVES * (1 - (1 - min(1, q / .72)) ** 2.2)
        # The chest is driven back and round from the side it struck, then he doubles over it, then he has himself again.
        for bone, ax, deg in (('pelvis', (0, 0, 1), 12 * hit_ + 14 * fold - 16 * guard), ('spine_01', (1, 0, 0), -22 * hit_ + 20 * fold + 5 * guard), ('spine_02', (0, 0, 1), 26 * hit_ + 10 * fold - 8 * guard), ('spine_03', (1, 0, 0), -20 * hit_ + 22 * fold + 6 * guard), ('head', (1, 0, 0), 34 * hit_ - 8 * fold - 6 * guard)): D2[KIDS[I[bone]]] = rot(ax, deg) @ D2[KIDS[I[bone]]]
        x = fk(bd, D2, FX[i][I['pelvis']] + [0, gone, -.05 * hit_ - .13 * fold - .05 * guard])
        # The arms are left behind and fly, then come up before him.
        for side_, out in (('l', 1.), ('r', -1.)):
            for bone, child, fly, crouch, held in (('upperarm_', 'lowerarm_', (.85 * out, -.62, .18 if out > 0 else .45), (.45 * out, -.55, -.6), (.32 * out, -.45, -.83)), ('lowerarm_', 'hand_', (.45 * out, -.80, .55 if out > 0 else .2), (-.15 * out, -.80, -.2), (-.10 * out, -.66, .74))):
                t, c = I[bone + side_], I[child + side_]; u = (x[c] - x[t]) / np.linalg.norm(x[c] - x[t]); w0 = max(0., 1 - max(hit_, fold, guard, up_(0, .08))); v = w0 * u + hit_ * np.array(fly) + fold * np.array(crouch) + guard * np.array(held); v /= np.linalg.norm(v); ax = np.cross(u, v); n = np.linalg.norm(ax)
                if n > 1e-6: D2[KIDS[t]] = rot(ax / n, math.degrees(math.atan2(n, u @ v))) @ D2[KIDS[t]]
                x = fk(bd, D2, x[I['pelvis']].copy())
        for leg, steps in (('r', ((.03, .24, .55), (.46, .70, 1.))), ('l', ((.20, .46, .72), (.66, .88, .90)))):
            at, up, was = 0., 0., 0.
            for t0, t1, to in steps:
                u = float(np.clip((q - t0) / (t1 - t0), 0, 1)); at += (to - was) * float(ease(u)); up += .085 * math.sin(math.pi * u); was = to
            x = stands(bd, D2, x, leg, stood[leg] + [0, GIVES * at, up])
        FD[i] = D2; FX[i] = x
    people['woman'] = D, X; people['man'] = FD, FX; info['gas'] = dict(look='GLOOM', value='0,0,1.3', at=[b[0], b[1], 0.], opens=hits, reach=REACH)
    info['cam'] = [[(2.5, -2.5, 1.6), (.0, 3.4, 1.1), 27] if i < f + 5 else [(3.6, 7.6, 1.6), (-.35, 11.1, 1.15), 27] for i in range(N)]
elif SPELL == 'nova':
    # FrostNova.cpp's own numbers: 18 m/s out to 8 m. They come at her and stop where it reaches them, held at the feet; the rest of them goes on a little.
    D, X = hero('nova', 'stand'); people['woman'] = D, X; goes = BEGIN + .45 + .13; info['sky'] = .8; info['ice'] = []
    for k, at, t0 in (('man', (.2, 4.0), 0.), ('smallwoman', (-3., 5.0), .3)):
        bd = who(k); T = C.Take(bd, 'walk'); r = math.hypot(*at); hit = goes + r / 18; yaw = math.atan2(at[0], -at[1]) + math.pi; yaw = math.atan2(-at[0], at[1]); hf = int(math.ceil(hit * FPS)); FD, FX = [], []
        # (the walk faces -y: turned to face her)
        toward = -np.array([*at, 0.]) / r
        S_ = C.Take(bd, 'stand')
        for i in range(N):
            q = min(i, hf) / FPS; d, x = T.at(t0 + q); d, x = place(np.asarray(d), np.asarray(x), (0, 0, 0), yaw); x = x + np.array([*at, 0.]) - toward * 1.3 * (hf / FPS - q)
            if i >= hf:
                u = i / FPS - hit; d = d.copy(); fade = 1 - float(ease(min(1, max(0, (u - 1.68) / .72)))); g = 30 * fade * math.exp(-1.9 * u) * math.sin(6.2 * u); reach = 52 * fade * float(ease(min(1, u / .22))) * math.exp(-1.1 * u); ax = np.cross([0, 0, 1.], toward); hip = x[I['pelvis']].copy()
                keep = d.copy()
                for bone, share in (('spine_01', 1.),): d[KIDS[I[bone]]] = rot(ax, g * share) @ d[KIDS[I[bone]]]
                for bone, sg in (('upperarm_l', 1), ('upperarm_r', -1)): d[KIDS[I[bone]]] = rot(toward, sg * reach * (1 + .35 * math.sin(5.3 * u + .95 * (1 - sg)))) @ d[KIDS[I[bone]]]
                x = fk(bd, d, hip)
            FD.append(d); FX.append(x)
        people[k] = np.array(FD), np.array(FX); v = np.concatenate([np.asarray(q) for q in skin(bd, FD[-1], FX[-1])]); tri = []
        R = np.random.default_rng(3); pts = []
        for p, vv in zip(bd['parts'], skin(bd, FD[-1], FX[-1])):
            q = p['f']; t = np.concatenate([q[:, :3], q[:, [0, 2, 3]]]); A, B, C_ = vv[t[:, 0]], vv[t[:, 1]], vv[t[:, 2]]; low = np.minimum(np.minimum(A[:, 2], B[:, 2]), C_[:, 2]) < .5; A, B, C_ = A[low], B[low], C_[low]; n = R.poisson(np.linalg.norm(np.cross(B - A, C_ - A), axis=1) / 2 / .009 ** 2); m = np.repeat(np.arange(len(A)), n); u, z = R.random(len(m)), R.random(len(m)); o = u + z > 1; u[o] = 1 - u[o]; z[o] = 1 - z[o]; pts.append(A[m] + (B[m] - A[m]) * u[:, None] + (C_[m] - A[m]) * z[:, None])
        pts = np.concatenate(pts); np.savetxt(f'{OUT}/feet_{k}.txt', pts, fmt='%.4f'); info['ice'].append([k, hit])
    for i in range(N):
        u = (i / FPS - goes) / .45
        if 0 <= u < 1: info['rings'][i].append([0, 0, .25, .3 + 7.5 * u, .8 * (1 - u)])
        if 0 <= i / FPS - goes < .5: info['glints'][i].append([0, .2, .5, .42, .74, 1., 9 * (1 - (i / FPS - goes) / .5) ** 2])
    info['gas'] = dict(look='NOVA', value='18', at=[0., 0., 0.], opens=goes, reach=8); info['rime'] = [goes, 18, 8]; info['ring'] = True
    info['cam'] = [[(5.4, -3.4, 2.7), (-.6, 2.2, .75), 24]] * 52 + [[(2.0, 1.6, 1.15), (.1, 4.1, .55), 30]] * (N - 52)
elif SPELL in ('shock', 'blast', 'breath'):
    # The numbers of data/defs/Abilities, and the sim's own rule for a push (Surge.cpp shove): speed by force and weight.
    DEF = next(d for d in json.load(open(HERE + '/../../data/defs/Abilities/Abilities.json')) if d['defName'] == {'shock': 'Shockwave', 'blast': 'BlastWave', 'breath': 'DragonsBreath'}[SPELL])['spell']; U = DEF['surge']; GOES = BEGIN + DEF['charge']; loses = 1 - U.get('slows', .5)
    when = lambda r: -math.log(max(1e-4, 1 - min(r, U['reach']) * loses / U['reach'])) * U['reach'] / (U['speed'] * loses); out = lambda t: min(U['reach'], U['reach'] / loses * (1 - math.exp(-U['speed'] * loses * max(0, t) / U['reach'])))
    force = lambda r: 1 / (1 + (1 / U.get('far', 1) - 1) * min(1, max(0, (r - U.get('full', 1)) / (U['reach'] - U.get('full', 1)))))
    D, X = hero(SPELL, 'stand'); people['woman'] = D, X
    who_ = {'shock': [('man', .5, 4.4, 78), ('bigman', -2.3, 7.4, 104), ('smallwoman', 2.6, 10.5, 52)], 'blast': [('man', .9, 2.6, 78), ('bigman', -2.7, .4, 104), ('smallwoman', 2.4, -1.5, 52)], 'breath': [('man', .25, 3.6, 78), ('smallwoman', -.9, 5.6, 52)]}[SPELL]
    for n, (k, x, y, kg) in enumerate(who_):
        r = math.hypot(x, y); f = max(1, int(round((GOES + (when(r) if SPELL != 'breath' else .10 + r / 22)) * FPS))); v = min(17, U['push'] * (force(r) if SPELL != 'breath' else 1) * (75 / kg) ** .55); up = 1.1 + U['lift'] * v
        FD, FX = idle(k, (x, y), 1.3 * n); go = [x / r * v, y / r * v, up]; people[k] = thrown(k, FD, FX, kg, kg * float(np.linalg.norm(go)), [(f, go)])
    for m, s, x, y, kg in {'shock': [('wooden_crate_02', .6, -1.1, 3.3, 14), ('wooden_crate_02', .6, 1.9, 6.2, 14), ('Barrel_01', .8, -.7, 9.4, 25)], 'blast': [('wooden_crate_02', .6, -1.6, 2.7, 14)], 'breath': [('wooden_crate_02', .6, 1.1, 4.8, 14)]}[SPELL]:
        r = math.hypot(x, y); v = min(17, U['fling'] * (force(r) if SPELL != 'breath' else 1) * kg ** -.36); go = [x / r * v, y / r * v, .8 + .3 * v]; size = [s, s, s] if 'crate' in m else [.58, .58, .88]
        info['things'].append(dict(model=m, size=size, at=crate((x, y), size, kg, kg * float(np.linalg.norm(go)), go, int(round((GOES + (when(r) if SPELL != 'breath' else .10 + r / 22)) * FPS)), .1)))
    # The mouth as USurgeSubsystem::MouthOf has it: a little before the lips, frame by frame.
    info['goes'] = GOES; info['surge'] = U; info['sky'] = 1.; big = who('woman')['head'][I['head']][2] / 1.55; mouth = X[:, I['head']] + [0, .13 * big + .08, -.03 * big]; info['mouth'] = [[float(q) for q in m] for m in mouth]; info['front'] = [out(i / FPS - GOES) for i in range(N)]
    for i in range(N):
        t = i / FPS - GOES
        if SPELL == 'blast' and 0 <= t < 1.6:
            r = max(.5, out(t) * .8); e = 420 * min(1, t / .04) * math.exp(-t / .38)
            for q in range(6): a = q * math.pi / 3 + .3; info['glints'][i].append([r * math.cos(a), r * math.sin(a), .9 + 1.2 * min(1, t), 1., .42, .12, e / 6 * .38])
        if SPELL == 'breath' and 0 <= t < 1.8:
            e = 300 * min(1, t / .05) * (1 if t < .65 else math.exp(-(t - .65) / .35)); m = info['mouth'][i]
            for q in range(5): y = min(7.5, .8 + 1.5 * q); info['glints'][i].append([m[0], m[1] + y, 1.25, 1., .43, .13, e / 5 * .32 * (1 if t * 24 > y else 0)])
    cams(*{'shock': ((7.6, -3.6, 2.0), (-.5, 4.6, 1.0), 25), 'blast': ((7.2, -8.6, 2.5), (0, .4, .9), 30), 'breath': ((5.9, -1.3, 1.6), (0, 2.3, 1.1), 24)}[SPELL])
elif SPELL == 'maw':
    # From the caster's side, then inside with the outlines of whoever is in it, then as the others see it.
    D, X = hero('maw', 'stand'); people['woman'] = D, X; people['man'] = idle('man', (-1.6, 10.2), 1.); people['bigwoman'] = idle('bigwoman', (2.2, 12.6), 3.); people['smallwoman'] = idle('smallwoman', (1.3, 9.), 2.); info['maw'] = dict(at=[0, 11., 0], opens=BEGIN + .9 + .2, reach=6)
    info['marks'] = dict(man=1, bigwoman=1, smallwoman=2, thing=3); info['things'].append(dict(model='wooden_crate_02', size=[1.7, .7, 1.05], at=[[-2.75, 12.25, .525, 1, 0, 0, 0]] * N))
    a = ((4.2, -4.2, 1.9), (.7, 5.5, 1.75), 26); c = ((-10.5, 13.5, 1.7), (0, 9.6, 2.), 22)
    def inside(i): u = (i - 78) / 40; return ((.9 - .5 * u, 5.0 + 1.2 * u, 1.7), (-.1, 11.2, 1.05), 21)
    info['cam'] = [a if i < 78 else inside(i) if i < 118 else c for i in range(N)]; info['see'] = [1 if i < 118 else 0 for i in range(N)]
elif SPELL == 'chain':
    # The first from the right hand, then from each to the next: UChainFx in the game, tools/spellfx/strips.cpp here.
    D, X = hero('chain', 'stand'); people['woman'] = D, X; info['sky'] = .10; info['strips'] = [[] for _ in range(N)]; strikes = BEGIN + .4 + .05; hf = int(math.ceil(strikes * FPS)); BLUE = (.60, .72, 1.)
    foes = [('man', (.3, 6.0), 1.), ('bigman', (4.0, 8.8), 3.), ('smallwoman', (-2.4, 12.6), 2.), ('bigwoman', (3.0, 16.4), 4.), ('tallman', (8.2, 19.), 5.)]; hit = []; R = np.random.default_rng(5)
    LIMBS = [('upperarm', 'lowerarm', .05), ('lowerarm', 'hand', .04), ('thigh', 'calf', .08), ('calf', 'foot', .055)]
    for n, (k, at, t0) in enumerate(foes):
        FD, FX = idle(k, at, t0); b = who(k); dmg = .85 ** n; w = np.array([0, 1., .1]) if n == 0 else FX[hf][I['spine_03']] - hit[-1]; w[2] = .12
        # Locked in a cramp for as long as it burns, then the first goes down limp and the others stagger on their feet.
        for f in range(hf, N):
            t = (f - hf) / FPS; q = dmg * (math.exp(-(t / .42) ** 2) + .25 * math.exp(-(t / .9) ** 2)); D2 = FD[hf].copy() if t < .5 else FD[f].copy()
            for bone, ax, deg in (('spine_01', (1, 0, 0), 9), ('spine_03', (1, 0, 0), 8), ('head', (1, 0, 0), 13), ('upperarm_l', (0, 1, 0), 24), ('upperarm_r', (0, 1, 0), -24), ('lowerarm_l', (1, 0, 0), -34), ('lowerarm_r', (1, 0, 0), -34), ('thigh_l', (1, 0, 0), -6), ('thigh_r', (1, 0, 0), -6), ('calf_l', (1, 0, 0), 11), ('calf_r', (1, 0, 0), 11)):
                a = deg * q + 5.5 * q * R.normal(); D2[KIDS[I[bone]]] = rot(ax, a) @ D2[KIDS[I[bone]]]
            FD[f] = D2; FX[f] = fk(b, D2, FX[f][I['pelvis']])
        if n == 0: fall = hf + 5; FD, FX = thrown(k, FD, FX, 78, 60, [(fall, w)])
        people[k] = FD, FX; hit.append(FX[hf][I['spine_02']] + [0, -.02, .06])
    def body(k, i): return people[k][1][i][I['spine_02']] + [0, -.02, .06]
    for i in range(N):
        t = i / FPS; q = t - BEGIN; pr, pl = palm(D[i], X[i], 'r'), palm(D[i], X[i], 'l'); S_ = info['strips'][i]
        if 0 <= q < .45:  # arcs between the hands
            for k in range(3 + int(7 * q / .45)):
                g = np.random.default_rng(int(t * 15) // (1 + k % 3) * 97 + k); a, b = pr + g.normal(size=3) * .035, pl + g.normal(size=3) * .035
                if k % 3 == 2: b = a + g.normal(size=3) * .09
                S_.append(['A', int(g.integers(1e9)), .3 + .7 * q / .45, .016 + .012 * q / .45, .30, *a, *b])
            info['glints'][i].append([*map(float, (pr + pl) / 2), *BLUE, 5 * (q / .45) ** 1.5 * (.75 + .25 * math.sin(t * 131))])
        if t >= strikes:
            frm = X[i][I['middle_03_r']]
            for n, (k, *_ ) in enumerate(foes):
                to = body(k, i); age = t - strikes - .03 * n; strong = .85 ** n; S_.append(['L', 4021 + 37 * n, age, *frm, *to, .12 * strong ** 1.6, strong]); back = frm; frm = to
                if 0 <= age:
                    P = people[k][1][i]; limbs = [(*P[I[f'{a}_{s}']], *P[I[f'{b}_{s}']], r) for a, b, r in LIMBS for s in 'lr'] + [(*P[I['spine_01']], *P[I['neck_01']], .15), (*P[I['neck_01']], *(P[I['head']] + [0, 0, .12]), .10)]
                    S_.append(['B', 811 + n, age, .85 ** n, len(limbs), *[x for l in limbs for x in l]])
                    beat = L_beat(4021 + 37 * n, age); c = P[I['spine_03']]; toward = np.asarray(back) - c; far = np.linalg.norm(toward); toward = toward / far * min(1.15, .45 * far)
                    info['glints'][i].append([*map(float, c + toward + [0, 0, .1]), *BLUE, 15 * strong * beat[1] + 1.5 * strong * max(0, 1 - age / 1.4) ** 2 * (.6 + .4 * math.sin(t * 171 + n))])
                    if n == 0: info['glints'][i].append([*map(float, frm * .4 + X[i][I['middle_03_r']] * .6 + [0, 0, .15]), *BLUE, 46 * beat[1]])
                    u = age / .22
                    if u < 1: info['rings'][i].append([*map(float, c), .1 + 1.0 * u, .55 * (1 - u)])
            a = t - strikes
            if a < .5: [S_.append(['A', int(np.random.default_rng(int(t * 17) * 31 + k).integers(1e9)), .8 * (1 - a / .5), .014, .3, *pr, *(pr + np.random.default_rng(int(t * 17) * 31 + k).normal(size=3) * .10)]) for k in range(4)]
    cams((3.0, -4.2, 4.1), (.5, 7.8, .85), 26)
elif SPELL == 'scream':
    # DreadSystem's own numbers: it leaves 0.55 s in, runs 12 m at 40 m/s, 35 degrees to each side; 0.3 s of flinching, then they cower or run, 4.5 s in all.
    from pose import Clip, Retarget
    D, X = hero('scream', 'stand'); people['woman'] = D, X; info['sky'] = .34; goes = BEGIN + .55; gf_ = int(math.ceil(goes * FPS)); REACH, PACE, OPENS, DREAD = 12., 40., math.tan(math.radians(35)), (.50, .30, 1.)
    head = X[gf_][I['head']] + [0, .13, .07]; way = np.array([0, 1., -.05]); way /= np.linalg.norm(way); COWER = Clip('ScreamCower')
    def blend(b, A, B, w):
        U = A[0] * (1 - w) + B[0] * w; u, _, v = np.linalg.svd(U); d = u @ v; return d, fk(b, d, A[1][I['pelvis']] * (1 - w) + B[1][I['pelvis']] * w)
    def cower(b, t, yaw):  # the motion CowerInTerror: from 1.1 s in, 1.2 times as fast, once
        q = Retarget(b, COWER); d, x = q.at(min(33 + max(t, 0) * 36, COWER.L - 1)); d0, x0 = q.at(33); f = np.cross(x0[I['thigh_l']] - x0[I['thigh_r']], [0, 0, 1.]); a = -(math.atan2(f[1], f[0]) + math.pi / 2); h = x0[I['pelvis']] * [1, 1, 0]
        d, x = place(np.asarray(d), np.asarray(x - h), (0, 0, 0), a + yaw); return d, x - [0, 0, x[:, 2].min() - .015]  # (at nobody's place yet)
    foes = [('man', (-1.0, 5.6), 1., 0), ('bigman', (2.1, 7.4), 3., 0), ('smallwoman', (-2.9, 8.4), 2., 2.1), ('tallman', (.7, 9.8), 5., 2.7)]
    for n, (k, at, t0, runs) in enumerate(foes):
        b = who(k); FD, FX = idle(k, at, t0); FD, FX = FD.copy(), FX.copy(); at = np.array([*at, 0.]); hit = goes + (float(np.linalg.norm(at)) - .1) / PACE; T = C.Take(b, 'run') if runs else None; p = at.copy(); yaw = 0.; off = math.atan2(-at[0], at[1]) * .8 + math.pi
        for i in range(N):
            q = i / FPS - hit
            if q < 0: continue
            j = float(ease(min(1, q / .10)) * (1 - ease((q - .16) / .30))); D2 = FD[i].copy()  # it goes through the head: thrown back, the hands on their way up
            for bone, ax, deg in (('spine_01', (1, 0, 0), 7), ('spine_03', (1, 0, 0), 9), ('head', (1, 0, 0), 20), ('upperarm_l', (0, 1, 0), 30), ('upperarm_r', (0, 1, 0), -30), ('lowerarm_l', (1, 0, 0), -45), ('lowerarm_r', (1, 0, 0), -45)): D2[KIDS[I[bone]]] = rot(ax, deg * j + 1.6 * j * math.sin(q * 71 + n)) @ D2[KIDS[I[bone]]]
            now = D2, fk(b, D2, FX[i][I['pelvis']])
            if not runs: FD[i], FX[i] = blend(b, now, (lambda c: (c[0], c[1] + at))(cower(b, q - .3, .25 * (n - .5))), float(ease((q - .3) / .25))); continue
            v = 4.6 * float(ease((q - .28) / .45) * (1 - ease((q - runs) / .5))); yaw = off * float(ease((q - .2) / .5)); p = p + np.array([math.sin(yaw), -math.cos(yaw), 0]) * v / FPS
            d, x = T.at(q * 1.12); d, x = place(np.asarray(d), np.asarray(x), (0, 0, 0), yaw); go = d, x + p; lean = float(ease((q - .22) / .4)); d, x = cower(b, q - runs, yaw); down = d, x + p; FD[i], FX[i] = blend(b, blend(b, now, go, lean), down, float(ease((q - runs) / .25)))
        people[k] = FD, FX; hf = min(N - 1, int(round(hit * FPS))); a = FX[max(0, hf - 1)][I['head']] + [0, 0, .08]; w = a - head; w /= np.linalg.norm(w)
        for i in range(N):
            streak(a - w * .12, a + w * 1.5, hit - .02, 16, .34, 2, 3. + 5 * n, .9, i); u = (i / FPS - hit) / .24
            if 0 <= u < 1: info['rings'][i].append([*map(float, a), .1 + .65 * u, .8 * (1 - u)])
    for i in range(N):
        t = i / FPS; q = t - BEGIN; streak(head, head + way * REACH, goes, PACE, REACH * OPENS, 5, 3.3, .95, i); brow = X[i][I['head']] + [0, .13, .07]
        if 0 <= q < 1.3: info['glints'][i].append([*map(float, brow + [0, .12, 0]), *DREAD, 22 * (1 - q / 1.3) ** 2])
        u = q / .5
        if 0 <= u < 1: info['rings'][i].append([*map(float, brow), .75 - .69 * u, .7 * (1 - u)])
        for far, c, lasts in ((.6, 45, .42), (.45 * REACH, 45, .55)):
            if 0 <= t - goes < lasts: info['glints'][i].append([*map(float, head + way * far), *DREAD, c * (1 - (t - goes) / lasts) ** 2])
        for far, r0, r1, lasts, st in [(.25, .08, 1.2, .20, 1.)] + [((.12 + .2 * k) * REACH, .45 * (.12 + .2 * k) * REACH * OPENS, 1.15 * (.12 + .2 * k) * REACH * OPENS, .16 + (.12 + .2 * k) * REACH / PACE, .85 - .1 * k) for k in range(1, 5)]:
            u = (t - goes) / lasts
            if 0 <= u < 1: info['rings'][i].append([*map(float, head + way * far), r0 + (r1 - r0) * u, st * (1 - u)])
    info['cam'] = [[(3.3, -3.9, 2.35), (-.1, 6.2, 1.05), 27] if i < 62 else [(-3.9 + .25 * (i - 62) / 72, 2.6, 1.55), (.6, 8.2, .75), 27] for i in range(N)]
elif SPELL == 'flight':
    # LevitateSystem's own numbers: 16 m/s2, 8 m/s and 14 fast, up 1.3 m by itself, set down at the end.
    D, X = hero('flight', 'stand'); info['sky'] = .6; K = C.Cast(who('woman')); T = C.Take(who('woman'), 'stand'); from rule import Solid, person
    body = person(who('woman')); p, v = np.zeros(3), np.zeros(3); yaw = 0.; up0 = BEGIN + .5; A, B, G = [], [], []; fps = 96; info['bits'] = []; ends = 7.3
    def want(t):  # along +y is ahead
        if t < up0 + 1.5: return 0, 0, 0
        if t < up0 + 3.0: return -.22, 1., .30
        if t < up0 + 3.9: return .75, .55, -.10
        return 0, 0, 0
    track = []; was = False
    for j in range(int(N / FPS * fps) + 1):
        t = j / fps; dt = 1 / fps; on = t >= up0 and not (t > ends and p[2] <= .02); sinking = on and t > ends - 0.; q = t - up0; wx, wy, wz = want(t)
        if on:
            aim = np.array([wx * 6, wy * 6, wz * 5.]); aim[2] = (1.3 - p[2]) * 3.2 if q < 1.4 else aim[2]
            if q < 1.4: aim[2] = np.clip(aim[2], 0, 1.7)
            if sinking: aim[2] = -max(.45, min(5, p[2] * 1.15))
            d = aim - v; l = np.linalg.norm(d[:2]); v[:2] += d[:2] * min(1, 9 * dt / max(l, 1e-6)); v[2] += np.clip(d[2], -7 * dt, 7 * dt); p = p + v * dt; p[2] = max(p[2], 0)
        else: v = v * 0
        turn_to = math.atan2(-v[0], v[1]) if np.linalg.norm(v[:2]) > 1. else yaw; yaw += (turn_to - yaw) * (1 - math.exp(-3.5 * dt)); c, s_ = math.cos(yaw), math.sin(yaw)
        K.step(dt, speed=0, **C.spell('rise', t + .6 - BEGIN)); K.air(dt, on=on, sinking=sinking, room=p[2], ahead=-s_ * v[0] + c * v[1], right=c * v[0] + s_ * v[1], up=v[2], left=max(0, ends - t)); g = K.grit(dt, on, p[0], p[1], 0, p[2], v[0], v[1], 1. if on and not was else .6 if was and not on else 0.); was = on
        if j % (fps // FPS) == 0 and len(A) < N:
            D_, X_ = T.at(t); P = body.step(K.apply(D_, X_), dt=1 / FPS)[0]; D_, X_ = Solid.back(P); D_, X_ = place(np.asarray(D_), np.asarray(X_), (0, 0, 0), math.pi + yaw); A.append(D_); B.append(X_ + p); info['bits'].append([[round(float(x), 4) for x in b] for b in g]); track.append(p.copy())
    people['woman'] = np.array(A), np.array(B); track = np.array(track)
    # What holds them: the air round them wavers a little (DrawAir in LevitateSubsystem.cpp), in and out over half a second.
    holds = 0.; info['air'] = []
    for i in range(N): holds += ((1. if up0 <= i / FPS < ends + .3 else 0.) - holds) * (1 - math.exp(-6. / FPS)); info['air'].append([*map(float, track[i] + [0, 0, .84]), 1.25, holds])
    # A pulse under them now and then: the air they stand on.
    for i in range(N):
        t = i / FPS
        for t0 in np.arange(up0, ends + .6, .62):
            u = (t - t0) / .75
            if 0 <= u < 1 and track[i][2] > .1: info['rings'][i].append([*map(float, track[i] + [0, 0, .12 - .35 * u]), .12 + .75 * u, .42 * (1 - u)])
    from scipy.ndimage import gaussian_filter1d as gf
    look = gf(track, 9, axis=0, mode='nearest'); info['cam'] = [[(3.0 + .80 * float(q[0]), 2.5 + .86 * float(q[1]), 1.0 + .35 * float(q[2])), (float(q[0]) * .98, float(q[1]) * .98, float(q[2]) * .97 + .92), 27] for q in look]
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
