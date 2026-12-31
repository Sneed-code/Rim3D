"""Who moves how in a film of the crushing wave: python3 motion.py <work> [shot]. Reads <work>/scene.txt and fields.bin (film_sim.cpp), leaves <work>/motion.npz, motion.json for film.py.
The caster moves by the game's own CastMotion. Whoever the sim throws goes limp (tools/executions/limp.py) and is carried by the same water: it pushes on every part of them, holds up what is under, and the
sim's own body draws the middle along, so they end where the game says."""
import json, math, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE + '/../mocap/pair', HERE + '/../spellfx', HERE + '/../clipping', HERE + '/../melee', HERE + '/../executions']
import casting as C
from cast import who
from pose import place, fk
from rule import Solid
import limp, mujoco
WK = sys.argv[1]; WHO = ['woman', 'man', 'bigman', 'smallwoman']; FPS = 30; SIDE = 72; O = np.array([40.5, 40.5])
frames, walls, at = [], [], None
for l in open(WK + '/scene.txt'):
    q = l.split()
    if q[0] == 'wall': walls.append(dict(id=int(q[1]), x=int(q[2]), y=int(q[3]), stuff=int(q[4]), gone=1 << 30, hurt=[]))
    elif q[0] == 'frame': at = dict(body={}, item=[], bit=[], wave=-1.); frames.append(at)
    elif q[0] == 'wave': at['wave'] = float(q[1])
    elif q[0] == 'body': at['body'][int(q[1])] = [float(x) for x in q[2:]]
    elif q[0] == 'item': at['item'].append([int(q[1]), q[2]] + [float(x) for x in q[3:]])
    elif q[0] == 'bit': at['bit'].append([int(q[1]), int(q[2])] + [float(x) for x in q[3:]])
    elif q[0] == 'gone': next(w for w in walls if w['id'] == int(q[1]))['gone'] = len(frames) - 1
N = len(frames); raw = np.memmap(WK + '/fields.bin', 'f4').reshape(N, -1)


def water(i, x, y):
    """Depth and speed there, metres and m/s."""
    r = raw[min(i, N - 1)]; h, mx, my = (r[2 + k * SIDE * SIDE:2 + (k + 1) * SIDE * SIDE].reshape(SIDE, SIDE) for k in range(3)); u, v = (x - r[0]) * 2 - .5, (y - r[1]) * 2 - .5
    if not (0 <= u < SIDE - 1 and 0 <= v < SIDE - 1): return 0., 0., 0.
    a, b = int(u), int(v); w = np.outer([1 - v + b, v - b], [1 - u + a, u - a]); d = float((h[b:b + 2, a:a + 2] * w).sum())
    return (d, float((mx[b:b + 2, a:a + 2] * w).sum()) / d, float((my[b:b + 2, a:a + 2] * w).sum()) / d) if d > .02 else (0., 0., 0.)


real = mujoco.MjModel.from_xml_string
def boxed(xml, *a):  # the walls that hold are there for the bodies too
    box = ''.join('<geom type="box" pos="%f %f 1.5" size=".5 .5 1.5" friction=".6 .02 .002"/>' % (w['x'] + .5, w['y'] + .5) for w in walls if w['gone'] > N); return real(xml.replace('<worldbody>', '<worldbody>' + box, 1), *a)
mujoco.MjModel.from_xml_string = boxed


