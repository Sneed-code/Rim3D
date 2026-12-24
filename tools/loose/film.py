"""A short film of the game's rule for loose things: a severed head, an arm, a crate and a rifle dropped, kicked, shot and hit
by a car, moved by the game's own code (film_sim.cpp) and drawn by Blender. docs/design/loose-things.md "The film".
  python3 -I film_get.py; PAIR_WORK=... sh ../mocap/pair/setup.sh; g++ ... film_sim.cpp Loose.cpp Defs*.o -o $LOOSE_WORK/film_sim
  blender -b -P film.py -- prep               the pieces, the script and the motion; saves film.blend
  blender -b film.blend -P film.py -- shots [take:frame ...] | part <i> <n>"""
import json, math, os, pickle, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import film_things as T
from film_things import *
import cast, rend
from body import BONES
from pose import fk, place
FPS = 24; B = {b: i for i, b in enumerate(BONES)}; NAMES = ('head', 'arm', 'crate', 'rifle')
KIND = dict(head='flesh', arm='flesh', crate='wood', rifle='metal'); KG = dict(head=4.7, arm=3.9, crate=24, rifle=3.9)
LINE = dict(head=-1.45, arm=-.5, crate=.5, rifle=1.5)
CAR_V, BRAKE, GRIP = 9.5, .7, 6.5  # it brakes after so many seconds, as hard as its tyres hold


def car_at(t):
    """Where the car's middle is and its speed, t seconds after it sets off."""
    k = max(0, min(t - BRAKE, CAR_V / GRIP)); return -8 + CAR_V * min(t, BRAKE) + CAR_V * k - GRIP * k * k / 2, CAR_V - GRIP * k


def ease(t, keys):
    for (a, x), (b, y) in zip(keys, keys[1:]):
        if t <= b: k = (t - a) / (b - a); k = max(0, min(1, k)); return x + (y - x) * k * k * (3 - 2 * k)
    return keys[-1][1]


def kicker(man, t, heavy=False):
    """He stands, draws his right leg back and kicks. World turns of the bones and where the joints are."""
    d = np.pi / 180; rx = lambda a: np.array(Matrix.Rotation(a * d, 3, 'X')); ry = lambda a: np.array(Matrix.Rotation(a * d, 3, 'Y'))
    up = heavy and -17 or -50  # something heavy stops his foot
    thigh = ease(t, [(0, 0), (.36, 32), (.52, -8), (.68 if not heavy else .56, up), (.72, up), (1.1, 0)]); knee = ease(t, [(0, 4), (.36, 78), (.52, 24), (.62, 6 if not heavy else 20), (.8, 22), (1.1, 4)])
    lean = ease(t, [(0, 0), (.36, -9), (.62, 7), (1.1, 0)]); swing = ease(t, [(0, 0), (.36, 26), (.64, -30), (1.1, 0)]); D = np.array([np.eye(3)] * len(BONES))
    par = [BONES.index(man_parent(b)) if man_parent(b) else -1 for b in BONES]
    for i, b in enumerate(BONES):
        base, _, side = b.rpartition('_'); up = D[par[i]] if par[i] >= 0 else np.eye(3); s = -1 if side == 'l' else 1
        if b == 'spine_01': D[i] = rx(lean)
        elif base == 'upperarm': D[i] = rx(lean + (swing if side == 'l' else -swing)) @ ry(s * -30)
        elif base == 'lowerarm': D[i] = rx(-16) @ up
        elif b == 'thigh_r': D[i] = rx(thigh)
        elif b == 'calf_r': D[i] = rx(thigh + knee)
        elif b == 'foot_r': D[i] = rx(thigh + knee + ease(t, [(0, -4), (.36, 20), (.55, 26), (1.1, -4)]))
        elif b == 'thigh_l': D[i] = rx(-7)
        elif b == 'calf_l': D[i] = rx(7)
        elif b == 'foot_l': D[i] = np.eye(3)
        elif b in ('Root', 'pelvis'): D[i] = np.eye(3)
        else: D[i] = up
    H = man['head']; hip = H[B['pelvis']].copy(); X = fk(man, D, hip); hip[2] -= X[B['foot_l']][2] - H[B['foot_l']][2]; X = fk(man, D, hip)
    return place(D, X, (0, 0, 0), math.pi / 2)


