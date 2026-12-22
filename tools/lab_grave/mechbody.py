"""Machine bodies grown in a vat (sneed 2026-12-22: "in liquid with assemblers, like organisms"). grow(kind, stage):
kind Light, Medium (two legs, curled up like something unborn) or Heavy (a curled grub of plated segments on short legs);
stage 1 a core on a stub of spine, 2 the skeleton, 3 muscle with the first plates, 4 finished, 0 the finished body out of the
vat on its carrying cradle (the item). In the vat the origin is the middle of the liquid's floor; the liquid is a cylinder
0.33 m in radius and 1.2 m high."""
import math
import random

from lab import (AX, Matrix, R, T, Vector, arc_plate, assembler, bezier_web, box, bundle, curve, cyl, frame, lathe, model, patches,
                 strand, tube)
from family import eye, joint, limb

SIZE = {1: 0.52, 2: 0.78, 3: 0.94, 4: 1.0, 0: 1.0}
# Light and Medium: the pose, full grown.
POSE = {
    "Light": dict(k=1.0, spine=[(-.03, 0, .33), (-.10, 0, .45), (-.135, 0, .58), (-.12, 0, .71), (-.055, 0, .82), (.015, 0, .885)], head=(.085, 0, .915), hr=.062,
                  hip=(-.01, .062, .33), knee=(.185, .092, .57), ankle=(.055, .082, .17), toe=(.15, .085, .05), sh=(-.055, .125, .765), elbow=(.005, .185, .52), wrist=(.17, .075, .70), chest=(.088, .100), belly=.052),
    "Medium": dict(k=1.28, spine=[(-.02, 0, .32), (-.09, 0, .43), (-.125, 0, .57), (-.115, 0, .72), (-.05, 0, .85), (.02, 0, .915)], head=(.095, 0, .94), hr=.078,
                   hip=(-.005, .080, .32), knee=(.175, .115, .56), ankle=(.045, .105, .17), toe=(.15, .11, .045), sh=(-.045, .160, .79), elbow=(.015, .215, .52), wrist=(.175, .09, .69), chest=(.108, .130), belly=.070),
}


def vertebra(p, m, r, mat="bone"):
    p.add(lathe([(0, -r * .55), (r * .8, -r * .55), (r * .92, -r * .35), (r * .74, 0), (r * .92, r * .35), (r * .8, r * .55), (0, r * .55)], 16), m, mat)
    p.add(box((r * 1.5, r * .34, r * .6), r * .1, 1, (.5, .7)), m @ T(r * 1.25, 0, -r * .15) @ R("y", 62), mat)
    for s in (-1, 1):
        p.add(box((r * .4, r * 1.0, r * .32), r * .08, 1), m @ T(r * .35, s * r * 1.05, 0) @ R("x", s * -18), mat)


def core(p, at, r):
    """The machine's heart: a lit capsule in a cage of steel and ceramic."""
    m = T(*at)
    p.add(lathe([(0, -r * 1.25), (r * .4, -r * 1.15), (r * .72, -r * .7), (r * .8, 0), (r * .72, r * .7), (r * .4, r * 1.15), (0, r * 1.25)], 22), m, "core")
    for k in range(6):
        a = 60 * k
        p.add(tube([(r * .2, 0, r * 1.32), (r * .78, 0, r * .95), (r * 1.0, 0, 0), (r * .78, 0, -r * .95), (r * .2, 0, -r * 1.32)], r * .11, 6, 5), m @ R("z", a), "gun")
    for z in (-1.2, 1.2):
        p.add(cyl(r * .5, r * .34, r * .05, 18), m @ T(0, 0, z * r), "steel")
    p.add(lathe([(r * .98, -r * .12), (r * 1.12, -r * .1), (r * 1.12, r * .1), (r * .98, r * .12), (r * .98, -r * .12)], 22), m, "steel")


def foot(p, a, toe, r, full):
    a, toe = Vector(a), Vector(toe)
    for s in (-1, 0, 1):
        t = toe + Vector((0 if s == 0 else -.018, s * r * 1.3, 0))
        k = a.lerp(t, .55) + Vector((.012, 0, .012))
        p.add(strand([(*a, r * .62), (*k, r * .56), (*t, r * .24)], 8, 4), None, "bone", sym=True)
        if full:
            p.add(box((r * 1.5, r * .95, r * .55), r * .16, 2, (.75, .7)), frame(k.lerp(t, .45), t - k, (0, 0, 1)) @ R("y", 90) @ T(0, 0, r * .42), "carapace", sym=True)


