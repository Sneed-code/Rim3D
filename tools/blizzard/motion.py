"""Who moves how in a film of the blizzard, frame by frame: python3 motion.py <work> <shot>. Leaves <work>/o/<shot>.npz and .json for film.py and comp.py.
The caster and those in the wind move by the game's own CastMotion over real takes; those who walk get slower by the sim's own rule."""
import json, math, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE + '/../mocap/pair', HERE + '/../spellfx', HERE + '/../clipping']
import casting as C
from cast import who
from pose import place
from rule import Solid
WK, SHOT = sys.argv[1:3]; FPS = 24; LIFE, THAW, RADIUS = 10., 10., 5.; ease = C.ease
# who, where, the way they look (degrees; 0 is +y), stand or walk. opens: when in the film it breaks loose. cam: eye, looks at, lens; or two of them, it glides from one to the other.
SHOTS = dict(wide=dict(seconds=7.2, opens=1.5, caster=('woman', (-10.1, -7.2), 126), who=[('man', (2.6, .6), -72, 'walk'), ('bigman', (-3.2, -1.2), 78, 'walk'), ('smallwoman', (.2, 2.4), -35, 'stand')], cam=[((-11.9, -11.6, 1.75), (-.6, 0, 4.7), 19), ((-11.2, -10.6, 1.75), (-.2, 0, 4.5), 19)]),
             inside=dict(seconds=4.0, opens=-2.6, who=[('man', (-.5, 1.5), 8, 'walk'), ('smallwoman', (1.7, 3.0), -25, 'stand')], cam=[((.55, -3.9, 1.55), (.1, .2, 1.15), 29), ((.75, -3.6, 1.55), (.1, 0, 1.1), 29)]),
             thaw=dict(seconds=11.3, opens=-9.2, who=[('bigman', (-1.2, -.8), 30, 'stand')], cam=[((3.2, -7.4, 1.7), (-.5, 0, 3.2), 19), ((.2, -4.3, 1.5), (-1.05, -.7, .95), 24)]))
S = SHOTS[SHOT]; PACE = S.get('speed', 1.); N = int(S['seconds'] * FPS); Z = {}
clock = lambda i: i / FPS * S.get('speed', 1.) - S['opens']
inside = lambda x, y, c: 0 <= c < LIFE and math.hypot(x, y) < RADIUS
AM = []


def film(name, body, at, yaw, way, begin, warp):
    """The take runs at the pace `warp` says; the spell's own part of it doesn't."""
    at0 = C.Take.at; sub = 4; lead = .6 - begin
    C.Take.at = lambda s, t: at0(s, warp(t - lead)); K = C.play(who(body), name, way, fps=FPS * sub, seconds=max(0., lead) + N / FPS + .1) if lead >= 0 else None; C.Take.at = at0
    if K is None: K = C.play(who(body), name, way, fps=FPS * sub, seconds=.6 + N / FPS + .1); lead = 0.
    return [Solid.back(K[int(round((lead + i / FPS) * FPS * sub))][1]) for i in range(N)]


def put(k, name, frames, spots, yaw):
    D, X = [], []
    for (d, x), p in zip(frames, spots): d, x = place(np.asarray(d), np.asarray(x), (*p, 0), math.radians(yaw)); D.append(d); X.append(x)
    Z[k + '_D'], Z[k + '_X'] = np.array(D, 'f4'), np.array(X, 'f4'); print(k, 'most a joint moves in a frame, cm:', round(100 * float(np.linalg.norm(np.diff(Z[k + '_X'], axis=0), axis=2).max()), 1))


# They brace while it blows; a take of it lasts 5 s, so in a storm that is there from the start it ends when the storm does, or the film.
BRACE = S['opens'] / PACE + .15 if S['opens'] > 0 else max(S['opens'] / PACE + .15, min((S['opens'] + LIFE) / PACE + .2, S['seconds'] + .1) - 5.)
for j, (k, at, yaw, way) in enumerate(S['who']):
    slow, pos, gone = 0., np.array(at, float), 0.; dirn = np.array([math.sin(math.radians(yaw)), -math.cos(math.radians(yaw))]); warp, spots, amount = [], [], []
    if S['opens'] < 0: slow = min(.75, .05 * -S['opens'])
    for i in range(N):
        warp.append(gone); spots.append(pos.copy()); amount.append(min(1., slow / .5)); c = clock(i); dt = S.get('speed', 1.) / FPS
        slow = min(.75, slow + .05 * dt) if inside(*pos, c) else max(0., slow - .05 * dt)
        if way == 'walk': pos = pos + dirn * 1.3 * (1 - slow) / FPS
        gone += (1 - slow if way == 'walk' else 1.) / FPS
    w = lambda t, W=np.array(warp): float(np.interp(t, np.arange(N) / FPS, W)) if t >= 0 else t
    put(f'{k}{j}', 'braced', film('braced', k, at, yaw, way, BRACE, w), spots, yaw); AM.append(amount)
names = [f'{k}{j}' for j, (k, *_) in enumerate(S['who'])]
if 'caster' in S: k, at, yaw = S['caster']; put(k + '9', 'blizzard', film('blizzard', k, at, yaw, 'stand', S['opens'] - 1., lambda t: t), [at] * N, yaw); names.append(k + '9'); AM.append([0.] * N)
cam = S['cam']; u = [ease(i / max(1, N - 1)) for i in range(N)]; cams = [[(np.array(cam[0][q]) * (1 - x) + np.array(cam[-1][q]) * x).tolist() for q in range(3)] for x in u]
strong = lambda c: C.ease(c / .45) * (1 - C.ease((c - LIFE + 1.1) / 1.5)); gathers = lambda c: .35 * ease(c / 1.2) + .65 * min(1, max(0, c / (LIFE * .8))); rime = lambda c: gathers(c) if c <= LIFE else gathers(c) * (1 - ease((c - LIFE) / THAW))
storm = [dict(clock=clock(i), strong=strong(clock(i)), gather=ease((clock(i) + 1.) / 1.) * (1 - ease((clock(i) - LIFE + .3) / 2.4)), rime=rime(clock(i)) if clock(i) > 0 else 0.) for i in range(N)]
os.makedirs(WK + '/o', exist_ok=True); np.savez(f'{WK}/o/{SHOT}.npz', **Z)
json.dump(dict(frames=N, fps=FPS, names=names, amount=AM, cam=cams, storm=storm, radius=RADIUS, high=7., life=LIFE, thaw=THAW, seed=11), open(f'{WK}/o/{SHOT}.json', 'w'))
