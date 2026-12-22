"""Imperial ornaments: the crown, scrollwork, the sun medallion, name plates. The Empire's emblem lives here."""
import math

from islib import R, S, T, basis, inset, newell
from mathutils import Vector


def crown(k, w=6.0, depth=.42):
    """The emblem: arched crown, half round, standing on the plane z = 0, up along y, w wide."""
    s = w / 6.0
    G = "IS_Gold"
    with k.at(S(s, s, s * depth)):
        def el(a, r, y):
            return Vector((math.sin(a) * r, y, math.cos(a) * r))
        N = 20
        A = [-math.pi * .5 + math.pi * i / N for i in range(N + 1)]
        # headband: two mouldings, a hollow with jewels between them, each point also sags like a circlet seen from above
        def sag(a):
            return -.42 * math.cos(a)
        for r, y, t in ((2.42, .05, .2), (2.5, 1.05, .18), (2.36, .27, .08), (2.42, .82, .08)):
            k.tube([el(a, r, y + sag(a)) for a in A], t, G, 8)
        V, F = [], []
        for a in A:
            V += [el(a, 2.3, .0 + sag(a)), el(a, 2.4, 1.05 + sag(a))]
        for i in range(N):
            F.append((2 * i, 2 * i + 2, 2 * i + 3, 2 * i + 1))
        k.add(V, F, G, .42, None, True)
        for i in range(9):
            a = math.radians(-76 + 19 * i)
            c = el(a, 2.4, .54 + sag(a))
            k.ball(c, .2 if i % 2 == 0 else .13, "IS_Bronze" if i % 2 == 0 else G, 10, (1.25 if i % 2 == 0 else 1, .8, .8))
        # leaves standing on the band and the arches with their pearls
        for i in range(5):
            a = math.radians(-72 + 36 * i)
            b = el(a, 2.5, 1.1 + sag(a))
            for q in (-1, 0, 1):
                k.tube([b, b + Vector((q * .20 * math.cos(a), .32, 0)), b + Vector((q * .40 * math.cos(a), .55 if q else .78, 0))], [.24, .24, .07], G, 7)
            P = []
            for j in range(13):
                t = j / 12
                r = 2.5 * (1 - t) ** .8 * (1 + 1.75 * t * (1 - t)) * (1 + .5 * math.sin(math.pi * t) * (.55 if i in (0, 4) else .35))
                y = 1.45 + sag(a) * (1 - t) + 2.0 * math.sin(math.pi * .5 * min(1, t * 1.6)) - (.55 * max(0, t - .6) / .4)
                P.append(Vector((math.sin(a) * r, y, math.cos(a) * r + .15)))
            k.tube(P, .235, G, 8)
            for j in range(1, 17):
                t = j / 17 * 12
                q = P[int(t)].lerp(P[min(12, int(t) + 1)], t - int(t))
                out = Vector((q.x * .5, q.y - 1.6, 1.2)).normalized() if i in (0, 4) else Vector((0, .2, 1)).normalized()
                k.ball(q + out * .22, .175, G, 8)
        # orb and cross
        c = Vector((0, 3.05, .3))
        k.ball(c + Vector((0, .15, 0)), .36, G, 14)
        k.tube([c + Vector((-.37, .15, .05)), c + Vector((0, .15, .4)), c + Vector((.37, .15, .05))], .06, G, 6)
        for a in range(4):
            with k.at(T(*(c + Vector((0, .98, .1)))) @ R(0, 0, 90 * a)):
                k.prism([(-.07, .02), (.07, .02), (.21, .44), (-.21, .44)], -.09, .09, G, .03)
        k.ball(c + Vector((0, .98, .2)), .1, G, 8)


def spiral(p, a, L, turns, r0, hand=1, n=22):
    """Points of a scroll: runs from p in direction a for about L and curls up."""
    P = [Vector(p)]
    d = a
    step = L / 7
    rr = [r0 * .75]
    for i in range(1, n):
        t = i / (n - 1)
        d += hand * (turns * math.tau / n) * (.25 + 1.5 * t)
        q = P[-1] + Vector((math.cos(d), math.sin(d), 0)) * step * (1 - .82 * t)
        P.append(q)
        rr.append(r0 * (1.0 - .45 * t) * (1 if i < n - 1 else 1.4))
    return P, rr