def carried(b, before, first, k):
    """Limp in the water from step `first` on."""
    m = limp.model(b); d = mujoco.MjData(m); (D0, X0), (D, X) = before; d.qpos[:] = limp.state(m, b, D, X); d.qvel[:3] = np.clip((X[limp.I['pelvis']] - X0[limp.I['pelvis']]) * FPS, -3, 3); mujoco.mj_forward(m, d)
    bones = {limp.I[p[0]]: m.body(n).id for n, p in limp.PARTS.items()}; loc = {j: D[limp.PAR[j]].T @ D[j] for j in range(limp.N) if j not in bones and limp.PAR[j] >= 0}; out = []; steps = round(1 / FPS / m.opt.timestep); ip = m.body('pelvis').id; whole = m.body_mass.sum(); lies = 0
    for i in range(first, N):
        x, y, z, vx, vy, vz, how = frames[i]['body'][k]; lies = 0 if how == 1 else lies + 1
        for _ in range(steps):
            d.xfrc_applied[:] = 0; c = d.xipos; V = d.cvel
            for j in range(1, m.nbody):
                h, u, v = water(i, c[j, 0], c[j, 1]); sunk = min(1., max(0., (h - c[j, 2] + .1) / .2)); kg = m.body_mass[j]
                if sunk:
                    rel = np.array([u, v, 0]) - V[j, 3:]; s = np.linalg.norm(rel); d.xfrc_applied[j, :3] = rel * kg * min(40., .9 + 2.2 * s) * sunk + [0, 0, kg * 9.81 * 1.03 * sunk]; d.xfrc_applied[j, 3:] = -V[j, :3] * kg * .06 * sunk
            pull = 1. if lies == 0 else max(0., 1 - lies / 20.); go = np.array([(x - d.subtree_com[ip, 0]) * 40 + (vx - d.cvel[ip, 3]) * 9, (y - d.subtree_com[ip, 1]) * 40 + (vy - d.cvel[ip, 4]) * 9, ((z - d.subtree_com[ip, 2]) * 30 + (vz - d.cvel[ip, 5]) * 6 + 5.) if how == 1 else 0.])
            go *= min(1., 130 / (np.linalg.norm(go) + 1e-6)); d.xfrc_applied[1:, :3] += np.outer(m.body_mass[1:], go * pull); mujoco.mj_step(m, d)
        E = np.tile(np.eye(3), (limp.N, 1, 1)); w = min(1., (i - first) / FPS / .7); w = w * w * (3 - 2 * w)
        for j in range(limp.N):
            if j in bones: E[j] = d.xmat[bones[j]].reshape(3, 3)
            elif limp.PAR[j] >= 0: free = any(q in limp.BONES[j] for q in ('thumb', 'index', 'middle', 'ring', 'pinky')); E[j] = E[limp.PAR[j]] @ (limp.blend(loc[j], w) if free else loc[j])
        out.append((E, fk(b, E, d.xpos[ip].copy())))
    print(WHO[k], 'thrown at', first, 'ends', np.round(d.subtree_com[ip], 2), 'the sim says', frames[-1]['body'][k][:2], 'fastest', round(max(np.linalg.norm(b_[1][limp.I['pelvis']] - a_[1][limp.I['pelvis']]) * FPS for a_, b_ in zip(out, out[1:])), 1)); return out


Z = {}
for k, name in enumerate(WHO):
    x, y = frames[0]['body'][k][:2]; b = who(name); yaw = math.radians(90 if k == 0 else {1: 72, 2: 118, 3: 95}[k]); lead = .6
    first = next((i for i in range(N) if frames[i]['body'][k][6] == 1), N); K = C.play(b, 'tide', 'stand', fps=FPS * 2, seconds=lead + min(N, first) / FPS + .1) if k == 0 else None
    if K is None:
        T = C.Take(b, 'stand'); raw_ = [(d_, x_) for d_, x_ in (T.at(i / FPS + 7.3 * k) for i in range(min(N, first) + 1))]
        S = C.play(b, 'tide', 'stand', fps=1, seconds=1)[0][4]; F = []
        for d_, x_ in raw_: P = np.concatenate([x_, np.transpose(d_, (0, 2, 1)).reshape(len(x_), 9)], 1); F.append(Solid.back(S.step(P, dt=1 / FPS)[0]))
    else: F = [Solid.back(K[int(round((lead + i / FPS) * FPS * 2))][1]) for i in range(N)]
    F = [place(np.asarray(d_), np.asarray(x_), (x, y, 0), yaw) for d_, x_ in F]
    if first < N: F = F[:first] + carried(b, (F[first - 1], F[first]), first, k)
    F = F[:N]; Z[f'{k}_D'], Z[f'{k}_X'] = np.array([f[0] for f in F], 'f4'), np.array([f[1] for f in F], 'f4')
np.savez(WK + '/motion.npz', **Z); json.dump(dict(who=WHO, frames=N, walls=walls, wave=[f['wave'] for f in frames], item=[f['item'] for f in frames], bit=[f['bit'] for f in frames]), open(WK + '/motion.json', 'w')); print('frames', N)