def hand(p, w, r, seed=3):
    w = Vector(w)
    for k, (dy, dz) in enumerate(((-.012, .055), (.004, .062), (.02, .052))):
        t = w + Vector((.045, dy - .02, dz))
        m = w.lerp(t, .5) + Vector((.02, 0, .004))
        p.add(strand([(*w, r * .55), (*m, r * .42), (*t, r * .16)], 7, 4), None, "bone", sym=True)
        p.add(lathe([(0, -r * .4), (r * .5, -r * .4), (r * .5, r * .4), (0, r * .4)], 10), T(*m) @ AX["y"], "gun", sym=True)


def two_legs(M, kind, stage):
    q, g = POSE[kind], random.Random(5)
    p = M.part("Body")
    s, k = SIZE[stage], q["k"]
    mid = Vector((0, 0, .60))
    P = lambda v: tuple(mid + (Vector(v) - mid) * s)
    full = stage in (0, 4)
    flesh = {1: 0.0, 2: 0.35, 3: 1.0, 4: 1.0, 0: 1.0}[stage]
    grown = {1: 0, 2: 0, 3: .66, 4: 1, 0: 1}[stage]
    r = .0165 * k * s
    line = curve([P(v) for v in q["spine"]], 4)
    n = len(line)
    back = []
    for i, c in enumerate(line):
        d = Vector(line[min(i + 1, n - 1)]) - Vector(line[max(i - 1, 0)])
        back.append(frame(c, d, (-1, 0, .1)))
    if stage == 1:  # a core on a stub of spine, buds where limbs will be, threads hanging from it
        for i in range(8, n):
            vertebra(p, back[i], r * (1.25 if i % 2 else 1.05))
        for i in range(4, 8):
            p.add(lathe([(0, -r * .4), (r * .5, -r * .3), (r * .5, r * .3), (0, r * .4)], 10), back[i], "sinew")
    else:
        for i in range(n):
            vertebra(p, back[i], r)
    ch = Vector(P((-.045 if kind == "Light" else -.03, 0, .70)))
    core(p, ch, .034 * k * (.95 if stage > 1 else .8))
    # nerves down the spine: a loom of cables
    for j in range(5 if stage > 1 else 3):
        o = (j - 2) * r * .55
        p.add(tube([m @ Vector((r * 1.0 + r * .25 * math.sin(i + j), o, 0)) for i, m in list(enumerate(back))[(0 if stage > 1 else 8)::2]], r * .17, 6, 3), None, ("cable", "sinew", "brass")[j % 3])
    HR = q["hr"] * s
    hd = Vector(P(q["head"]))
    look = (hd - Vector(line[-1])).normalized() * .4 + Vector((.75, 0, -.55))
    H = frame(hd, look, (0, 0, 1))  # z looks out, x up
    if stage == 1:
        p.add(lathe([(0, -HR * .7), (HR * .5, -HR * .5), (HR * .62, 0), (HR * .45, HR * .5), (0, HR * .62)], 18), H, "sinew")
        eye(p, H @ T(0, 0, HR * .5), HR * .30, "glass")
        for a, b, w in ((q["sh"], q["elbow"], .30), (q["hip"], q["knee"], .36)):  # limb buds
            a, b = Vector(P(a)), Vector(P(b))
            e = a.lerp(b, w)
            c = a * .75 + ch * .25
            p.add(strand([(*c, r * .7), (*a, r * 1.1), (*a.lerp(e, .6), r * .8), (*e, r * .2)], 9, 4), None, "sinew", sym=True)
            for u in range(3):
                t = e + Vector((g.uniform(-.02, .05), g.uniform(0, .03), g.uniform(-.09, -.02)))
                p.add(tube([e, e.lerp(t, .5) + Vector((.01, .006, 0)), t], .0011, 5, 4), None, "silk", sym=True)
        for u in range(11):
            c = Vector(line[g.randrange(3, 10)])
            t = c + Vector((g.uniform(-.05, .06), g.uniform(-.05, .05), g.uniform(-.28, -.08)))
            p.add(tube([c, c.lerp(t, .5) + Vector((g.uniform(-.03, .03), g.uniform(-.03, .03), 0)), t], g.uniform(.0008, .0022), 5, 5), None, g.choice(("silk", "sinew", "muscle")))
        for a in range(3):
            p.add(tube([ch + Vector((.0, .01 * (a - 1), .04)), ch + Vector((.05, .03 * (a - 1), .08)), hd + Vector((-.01, .015 * (a - 1), -HR * .5))], .003, 6, 5), None, "sinew")
        return p
    # skull: a ceramic shell with the eye still dark, jaw rams, a neck of cables
    p.add(lathe([(0, -HR * .95), (HR * .55, -HR * .85), (HR * .92, -HR * .4), (HR, HR * .1), (HR * .86, HR * .55), (HR * .6, HR * .72), (HR * .52, HR * .66), (0, HR * .55)], 26), H @ Matrix.Diagonal((1.0, .82, 1.15, 1)), "bone" if stage < 4 and stage else "frame")
    eye(p, H @ T(HR * .05, 0, HR * .86), HR * .40, "glass")
    for y in (-1, 1):
        eye(p, H @ T(-HR * .30, y * HR * .50, HR * .62), HR * .13, "glass")
        p.add(tube([H @ Vector((-HR * .3, y * HR * .5, -HR * .7)), Vector(line[-2]) + Vector((.02, y * .03 * k, 0)), Vector(line[-4]) + Vector((0, y * .035 * k, 0))], r * .34, 7, 5, .006), None, "rubber")
    if grown:
        p.add(arc_plate(HR * 1.10, HR * .94, HR * 1.9, -78, 78, .005, .16, grown, 21, 18, 12, crest=.007), H @ T(-HR * .02, 0, -HR * .1), "carapace")
        if full:
            p.add(arc_plate(HR * 1.05, HR * .92, HR * .9, 118, 242, .005, .1, 1, 22, 12, 6), H @ T(0, 0, HR * .1), "carapace")
    # ribs and breastbone
    cx, cy = q["chest"][0] * s, q["chest"][1] * s
    ribs = []
    for j, i in enumerate(range(9, 18)):
        if i >= n:
            break
        m = back[i]
        w = math.sin(math.pi * (j + 1.6) / 10.5)
        for y in (-1, 1):
            pts = [m @ Vector((-cx * 2.0 * w * (1 - math.cos(a)) / 2 + .004, y * cy * w * math.sin(a) * 1.02, -.030 * s * math.sin(a / 2) * a / 2)) for a in (0.12, .5, 1.0, 1.55, 2.1, 2.6)]
            ribs.append(pts)
            p.add(strand([(*v, r * u) for v, u in zip(pts, (.42, .40, .36, .33, .29, .22))], 7, 4), None, "bone")
    st = [ribs[i][-1] * .5 + ribs[i + 1][-1] * .5 for i in range(0, len(ribs) - 1, 2)]
    p.add(strand([(*(v + Vector((.004, 0, 0))), r * .55) for v in st], 8, 4, squash=1.5), None, "bone")
    hip, knee, ank, toe = [P(q[v]) for v in ("hip", "knee", "ankle", "toe")]
    sh, elb, wr = [P(q[v]) for v in ("sh", "elbow", "wrist")]
    # pelvis and collar
    p.add(strand([(*hip, r * 1.05), (hip[0] - .02 * s, hip[1] * .55, hip[2] + .026 * s, r * 1.25), (hip[0] - .015 * s, 0, hip[2] + .008 * s, r * 1.35)], 9, 5), None, "bone", sym=True)
    p.add(strand([(*sh, r * .9), (sh[0] - .012, sh[1] * .5, sh[2] + .024 * s, r * .8), (line[-4][0], 0, line[-4][2], r * .8)], 9, 5), None, "bone", sym=True)
    # limbs: ceramic long bones, turned joints, muscle over them, plates over that
    for a, b, w in ((hip, knee, 1.0), (knee, ank, .84), (sh, elb, .84), (elb, wr, .72)):
        a, b = Vector(a), Vector(b)
        p.add(strand([(*a, r * w * 1.15), (*a.lerp(b, .12), r * w * .82), (*a.lerp(b, .5), r * w * .62), (*a.lerp(b, .88), r * w * .8), (*b, r * w * 1.1)], 10, 5), None, "bone", sym=True)
        if stage == 2:  # the lattice the next layer will be laid on
            d = (b - a).normalized()
            o = d.orthogonal().normalized()
            for t in range(3):
                pts = [a.lerp(b, .1 + .8 * i / 14) + Matrix.Rotation(i * 1.0 + t * 2.1, 3, d) @ o * r * w * (1.5 + .3 * math.sin(i)) for i in range(15)]
                p.add(tube(pts, .0010, 4, 2), None, "silk", sym=True)
    for at, w in ((hip, 1.45), (knee, 1.3), (ank, 1.0), (sh, 1.4), (elb, 1.1), (wr, .8)):
        joint(p, at, r * w, r * w * 1.9, sym=True, bolts=4)
    foot(p, ank, toe, r, full)
    hand(p, wr, r)
    kk = k * s
    for a, b, rr, c, seed, bow in ((hip, knee, .026, 6, 1, (0, 0, -.006)), (hip, knee, .020, 4, 2, (.0, .0, .020)), (knee, ank, .020, 5, 3, (-.018, 0, .004)), (knee, ank, .011, 3, 4, (.014, 0, 0)), (sh, elb, .020, 5, 5, (.008, 0, 0)),
                                   (sh, elb, .014, 3, 6, (-.012, .004, 0)), (elb, wr, .015, 5, 7, (.0, .006, -.006))):
        bundle(p, a, b, rr * kk, c, seed, sym=True, share=flesh, bow=bow)
    for i, j, rr, y in ((1, 8, .017, .30), (5, 14, .018, .34), (9, 17, .015, .30)):  # along the back
        a, b = back[i] @ Vector((-.002, r * 1.7, 0)), back[j] @ Vector((-.002, r * 1.9, 0))
        m = back[(i + j) // 2] @ Vector((.004, r * 2.2, 0)) - (a + b) / 2
        bundle(p, a, b, rr * kk, 4, 11 + i, sym=True, share=flesh, bow=m)
    bundle(p, sh, line[12][:3], .020 * kk, 5, 17, sym=True, share=flesh)
    bundle(p, sh, st[1], .021 * kk, 5, 18, sym=True, share=flesh, bow=(.018, .01, 0))
    if flesh >= 1:  # belly and flanks, so nothing shows through
        c0, c1 = Vector(line[3]), Vector(st[0])
        for y in (-1.5, -.5, .5, 1.5):
            a = Vector(hip) * Vector((1, 0, 1)) + Vector((.012, y * .020 * kk, .0))
            bundle(p, a, c1 + Vector((-.004, y * .022 * kk, 0)), .013 * kk, 3, 30 + int(y * 2), bow=(.012, 0, 0))
        bl = q["belly"] * s
        p.add(strand([(*(Vector(line[1]) + Vector((.03, 0, 0)) * s), bl * .8), (*(Vector(line[5]) + Vector((.05, 0, 0)) * s), bl), (*(Vector(line[9]) + Vector((.06, 0, 0)) * s), bl * 1.05), (*(Vector(line[13]) + Vector((.05, 0, 0)) * s), bl * .9), (*(Vector(line[17]) + Vector((.02, 0, 0)) * s), bl * .4)], 16, 5), None, "rubber")
    if grown:
        for u, i in enumerate(range(2, 19, 2)):  # overlapping plates down the back
            w = [.62, .70, .80, .92, 1.0, 1.05, 1.0, .84, .6][u]
            p.add(arc_plate(.036 * kk, cy * .92 * w, .072 * s, -72, 72, .0065, .10, grown + (.12 if u > 3 and not full else 0), 40 + u, 18, 8, crest=.010 * kk, lip=.12), back[i] @ T(-.010, 0, 0) @ R("y", -9), "carapace")
        if full:
            f = frame(st[4] + Vector((-.040 * kk, 0, 0)), st[6] - st[2], (1, 0, 0))
            for a0, a1 in ((5, 82), (-82, -5)):
                p.add(arc_plate(.056 * kk, cy * .95, .150 * s, a0, a1, .007, .10, 1, 60, 12, 10), f, "carapace")
            for u, i in enumerate((3, 6, 9)):  # belly bands
                c = Vector(line[i]) + Vector((.045, 0, 0)) * s
                p.add(arc_plate(bl * 1.12, bl * 1.25, .060 * s, -75, 75, .005, .10, 1, 63 + u, 14, 6), frame(c, Vector(line[i + 1]) - Vector(line[i - 1]), (1, 0, 0)), "carapace")
        for a, b, out, w, h, e, seed in ((hip, knee, (.1, .9, .5), .040, .62, .5, 71), (knee, ank, (.9, .35, .3), .034, .60, .45, 72), (sh, elb, (-.4, 1, .1), .034, .60, .45, 73), (elb, wr, (-.1, .9, -.6), .029, .62, .5, 74)):
            a, b = Vector(a), Vector(b)
            d = b - a
            p.add(arc_plate(w * kk, w * kk * .95, d.length * h, -88, 88, .0055, .12, grown, seed, 14, 12, crest=.004), frame(a.lerp(b, e), d, out), "carapace", sym=True)
        if stage != 3:
            p.add(arc_plate(.046 * kk, .042 * kk, .070 * kk, -100, 100, .007, .25, grown, 75, 16, 9), frame(Vector(sh) + Vector((0, .002, .006)), (0, .55, -1), (-.2, 1, .5)), "carapace", sym=True)
            p.add(arc_plate(.030 * kk, .028 * kk, .050 * kk, -90, 90, .006, .3, 1, 76, 12, 8), frame(knee, (.5, 0, 1), (1, .1, -.2)), "carapace", sym=True)
    if kind == "Medium" and stage != 2:  # a heavier back: two power cells growing between the shoulder plates
        for y in (-1, 1):
            m = back[13] @ T(.052 * s, y * .046 * s, 0)
            p.add(lathe([(0, -.055 * s), (.015 * s, -.055 * s), (.020 * s, -.046 * s), (.020 * s, .046 * s), (.015 * s, .055 * s), (0, .055 * s)], 18), m, "gun")
            for z in (-.03, 0, .03):
                p.add(lathe([(.020 * s, -.004), (.0225 * s, -.003), (.0225 * s, .003), (.020 * s, .004), (.020 * s, -.004)], 18), m @ T(0, 0, z * s), "steel")
    return p


def grub(M, stage):
    """The heavy body: ten segments curled nose to tail, three pairs of folded legs, one broad head."""
    p, g = M.part("Body"), random.Random(9)
    s = SIZE[stage]
    full, grown = stage in (0, 4), {1: 0, 2: 0, 3: .7, 4: 1, 0: 1}[stage]
    mid = Vector((0, 0, .60))
    P = lambda v: mid + (Vector(v) - mid) * s
    pts = [(.135, 0, .235), (.03, 0, .165), (-.075, 0, .235), (-.125, 0, .37), (-.14, 0, .53), (-.13, 0, .69), (-.085, 0, .84), (.005, 0, .945)]
    line = curve([P(v) for v in pts], 3)
    n = len(line)  # 22
    if stage == 1:
        line = line[8:]
        n = len(line)
    back = []
    for i, c in enumerate(line):
        d = Vector(line[min(i + 1, n - 1)]) - Vector(line[max(i - 1, 0)])
        out = Vector(c) - P((.10, 0, .56))
        back.append(frame(c, d, out))
    w = lambda i: (.55 + .45 * math.sin(math.pi * min(1, (i + 3) / (n + 2)) ** .8)) if n > 15 else (.55 + .3 * i / n)
    r = .026 * s
    for i in range(0, n):
        if stage > 1 or i % 2 == 0:
            vertebra(p, back[i] @ T(.03 * s, 0, 0), r * (.9 if stage > 1 else .75) * (.7 + .3 * w(i)))
    hearts = (7, 12, 16) if stage > 1 else (6, 10)
    for i in hearts:
        core(p, back[i] @ Vector((-.045 * s, 0, 0)), .036 * s * (1 if stage > 1 else .9))
    for j in range(7):
        o = (j - 3) * r * .5
        p.add(tube([m @ Vector((-.004 + .006 * math.sin(i * .8 + j), o, 0)) for i, m in list(enumerate(back))[::2]], r * .16, 6, 4), None, ("cable", "brass", "sinew")[j % 3])
    hd = P((.095, 0, .985))
    H = frame(hd, (.72, 0, -.62), (.3, 0, 1))
    HR = .098 * s
    if stage == 1:
        p.add(lathe([(0, -HR * .6), (HR * .5, -HR * .5), (HR * .7, 0), (HR * .5, HR * .4), (0, HR * .5)], 20), H, "sinew")
        for y in (-1, 1):
            eye(p, H @ T(0, y * HR * .3, HR * .4), HR * .16, "glass")
        for i in range(2, n, 2):
            for y in (-1, 1):
                a = back[i] @ Vector((-.02, y * .03, 0))
                e = a + Vector((.055, y * .035, -.02))
                p.add(strand([(*a, .010), (*a.lerp(e, .6), .008), (*e, .002)], 8, 4), None, "sinew")
        for u in range(16):
            c = Vector(line[g.randrange(0, 7)])
            t = c + Vector((g.uniform(-.04, .09), g.uniform(-.07, .07), g.uniform(-.26, -.06)))
            p.add(tube([c, c.lerp(t, .5) + Vector((g.uniform(-.03, .03), g.uniform(-.03, .03), 0)), t], g.uniform(.0009, .0026), 5, 5), None, g.choice(("silk", "sinew", "muscle")))
        return p
    ry = lambda i: .150 * s * w(i)
    rx = lambda i: .100 * s * w(i)
    for i in range(1, n - 1):  # hoops
        for y in (-1, 1):
            q = [back[i] @ Vector((.035 * s - rx(i) * 1.55 * (1 - math.cos(a)) / 2 * 1.2, y * ry(i) * .92 * math.sin(a), 0)) for a in (.15, .6, 1.1, 1.6, 2.1, 2.6)]
            p.add(strand([(*v, r * u) for v, u in zip(q, (.36, .36, .34, .3, .26, .2))], 7, 3), None, "bone")
    if stage == 2:
        for t in range(8):
            a = math.pi * (t + .5) / 4
            p.add(tube([back[i] @ Vector((-.03 * s + rx(i) * .9 * math.cos(a + i * .22), ry(i) * .95 * math.sin(a + i * .22), 0)) for i in range(1, n - 1)], .0013, 5, 2), None, "silk")
    flesh = .4 if stage == 2 else 1
    for u in range(12):  # long muscles, segment to segment, all round
        if u >= 12 * flesh:
            break
        a = 2 * math.pi * ((u * 5) % 12 + .5) / 12
        for i in range(1, n - 4, 3):
            v = [back[j] @ Vector((-.03 * s + rx(j) * .82 * math.cos(a), ry(j) * .84 * math.sin(a), 0)) for j in (i, i + 3)]
            bundle(p, v[0], v[1], .016 * s, 3, u * 31 + i)
    if flesh >= 1:
        p.add(strand([(*(back[i] @ Vector((-.03 * s, 0, 0))), (rx(i) + ry(i)) * .33) for i in range(1, n - 1, 2)], 16, 3), None, "rubber")
    p.add(lathe([(0, -HR * .8), (HR * .6, -HR * .72), (HR * .95, -HR * .25), (HR, HR * .15), (HR * .8, HR * .5), (HR * .7, HR * .46), (0, HR * .4)], 28), H @ Matrix.Diagonal((.78, 1.12, 1, 1)), "bone" if not full else "frame")
    for y, x, e in ((-.52, .12, .22), (.52, .12, .22), (0, .22, .30), (-.25, -.28, .13), (.25, -.28, .13)):
        eye(p, H @ T(x * HR, y * HR, HR * .52), HR * e, "glass")
    # legs: six, folded in against the belly
    for i, (dx, dz) in zip((6, 10, 14), ((.02, -.03), (.05, -.01), (.06, .03))):
        a = back[i] @ Vector((-.045 * s, ry(i) * .80, 0))
        b = a + Vector((.095 + dx, .030, .055 + dz)) * s
        c = b + Vector((.045, -.075, -.095)) * s
        for q0, q1, u in ((a, b, 1), (b, c, .8)):
            p.add(strand([(*q0, r * .62 * u), (*q0.lerp(q1, .5), r * .40 * u), (*q1, r * .55 * u)], 9, 5), None, "bone", sym=True)
            bundle(p, q0, q1, .019 * s * u, 5, i * 7, sym=True, share=flesh)
        joint(p, a, r * .95, r * 1.8, sym=True, bolts=4)
        joint(p, b, r * .75, r * 1.5, sym=True, bolts=4)
        for e in (-1, 0, 1):
            t = c + Vector((.03, e * .016 - .012, -.040)) * s
            p.add(strand([(*c, r * .42), (*(c.lerp(t, .5) + Vector((.010, 0, 0))), r * .34), (*t, r * .10)], 7, 3), None, "bone", sym=True)
        if grown:
            for q0, q1, u, o in ((a, b, .030, (-.2, 1, -.4)), (b, c, .025, (1, .5, .3))):
                p.add(arc_plate(u * s, u * s, (q1 - q0).length * .66, -85, 85, .006, .14, grown, 90 + i, 14, 10, crest=.004), frame(q0.lerp(q1, .5), q1 - q0, o), "carapace", sym=True)
    if grown:
        for u, i in enumerate(range(1, n - 1, 2)):
            p.add(arc_plate(rx(i) * 1.05, ry(i) * 1.05, .098 * s, -98, 98, .009, .07, grown + (.1 if 3 < u < 8 and not full else 0), 100 + u, 24, 8, crest=.012 * s, lip=.10), back[i] @ T(-.028 * s, 0, 0) @ R("y", -8), "carapace")
            if full:
                for y in (-1, 1):
                    p.add(lathe([(0, -.004), (.011, -.004), (.011, .003), (.007, .006), (.005, .001), (0, .001)], 14), back[i] @ T(-.028 * s, 0, 0) @ R("z", y * 58) @ T((rx(i) * .5 + ry(i) * .5) * 1.10, 0, 0) @ AX["x"], "gun")
        c0 = back[1] @ T(-.03 * s, 0, 0)  # the tail's end closes in a cone
        p.add(lathe([(0, -.075 * s), (.03 * s, -.066 * s), (.062 * s, -.036 * s), (.080 * s, .012 * s), (.072 * s, .012 * s), (0, -.02 * s)], 22), c0 @ Matrix.Diagonal((1, 1.25, 1, 1)), "carapace" if full else "bone")
        if full:
            for u, i in enumerate(range(3, n - 3, 2)):  # small plates between the legs
                p.add(arc_plate(rx(i) * .92, ry(i) * .62, .074 * s, 128, 232, .006, .06, 1, 150 + u, 12, 6), back[i] @ T(-.030 * s, 0, 0), "carapace")
        p.add(arc_plate(HR * .92, HR * 1.24, HR * 1.35, -92, 92, .009, .16, grown + (.1 if not full else 0), 130, 24, 10, crest=.012), H @ T(0, 0, -HR * .12), "carapace")
        if full:
            p.add(arc_plate(HR * .86, HR * 1.16, HR * .7, 125, 235, .008, .1, 1, 131, 14, 6), H @ T(0, 0, HR * .05), "carapace")
    return p


def surface(p, n, seed, lo=(-9, -9, -9), need=.35):
    """Places on what has been built so far, facing out: where assemblers sit."""
    g = random.Random(seed)
    p.bm.faces.ensure_lookup_table()
    out, tries = [], 0
    while len(out) < n and tries < 20000:
        tries += 1
        f = p.bm.faces[g.randrange(len(p.bm.faces))]
        c = f.calc_center_median()
        if f.calc_area() < 6e-6 or math.hypot(c.x, c.y) < .05 or f.normal.dot(Vector((c.x, c.y, 0)).normalized()) < need or any((c - q).length < .045 for q, _ in out):
            continue
        out.append((c.copy(), f.normal.copy()))
    return out


def tank(M, p, stage, spots):
    """What the vat holds the body with: feed hoses from the lid, a rail with two needle arms at work, and the assemblers."""
    q = M.part("Rig")
    top = 1.185
    q.add(lathe([(.262, -.008), (.284, -.008), (.284, .008), (.262, .008), (.262, -.008)], 48), T(0, 0, top), "steel")
    for k in range(12):
        a = math.radians(30 * k)
        q.bolt(T(.273 * math.cos(a), .273 * math.sin(a), top - .009) @ R("x", 180), .005, .005)
    c = Vector((-.07, 0, .72 if stage > 1 else .66))
    for k, (dx, dy, r) in enumerate(((-.10, .05, .011), (-.12, -.04, .008), (-.05, -.09, .006), (-.03, .10, .006))):
        e = c + Vector((-.03, dy * .4, .03 * k))
        q.add(tube([(dx * 1.4, dy * 1.5, top + .02), (dx * 1.7, dy * 1.6, top - .10), (dx * 1.25 - .04, dy * 1.3, e.z + .12), e], r, 10, 8, .009 if k < 2 else 0), None, ("rubber", "rubber", "cable", "sinew")[k])
        q.add(lathe([(0, -.012), (r * 1.5, -.012), (r * 1.5, .012), (r * 1.2, .016), (0, .016)], 14), T(dx * 1.4, dy * 1.5, top), "steel")
    arms = {1: 2, 2: 2, 3: 2, 4: 0}[stage]
    for k in range(arms):
        a = math.radians((35, -125)[k])
        base = Vector((.268 * math.cos(a), .268 * math.sin(a), top - .02))
        tip, nn = spots[k]
        el = base.lerp(tip, .5) + Vector((.05 * math.cos(a), .05 * math.sin(a), .02))
        L = math.hypot(el.x, el.y)
        el = Vector((el.x * min(1, .27 / L), el.y * min(1, .27 / L), el.z))
        hold = tip + nn * .035
        q.add(box((.03, .026, .03), .004, 2), T(*base) @ R("z", math.degrees(a)), "gun")
        for u, v, r0, r1 in ((base, el, .0075, .006), (el, hold, .006, .0036)):
            q.add(strand([(*u, r0), (*u.lerp(v, .5), (r0 + r1) / 2), (*v, r1)], 10, 3), None, "alloy")
            q.add(tube([u, u.lerp(v, .5) + Vector((0, 0, .012)), v], .0016, 5, 5), None, "cable")
        for u in (base, el):
            q.add(cyl(.0105, .022, .002, 16), T(*u) @ AX["y"], "steel")
        q.add(strand([(*hold, .0036), (*tip.lerp(hold, .4), .0014), (*tip, .0005)], 8, 3), None, "chrome")
    for i, (c, nrm) in enumerate(spots[2:]):
        m = nrm.to_track_quat("Z", "X").to_matrix().to_4x4()
        m.translation = c
        assembler(q, m @ R("z", 47 * i), .0135, i)
        if i % 3 == 0:  # the thread it came down on
            t = Vector((c.x * 1.25, c.y * 1.25, top))
            q.add(tube([c + nrm * .008, (c + t) / 2 + Vector((.01, .006, 0)), t], .0007, 4, 6), None, "silk")


def cradle(M, p, kind):
    """The finished body as an item: on its back in a steel carrying cradle with webbing straps, 1 m long."""
    lay = T(-.60 if kind != "Heavy" else -.58, 0, {"Light": .215, "Medium": .225, "Heavy": .235}[kind]) @ R("y", 90)
    import bmesh as B
    B.ops.transform(p.bm, matrix=lay @ R("z", 180), verts=p.bm.verts)
    q = M.part("Cradle")
    hw, hl = {"Light": .20, "Medium": .235, "Heavy": .22}[kind], .47
    for y in (-1, 1):
        q.add(tube([(-hl, y * hw * .9, .035), (-hl * .9, y * hw, .035), (hl * .9, y * hw, .035), (hl, y * hw * .9, .035)], .013, 12, 5), None, "frame")
        q.add(tube([(-hl * .55, y * hw, .035), (-hl * .5, y * (hw + .012), .15), (0, y * (hw + .018), .165), (hl * .5, y * (hw + .012), .15), (hl * .55, y * hw, .035)], .009, 10, 6), None, "steel")
        q.add(tube([(-.07, y * (hw + .018), .165), (.07, y * (hw + .018), .165)], .0135, 12, 3), None, "rubber")
        for x in (-.40, .40):
            q.add(box((.07, .05, .026), .005, 2), T(x, y * hw, .013), "rubber")
            q.add(box((.05, .034, .012), .003, 2), T(x, y * hw, .050), "gun")
            q.bolt(T(x, y * hw, .058), .006, .006)
    for x in (-.40, -.20, 0, .20, .40):
        q.add(tube([(x, -hw, .035), (x, -hw * .5, .030), (x, hw * .5, .030), (x, hw, .035)], .009, 10, 5), None, "frame")
        q.add(box((.075, hw * 1.1, .020), .007, 2), T(x, 0, .046), "rubber")
    q.bm.verts.ensure_lookup_table()
    pts = [v.co.copy() for v in p.bm.verts]
    for x in (-.24, .20):  # straps: over the highest points of the body at that place
        prof = []
        for k in range(17):
            y = -hw + 2 * hw * k / 16
            zz = [v.z for v in pts if abs(v.x - x) < .022 and abs(v.y - y) < .022]
            prof.append([y, max(zz) + .004 if zz else .05])
        prof[0][1] = prof[-1][1] = .045
        for _ in range(60):  # a strap is taut: it never dips below the line between its neighbours
            for k in range(1, 16):
                prof[k][1] = max(prof[k][1], (prof[k - 1][1] + prof[k + 1][1]) / 2)
        for a, b in zip(prof, prof[1:]):
            d = Vector((0, b[0] - a[0], b[1] - a[1]))
            q.add(box((.034, .0032, d.length * 1.06), .0008, 1), frame(((x), (a[0] + b[0]) / 2, (a[1] + b[1]) / 2), d, (1, 0, 0)), "fabric")
        k = 5
        d = Vector((0, prof[k + 1][0] - prof[k][0], prof[k + 1][1] - prof[k][1]))
        q.add(box((.048, .007, .040), .002, 2), frame((x, (prof[k][0] + prof[k + 1][0]) / 2, (prof[k][1] + prof[k + 1][1]) / 2 + .002), d, (1, 0, 0)), "steel")
    q.add(box((.10, .004, .055), .001, 1), T(-.02, -(hw + .034), .13) @ R("x", 8), "plank")


def grow(kind, stage):
    name = f"MechBody{kind}" if stage == 0 else f"VatBody_{kind}_{stage}"
    pal = {"soil": (46, 42, 32), "fabric": dict(kit_fabric(), tint=(86, 78, 58))}
    M = model(name, dirt=.22 if stage else .34, chips=-.35 if stage else -.12, palette=pal)
    p = grub(M, stage) if kind == "Heavy" else two_legs(M, kind, stage)
    if stage:
        n = {1: 12, 2: 22, 3: 16, 4: 6}[stage]
        spots = surface(p, n + 2, stage * 7 + len(kind))
        tank(M, p, stage, spots)
    else:
        cradle(M, p, kind)
    big = 1.6  # make.py paints these that much enlarged
    M.soft = [("carapace", "carapace2", patches(.10 * big, .54, .78, 21)), ("bone", "sinew", patches(.06 * big, .60, .82, 25))]
    return M


def kit_fabric():
    import kit
    return kit.PALETTE["fabric"]