def leaf(k, p, a, L, w):
    """Acanthus lobe: a fat drop with a raised spine."""
    d, s = Vector((math.cos(a), math.sin(a), 0)), Vector((-math.sin(a), math.cos(a), 0))
    p = Vector(p)
    n = 6
    P = [p + d * L * i / n + s * w * .5 * math.sin(i / n * 2.4) + Vector((0, 0, .05 * math.sin(math.pi * i / n))) for i in range(n + 1)]
    k.tube(P, [w * x for x in (.18, .42, .5, .44, .32, .18, .05)], "IS_Gold", 6, flat=.55, nrm=(0, 0, 1))


def scroll_run(k, L, w=1.0, hand=1, n=None):
    """Scrollwork along x from 0 to L (relief on z = 0). Its stem hugs the x axis, the curls grow about w to the `hand` side."""
    n = n or max(2, round(L / (w * .95)))
    s = L / n
    r = .1 * w
    stem = [Vector((s * i / 6, hand * w * (.12 + .09 * math.sin(math.pi * i / 3)), r * .5)) for i in range(6 * n + 1)]
    k.tube(stem, [r * (1.1 - .6 * i / (6 * n)) for i in range(6 * n + 1)], "IS_Gold", 6)
    for i in range(n):
        f = (1 if i % 2 == 0 else .74) * (1 - .30 * i / n)
        P, rr = spiral(stem[6 * i + 1], hand * 1.25, w * .98 * f, .95, r * 1.05, -hand)
        k.tube([q + Vector((0, 0, r * .6)) for q in P], rr, "IS_Gold", 6)
        k.ball(P[-1] + Vector((0, 0, r)), r * 1.7, "IS_Gold", 7)
        for j, a, l in ((2, 2.2, .62), (4, 1.9, .5), (1, .5, .7), (0, 1.0, .55)):
            leaf(k, P[j], hand * a, w * l * f, w * .3 * f)
        leaf(k, stem[6 * i + 3], hand * .35, w * .55 * f, w * .28 * f)
        leaf(k, stem[6 * i + 5], hand * .9, w * .42 * f, w * .26 * f)


def dress_corner(k, poly, i, frame, La, Lb, w, lift=.1):
    """Scrollwork in corner i of the framed flat polygon: La along the edge ahead, Lb along the one behind."""
    P = [Vector(p) for p in poly]
    B = basis(P[0], newell(P))
    Q = inset([(B.inverted() @ p).to_2d() for p in P], frame + .16)
    o, a, b = Q[i], Q[(i + 1) % len(Q)], Q[i - 1]
    for q, L, hand in ((a, La, 1), (b, Lb, -1)):
        if L > 0:
            d = q - o
            with k.at(B @ T(o.x, o.y, lift) @ R(0, 0, math.degrees(math.atan2(d.y, d.x)))):
                scroll_run(k, min(L, d.length), w, hand)
    d = ((a - o).normalized() + (b - o).normalized()).normalized()
    with k.at(B @ T(o.x, o.y, lift) @ R(0, 0, math.degrees(math.atan2(d.y, d.x)))):
        for g in (-32, 0, 32):
            leaf(k, (.05 * w, 0, .04), math.radians(g), w * (1.0 if g else 1.25), w * .34)


def medallion(k, r=2.2):
    """Sun shield: domed boss, ring of rays, rope edge; on z = 0."""
    k.lathe([(r, 0), (r, .22), (r * .95, .32), (r * .86, .32), (r * .82, .22), (r * .62, .22), (r * .58, .36), (r * .5, .4), (r * .4, .62), (r * .22, .82), (.01, .88)], "IS_Gold", 40, None, .5, False)
    for i in range(36):
        a = math.tau * i / 36
        k.ball((math.cos(a) * r * .905, math.sin(a) * r * .905, .34), r * .045, "IS_Gold", 6)
    for i in range(24):
        a = math.tau * i / 24
        d = Vector((math.cos(a), math.sin(a), 0))
        k.tube([d * r * .6 + Vector((0, 0, .27)), d * r * .72 + Vector((0, 0, .3)), d * r * (.81 if i % 2 else .76) + Vector((0, 0, .24))], [.09, .075, .02], "IS_Gold", 5)
    for i in range(8):
        a = math.tau * i / 8
        d = Vector((math.cos(a), math.sin(a), 0))
        k.tube([d * r * .12 + Vector((0, 0, .86)), d * r * .3 + Vector((0, 0, .75)), d * r * .46 + Vector((0, 0, .5))], .05, "IS_Bronze", 5)


