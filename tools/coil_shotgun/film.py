"""Frames for the show video: blender -b --python film.py -- <first> <last> [step]
Timeline and cue times live here; cut.py adds the sound."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import motion
from math import sin, cos, pi, exp
C = motion.clips(); W = os.environ.get('COIL_WORK', os.path.expanduser('~/work/'))
# (clip or None for idle, first frame, length)
PLAN = []; t = 0
for name, n in ((None, 15), ('Charge', 36), ('ChargeHold', 30), ('FireFull', 34), (None, 14), ('Charge', 36), ('Overcharge', 48), ('FireFull', 34), (None, 16), ('Reload', 72), (None, 12), ('Fire', 22), (None, 10), ('Fire', 22), (None, 20)): PLAN.append((name, t, n)); t += n
ACT = t; TURN = 90; END = ACT+TURN          # then a full turn on the spot


def state(f):
    "clip values and glow at a film frame, plus frames since the last shot"
    name, a, n = next(p for p in PLAN if p[1] <= f < p[1]+p[2]) if f < ACT else (None, 0, 1); c = C.get(name, {}); k = f-a
    if name in ('ChargeHold', 'Overcharge'): k %= 30
    g = {q: (motion.ease(c[q], k)[0] if q in c else v) for q, v in motion.IDLE.items()}
    if f >= ACT: g = {q: .55+.45*sin(2*pi*(f-ACT)/45-pi/2) if q != 'GlowCell' else .7 for q in g}
    s = [f-p[1] for p in PLAN if p[0] in ('Fire', 'FireFull') and 0 <= f-p[1] < 12]; full = any(p[0] == 'FireFull' and 0 <= f-p[1] < 12 for p in PLAN)
    return c, k, g, (s[0] if s else None), full


def camera(f):
    if f >= ACT: a = -pi/2+.62+2*pi*(f-ACT)/TURN; return (145+1500*cos(a), 1500*sin(a), 430), (145, 0, 80), 1240
    cell = 1/(1+exp(-(f-292)/4)) - 1/(1+exp(-(f-352)/5))          # drop to the cell for the reload
    p, q = (820, -1180, 330), (520, -900, 60); u, v = (215, 0, 95), (170, 0, 40); k = lambda a, b: tuple(x+(y-x)*cell for x, y in zip(a, b))
    return k(p, q), k(u, v), 1000-330*cell


def main():
    import bpy, bmesh, random, studio, rig
    from mathutils import Matrix, Vector
    a, b, *st = [int(x) for x in sys.argv[1:] if x.isdigit()]
    bpy.ops.wm.open_mainfile(filepath=W+'rigged.blend'); s = bpy.context.scene; r = bpy.data.objects['Gun_CoilShotgun_Rig']; studio.setup(10); s.cycles.max_bounces = 4
    r.animation_data_clear()
    # flash: a light at the muzzle and twelve bright pellet streaks; only for the video
    l = bpy.data.lights.new('flash', 'POINT'); l.color = (.35, .65, 1); l.shadow_soft_size = .03; lo = bpy.data.objects.new('flash', l); s.collection.objects.link(lo); lo.location = (.69, 0, .132)
    m = bpy.data.materials.new('streak'); m.use_nodes = True; p = m.node_tree.nodes['Principled BSDF']; p.inputs['Base Color'].default_value = (0, 0, 0, 1); p.inputs['Emission Color'].default_value = (.12, .5, 1, 1); streaks = []
    rnd = random.Random(12)
    for i in range(12):
        bm = bmesh.new(); bmesh.ops.create_icosphere(bm, subdivisions=2, radius=1); me = bpy.data.meshes.new('s'); bm.to_mesh(me); bm.free(); me.materials.append(m); o = bpy.data.objects.new('s', me); s.collection.objects.link(o)
        th = 2*pi*i/12+rnd.random()*.4; q = .05+.11*rnd.random(); d = Vector((1, q*cos(th), q*sin(th))).normalized(); streaks.append((o, d, rnd.uniform(.8, 1.2), Vector((.61, .02*cos(th), .132+.02*sin(th)))))
    for f in range(a, b+1, (st or [1])[0]):
        c, k, g, shot, full = state(f); rig.pose(r, c, k); kick = 0
        if shot is not None: kick = (1. if full else .5)*(shot/2 if shot < 2 else exp(-(shot-2)/2.6))
        r.location = (-.030*kick, 0, 0); r.rotation_euler = (0, -.05*kick, 0); studio.stage(g)
        e = {0: 1., 1: .8, 2: .3, 3: .08}.get(shot, 0)*(1 if full else .45); l.energy = 26*e
        for o, d, v, h in streaks:
            on = shot is not None and shot < 3; o.hide_render = not on
            if on: L = .06*v*(1.6 if full else 1); o.matrix_world = Matrix.Translation(h+d*(.02+.16*v*(shot+.35))) @ d.to_track_quat('X', 'Z').to_matrix().to_4x4() @ Matrix.Diagonal((L, .0022, .0022, 1))
        p.inputs['Emission Strength'].default_value = 30*e
        cp, ct, w = camera(f); studio.shot(W+f'film/{f:04d}.png', cp, ct, w, (1280, 720), scale=.75)


if __name__ == '__main__': main()