def man_parent(b):
    from body import RIG
    return RIG['bones'][b]['parent']


def script(things, man, mid):
    """mid: where each thing's middle lies in the shot take before the first shot (None: not known yet, a first run finds it)."""
    out = []
    for n in NAMES:
        P, F = things[n].points(); out.append(f'shape {n} {len(P)} {len(F)}'); out += ['%.5f %.5f %.5f' % tuple(p) for p in P]; out += ['%d %d %d' % tuple(f) for f in F]
    rest = dict(head=(.2, 0, .3), arm=(1.3, .2, .4), crate=(0, 0, .25), rifle=(1.5, 0, 1.2))
    def turned(e): q = Quaternion((0, 0, 1), e[2]) @ Quaternion((0, 1, 0), e[1]) @ Quaternion((1, 0, 0), e[0]); return '%f %f %f %f' % (q.x, q.y, q.z, q.w)
    def put(n, x, y, z, e): out.append(f'put {n} {n} {KIND[n]} {KG[n]} {x} {y} {z} {turned(e)}')
    def settled(n, x, y, yaw=0): put(n, x, y, .45, (*rest[n][:2], rest[n][2] + yaw)); out.append(f'fling {n} 0 0 0 -.1  .1 .05 0')
    # Dropped, each at an awkward angle: the head on its cheek, the crate on a corner, the rifle on its butt.
    out.append(f'take drop 3.6 {FPS}'); tilt = dict(head=(1.9, .5, 2.9), arm=(.5, 1.0, .5), crate=(.7, .55, .3), rifle=(.3, 1.15, .35)); spin = dict(head='-.1 2.5 1', arm='1 2.5 .5', crate='-.6 1.4 .3', rifle='.6 -1.2 .8')
    for i, n in enumerate(NAMES): put(n, LINE[n], 0, 1.35, tilt[n]); out.append(f'fling {n} {.12 + .1 * i} 0 0 0 {spin[n]}')
    # Kicked: the foot itself pushes, where it is in each moment. The first two seconds are not shown: things settle.
    step = 1 / 96; foot = lambda t, n: (lambda D, X: X[B['foot_r']] * .45 + X[B['ball_r']] * .55)(*kicker(man, t, n == 'crate'))
    for n in NAMES:
        out.append(f'take kick_{n} 4.2 {FPS}'); at = foot(.5, n); yaw = dict(arm=1.57, rifle=.4).get(n, 0)   # long things lie across his way
        ox, oy = [mid[n][0] - LINE[n], mid[n][1]] if mid else [0, 0]; ox, oy = ox * math.cos(yaw) - oy * math.sin(yaw), ox * math.sin(yaw) + oy * math.cos(yaw)
        settled(n, at[0] + dict(head=.24, arm=.3, crate=.42, rifle=.3)[n] - ox, at[1] + dict(head=.02, arm=-.05, crate=.03, rifle=-.12)[n] - oy, yaw)
        for k in range(int(.34 / step), int(.8 / step)):
            a, b = foot(k * step, n), foot((k + 1) * step, n); v = (b - a) / step; t = 2 + k * step
            out.append('push %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f 0 .14 .05 .11 4 420' % (t, t + step, a[0], a[1], max(0, a[2] - .07), *v))
    # Shot, one after the other, by a rifle off to the left.
    out.append(f'take shot 6.4 {FPS}')
    for i, n in enumerate(NAMES):
        settled(n, LINE[n], 0); t = 2.5 + .75 * i; b = aim(n, mid); a = (b[0] - 2.6, b[1] - 5.2, 1.5); d = [q - p for p, q in zip(a, b)]; e = [q + r * .06 for q, r in zip(b, d)]
        for burst in range(2 if n == 'crate' else 1): out.append('shot %.3f %f %f %f %f %f %f 18' % (t + burst * .16, *a, *e))
    # Driven into.
    out.append(f'take car 4.9 {FPS}'); side = dict(head=-.74, arm=-.74, crate=.1, rifle=.85)
    for n in NAMES: settled(n, LINE[n], side[n])
    kg = 1700
    for k in range(int(2.6 / step)):
        (x, v), t = car_at(k * step), 2 + k * step; go = f'{v} 0 0 0'
        if v < .05: break
        out.append(f'push {t} {t + step} {x} 0 .25 {go} 2.34 .88 1.3 {kg} {kg * 9.8}')
        for wx in (1.38, -1.32):
            for y in (.74, -.74): out.append(f'push {t} {t + step} {x + wx} {y} 0 {go} .3 .13 .6 {kg} {kg * 9.8}')
    open(T.WORK + '/script.txt', 'w').write('\n'.join(out) + '\n')