def nameplate(k, w, h, rows=1, seed=None):
    """Bronze board with raised strokes that read as writing from afar; on z = 0, centred."""
    k.box((0, 0, .03), (w, h, .1), "IS_Dark", .03)
    P = [(-w / 2, -h / 2, .05), (w / 2, -h / 2, .05), (w / 2, h / 2, .05), (-w / 2, h / 2, .05)]
    f = min(.12, h * .14)
    k.ring(P, f, .1, "IS_Gold", .02)
    rh = (h - 3 * f) / rows
    for r in range(rows):
        y = -h / 2 + 1.5 * f + rh * (r + .5)
        x = -w / 2 + 2 * f
        while x < w / 2 - 2 * f - rh * .3:
            g = rh * k.rng.uniform(.18, .5)
            if k.rng.random() < .85:
                with k.at(T(x + g / 2, y, .08)):
                    q = k.rng.randrange(4)
                    if q == 0:
                        k.box((0, 0, .03), (g, rh * .14, .05), "IS_Gold", .008)
                        k.box((-g * .3, 0, .03), (g * .2, rh * .7, .05), "IS_Gold", .008)
                    elif q == 1:
                        k.box((0, rh * .28, .03), (g, rh * .12, .05), "IS_Gold", .008)
                        k.box((0, -rh * .28, .03), (g, rh * .12, .05), "IS_Gold", .008)
                        k.box((g * .3, 0, .03), (g * .2, rh * .6, .05), "IS_Gold", .008)
                    elif q == 2:
                        k.lathe([(g * .5, 0), (g * .5, .06), (g * .28, .06), (g * .28, 0)], "IS_Gold", 8, None, None, False)
                    else:
                        k.box((0, 0, .03), (g * .3, rh * .75, .05), "IS_Gold", .008)
            x += g + rh * .14


def relic(k, h=4.0):
    """The oval shrine on the dark ribs: gold frame, dark niche, a golden mask over organ pipes. z = 0 plane, up y."""
    w = h * .5
    c = w * .5
    O = [(-w / 2 + c * .55, -h / 2), (w / 2 - c * .55, -h / 2), (w / 2, -h / 2 + c), (w / 2, h / 2 - c), (w / 2 - c * .55, h / 2), (-w / 2 + c * .55, h / 2), (-w / 2, h / 2 - c), (-w / 2, -h / 2 + c)]
    P = [(x, y, 0) for x, y in O]
    k.plate(P, .06, "IS_Dark", .02, .2)
    k.ring(P, w * .15, .42, "IS_Gold", .06)
    for i in range(5):
        x = (i - 2) * w * .115
        t = h * (.17 + .05 * (2 - abs(i - 2)))
        k.cyl((x, -h * .36, .16), (x, -h * .36 + t, .16), w * .045, "IS_Bronze" if i % 2 else "IS_Gold", 8, ch=.01)
    k.ball((0, h * .13, .12), w * .27, "IS_Gold", 14, (1, 1.25, 1))
    for s in (-1, 1):
        k.ball((s * w * .1, h * .13, .12 + w * .245), w * .055, "IS_Dark", 7)
        k.tube([(s * w * .2, h * .28, .1), (s * w * .28, h * .2, .15), (s * w * .24, -h * .02, .12), (s * w * .1, -h * .1, .15)], w * .035, "IS_Gold", 6)
    for i in range(3):
        k.box(((i - 1) * w * .09, -h * .015, .12 + w * .24), (w * .05, h * .06, .05), "IS_Dark", .005)
    k.box((0, -h * .39, .15), (w * .58, h * .05, .22), "IS_Gold", .03)