def aim(n, mid):
    """A little off the middle, so that a hit also turns the thing."""
    m = mid[n] if mid else (LINE[n], 0, .1); return (m[0] + dict(head=.03, arm=.05, crate=.14, rifle=0)[n], m[1], m[2] + dict(head=.03, arm=0, crate=.12, rifle=0)[n])


def run(data):
    r = subprocess.run([T.WORK + '/film_sim', data, T.WORK + '/script.txt', T.WORK + '/motion.txt'], capture_output=True, text=True); return r.stdout + r.stderr


def middles(said):
    M = motion(); mid = {}
    for l in said.splitlines():
        w = l.replace(',', ' ').split()
        if 'centre' in w: n = w[0].rstrip(':'); k = w.index('centre'); at, q = M['shot'][n][int(2.45 * FPS)][:2]; mid[n] = tuple(Vector(at) + Quaternion((q[3], q[0], q[1], q[2])) @ Vector([float(x) for x in w[k + 1:k + 4]]))
    json.dump(mid, open(T.WORK + '/mid.json', 'w')); return mid


def motion():
    """take -> name -> a pose for each frame."""
    M = {}; take = None
    for l in open(T.WORK + '/motion.txt'):
        w = l.split()
        if w[0] == 'take': take = M.setdefault(w[1], {n: [] for n in NAMES}); continue
        if w[0] in take: v = [float(x) for x in w[2:]]; take[w[0]].append((v[:3], v[3:7], v[7:10], v[10:13], v[13]))
    return M


CUTS = [('drop', 0, 3.4), ('kick_head', 2.05, 4.0), ('kick_arm', 2.05, 3.7), ('kick_crate', 2.05, 3.5), ('kick_rifle', 2.05, 3.7), ('shot', 2.2, 6.2), ('car', 2.25, 4.8)]


def frames(): return [(t, f) for t, a, b in CUTS for f in range(int(a * FPS), int(b * FPS))]


def camera(at, to, lens):
    c = bpy.context.scene.camera; c.location = at; c.data.lens = lens; c.rotation_euler = (Vector(to) - Vector(at)).to_track_quat('-Z', 'Y').to_euler(); c.data.dof.use_dof = True; c.data.dof.focus_distance = (Vector(to) - Vector(at)).length; c.data.dof.aperture_fstop = 4


class Set:
    def __init__(s):
        yard(); s.man = cast.who('man'); s.things = dict(head=head(cast.who('tallman')), arm=arm(cast.who('man')), crate=Model('wooden_crate_02'), rifle=Model('bolt_action_rifle_7_62'))
        s.fig = rend.Fig(s.man); s.car, s.wheels, s.R = car(); s.tracer = tube([(0, 0, 0), (0, 0, .9)], .004, plain('tracer', (1, .72, .3), glow=14, glass=True)); s.tracer.rotation_mode = 'QUATERNION'
        s.bits = []
        for i, col in enumerate(((.2, .012, .01), (.2, .012, .01), (.42, .29, .16), (.3, .28, .25))):
            m = plain(f'bit{i}', col, .5); q = []
            for k in range(16):
                bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=1, radius=1); o = bpy.context.object; o.data.materials.append(m); o.scale = (.004, .003, .012) if i == 2 else (.003,) * 3 if i == 3 else (.005, .004, .004); q.append(o)
            s.bits.append(q)
        c = bpy.data.objects.new('cam', bpy.data.cameras.new('cam')); link(c); bpy.context.scene.camera = c

    def show(s, take, f, M):
        t = f / FPS; one = take[5:] if take.startswith('kick_') else None
        for n in NAMES:
            on = one in (None, n); x = s.things[n]
            for o in x.o: o.hide_render = not on
            if on: x.pose(*M[take][n][min(f, len(M[take][n]) - 1)][:4])
        for o in s.fig.o: o.hide_render = one is None
        if one: s.fig.set(*kicker(s.man, t - 2, one == 'crate')); k = ease(M[take][one][min(f, len(M[take][one]) - 1)][0][0], [(.9, 0), (4.8, 2.5)]); camera((.75 + k, -4.5, 1.05), (.95 + k, 0, .82), 34)
        elif take == 'drop': camera((0, -5.1, 1.15), (0, 0, .52), 42)
        elif take == 'shot': camera((.3, -4.7, 1.15), (.12, .15, .22), 44)
        else: k = ease(t, [(2.35, 0), (3.5, 1)]); camera((.6 + 3.2 * k, -6.9, 1.45), (.4 + 4.0 * k, 0, .6), 33)
        x = car_at(max(0, t - 2))[0]; s.car.location = (x if take == 'car' else 60, 0, 0)
        for w in s.wheels: w.rotation_euler = (0, x / s.R, 0)
        s.tracer.location = (0, 0, -9)
        for i, n in enumerate(NAMES):
            hits = [2.5 + .75 * i + .16 * b for b in range(2 if n == 'crate' else 1)] if take == 'shot' else []
            hit = Vector(aim(n, s.mid)); way = Vector((2.6, 5.2, hit.z - 1.5)).normalized(); rng = np.random.default_rng(i)
            for h in hits:
                k = t - h
                if -1.01 / FPS <= k < 0: s.tracer.location = hit - way * 1.3; s.tracer.rotation_quaternion = way.to_track_quat('Z', 'Y')
            for o in s.bits[i]:
                v = Vector(rng.normal(0, .9, 3)) - way * 1.2 + Vector((0, 0, 1.6)); k = t - hits[0] if hits else -1; p = hit - way * .1 + v * k - Vector((0, 0, 4.9 * k * k)); o.location = p if k >= 0 and p.z > .004 else (0, 0, -9); o.rotation_euler = v * k * 9


def settings(w=832, h=468, samples=8):
    sc = bpy.context.scene; r = sc.render; r.engine = 'CYCLES'; sc.cycles.samples = samples; sc.cycles.use_denoising = True; sc.cycles.denoising_quality = 'BALANCED'; sc.cycles.denoising_prefilter = 'FAST'; sc.cycles.max_bounces = 3; sc.cycles.use_adaptive_sampling = True; r.use_persistent_data = True; r.resolution_x = w; r.resolution_y = h; r.resolution_percentage = 100
    r.image_settings.file_format = 'JPEG'; r.image_settings.quality = 93; sc.view_settings.view_transform = 'AgX'; sc.view_settings.look = 'AgX - Medium High Contrast'; r.threads_mode = 'FIXED'; r.threads = int(os.environ.get('LOOSE_THREADS', '2'))


if __name__ == '__main__':
    W = sys.argv[sys.argv.index('--') + 1:]
    bpy.ops.wm.read_factory_settings(use_empty=True); rend.sc = bpy.context.scene; S = Set()
    if W[0] == 'prep':
        data = os.path.join(HERE, '../../data'); script(S.things, S.man, None); said = run(data); script(S.things, S.man, middles(said)); print(run(data))
        W = ['shots'] + W[1:]
    S.mid = json.load(open(T.WORK + '/mid.json')); M = motion(); os.makedirs(T.WORK + '/fr', exist_ok=True)
    if W[0] == 'shots':
        settings(*[int(x) for x in os.environ.get('LOOSE_SIZE', '832 468 8').split()])
        for w in W[1:]:
            take, f = w.split(':'); S.show(take, int(f), M); rend.sc = bpy.context.scene; rend.shot(f'{T.WORK}/st_{take}_{int(f):03d}.jpg')
    else:
        settings(); i, n = int(W[1]), int(W[2]); rend.sc = bpy.context.scene
        for k, (take, f) in enumerate(frames()):
            p = f'{T.WORK}/fr/{k:04d}.jpg'
            if k % n == i and not os.path.exists(p): S.show(take, f, M); rend.shot(p)
