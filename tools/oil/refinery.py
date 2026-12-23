"""Oil works: the refinery, 9 x 7 metres (docs/design/oil.md). Front is -Y. Crude comes in at the back of its left side seen
from the front (x = -4.5, y = 2), water before it (y = -1); chemfuel and gas leave on the other side."""
from kit import *  # noqa: F403
from machines import bullet, cone_roof, elec_box, motor, slots_side, vent


def column(p, x, y, r, h, mat, bands, z0=.55, skirt="OI_Oxide", bolts=16):
    """A distillation column: skirt on its foundation, jacket in courses with straps, trays' manholes, domed top."""
    p.lathe([(r + .34, 0), (r + .32, z0 * .62), (r + .16, z0 * .66)], "RF_Concrete", 8, m=T(x, y, .04), cap=(False, True))
    p.lathe([(r + .10, z0 * .66), (r + .10, z0 * .72), (r + .02, z0 * .74), (r, z0 + .55)], skirt, 48, m=T(x, y, .04), cap=(False, False))
    spin(p, (x, y, .04 + z0 * .72), (0, 0, 1), bolts, r + .06, lambda q, o: p.bolt(q, (0, 0, 1), .019, "RF_Steel"))
    n = max(3, round((h - z0 - .6) / 1.0))
    seams(p, r + .035, z0 + .6, h, n, 1, mat, m=T(x, y, 0))
    for i in range(n * 2):
        z = z0 + .6 + (h - z0 - .6) * (i + .5) / (n * 2)
        ring(p, (x, y, z), (0, 0, 1), r + .037, .008, "RF_Galv", 48, 5)
        a = 1.1 + .7 * i
        p.box((x + (r + .05) * math.cos(a), y + (r + .05) * math.sin(a), z), (.035, .07, .03), "RF_Steel", 0.003, rot=(0, 0, math.degrees(a)))
    p.lathe([((r + .035) * math.cos(t), h + (r * .55) * math.sin(t)) for t in (math.pi / 2 * k / 7 for k in range(8))], mat, 48, m=T(x, y, 0), cap=(False, True))
    for i in range(bands):
        z = z0 + 1.3 + (h - z0 - 2.0) * i / max(1, bands - 1)
        a = math.radians(-70 + 47 * i)
        d = Vector((math.cos(a), math.sin(a), 0))
        c = Vector((x, y, z))
        p.cyl(c + d * r, c + d * (r + .16), .17, mat, 24)
        flange(p, c + d * (r + .17), d, .235, n=10, blind=True, mat="RF_Dark")


def cap_pipe(p, pts, r, wrap="RF_Galv", bend=.25):
    """A lagged process line: bright jacket with bands."""
    pipe(p, pts, r, bend, wrap, 20, welds=False)
    P = [Vector(q) for q in pts]
    for a, b in zip(P, P[1:]):
        d = b - a
        n = int((d.length - 2 * bend) / .55)
        for k in range(1, n + 1):
            ring(p, a + d.normalized() * (bend + (d.length - 2 * bend) * k / (n + 1)), d, r, .005, "RF_Steel", 18, 5)


def exchanger(p, c, L, r=.26, mat="OI_Tank"):
    """Shell and tube heat exchanger along X on two saddles."""
    x, y, z = c
    p.cyl((x - L / 2, y, z), (x + L / 2, y, z), r, mat, 36)
    for s in (-1, 1):
        flange(p, (x + s * L / 2, y, z), (s, 0, 0), r + .09, n=14, mat="RF_Dark")
        p.lathe([(r, 0), (r, .16), (r * .75, .25), (.02, .29)], mat, 36, m=T(x + s * (L / 2 + .03), y, z) @ R(0, 90 * s, 0))
        p.prism([(-.24, -z + .10), (.24, -z + .10), (.20, -r * .55), (-.20, -r * .55)], .10, "OI_Oxide", T(x + s * L * .28, y, z) @ R(0, 0, 90), 0.005)
        for k in (-1, 1):
            flange(p, (x + s * L * .36, y, z + k * (r + .11)), (0, 0, k), .13, n=6)
            p.cyl((x + s * L * .36, y, z + k * r * .9), (x + s * L * .36, y, z + k * (r + .1)), .07, S, 18)


def small_pump(p, x, y, yaw):
    with p.at(T(x, y, 0) @ R(0, 0, yaw)):
        p.box((0, 0, .12), (.34, .92, .12), "RF_Concrete", 0.012)
        p.box((0, 0, .20), (.28, .86, .04), "OI_Oxide", 0.004)
        motor(p, (0, .22, .37), (0, -1, 0), .12, .32)
        p.cyl((0, -.03, .37), (0, .02, .37), .09, "OI_Oxide", 18)
        p.lathe([(.05, -.10), (.13, -.08), (.17, -.03), (.17, .03), (.13, .08), (.05, .10)], "RF_Dark", 26, m=T(0, -.18, .37) @ R(90, 0, 0))
        flange(p, (0, -.31, .37), (0, -1, 0), .12, n=6)
        pipe(p, [(0, -.30, .37), (0, -.44, .37)], .06)
        flange(p, (.10, -.18, .56), (0, 0, 1), .10, n=6)
        pipe(p, [(.10, -.18, .42), (.10, -.18, .66)], .05)


@piece("OilRefinery", (9, 7))
def _(p):
    ox, tk = "OI_Oxide", "OI_Tank"
    pad(p, 8.9, 6.9, .10, curb=False)
    for x0, y0, w, d in ((-2.25, 1.35, 3.4, 2.9), (2.7, -2.25, 2.9, 1.9)):          # spill walls round the hot end and the day tanks
        for s in (-1, 1):
            p.box((x0, y0 + s * d / 2, .17), (w, .10, .18), "RF_Concrete", 0.018)
            p.box((x0 + s * w / 2, y0, .17), (.10, d - .1, .18), "RF_Concrete", 0.018)

    # ---- the big column and its slimmer brother, platforms, caged ladder
    ax, ay = -2.35, 1.35
    column(p, ax, ay, .62, 8.6, tk, 6)
    column(p, -.85, 1.95, .34, 6.7, "RF_Galv", 4, bolts=10)
    for z, a0, a1 in ((3.1, 150, 330), (5.9, 170, 350), (8.35, 0, 360)):
        with p.at(T(ax, ay, 0)):
            ring_floor(p, z, .70, 1.32, a0, a1)
    with p.at(T(ax, ay, 0)):
        for a, z0, z1 in ((250, .12, 3.1), (235, 3.1, 5.9), (262, 5.9, 8.4)):
            t = math.radians(a)
            ladder(p, 1.36 * math.cos(t), 1.36 * math.sin(t), z0, z1, (math.cos(t), math.sin(t)), .40, cage=True)
    with p.at(T(-.85, 1.95, 0)):
        ring_floor(p, 6.45, .42, .92, -60, 200)
    # vapour line from the top over to the condensers, relief stack
    cap_pipe(p, [(ax, ay, 8.9), (ax, ay, 9.45), (ax + .95, ay - .15, 9.45), (ax + .95, ay - .15, 3.55), (ax + .95, -.40, 3.55)], .15)
    cap_pipe(p, [(-.85, 1.95, 6.85), (-.85, 1.95, 7.35), (-.10, 1.95, 7.35), (-.10, 1.95, 3.35), (-.10, -.55, 3.35)], .10, bend=.2)
    for z in (4.6, 6.3):
        p.box((ax + .72, ay - .1, z), (.40, .05, .05), ox, 0.003)
    for i, z in enumerate((2.0, 3.6, 4.8, 6.6)):
        cap_pipe(p, [(ax + .55, ay + .25, z), (-1.32, ay + .35, z), (-1.32, 1.95, z), (-1.15, 1.95, z)][:3] + [(-1.05, 1.95, z)], .055, "RF_Galv" if i % 2 else S, .10)
    for a, z in ((20, 2.7), (75, 4.3), (110, 6.1)):
        t = math.radians(a)
        d = Vector((math.cos(t), math.sin(t), 0))
        gauge(p, Vector((ax, ay, z)) + d * .74, d)
        p.cyl(Vector((ax, ay, z)) + d * .6, Vector((ax, ay, z)) + d * .75, .014, "RF_Copper", 10)

    # ---- the furnace: brick lined steel box, burners, tubes, stack with a scorched lip
    fx, fy = 2.55, 1.75
    p.box((fx, fy, 1.55), (2.1, 1.9, 2.4), ox, 0.015)
    for s in (-1, 1):
        for k in range(5):
            p.box((fx - .95 + .475 * k, fy + s * .965, 1.55), (.06, .05, 2.4), ox, 0.004)
        for z in (.6, 1.55, 2.5):
            p.box((fx, fy + s * .97, z), (2.14, .05, .07), ox, 0.004)
            p.box((fx + s * 1.065, fy, z), (.05, 1.94, .07), ox, 0.004)
        for k in range(4):
            p.box((fx + s * 1.06, fy - .72 + .48 * k, 1.55), (.05, .06, 2.4), ox, 0.004)
        for y in (-1, 1):
            p.box((fx + s * .85, fy + y * .75, .22), (.26, .26, .30), "RF_Concrete", 0.015)
    for k in range(3):                                   # burners with their peep holes on the front
        x = fx - .60 + .60 * k
        p.cyl((x, fy - .96, .78), (x, fy - 1.18, .78), .16, "RF_Dark", 24)
        p.cyl((x, fy - 1.18, .78), (x, fy - 1.22, .78), .11, "OI_Burnt", 20)
        p.tube([(x, fy - 1.10, .64), (x, fy - 1.10, .32), (x + .1, fy - 1.10, .32)], .03, S, 10, bend=.06)
        p.cyl((x, fy - .96, 1.35), (x, fy - 1.03, 1.35), .085, "OI_Burnt", 18)
        p.cyl((x, fy - 1.03, 1.35), (x, fy - 1.035, 1.35), .055, "RF_Lens", 16, ch=0)
        p.box((x + .06, fy - 1.045, 1.42), (.16, .012, .05), "RF_Dark", 0.002, rot=(0, 30, 0))
        p.box((x, fy - .968, 1.02), (.50, .012, .30), "OI_Burnt", 0.002)
    p.tube([(fx - .8, fy - 1.10, .32), (fx + .85, fy - 1.10, .32)], .045, S, 14)
    p.prism([(-1.05, 0), (1.05, 0), (.42, .85), (-.42, .85)], 1.9, ox, T(fx, fy, 2.75), 0.012)
    p.cyl((fx, fy, 3.5), (fx, fy, 3.75), .40, "OI_Burnt", 32)
    seams(p, .36, 3.75, 7.0, 4, 1, ox, m=T(fx, fy, 0))
    p.lathe([(.36, 7.0), (.385, 7.05), (.385, 7.75), (.34, 7.75), (.335, 6.9)], "OI_Burnt", 36, m=T(fx, fy, 0), cap=(False, True))
    for a in (30, 150, 270):
        t = math.radians(a)
        p.tube([(fx + .37 * math.cos(t), fy + .37 * math.sin(t), 6.2), (fx + 1.0 * math.cos(t), fy + .9 * math.sin(t), 2.8)], .008, "RF_Steel", 6)
    ring(p, (fx, fy, 5.4), (0, 0, 1), .375, .02, "RF_Dark", 32, 6)
    for s in (-1, 1):                                    # process coils in and out of its side
        for k in range(5):
            z = .75 + .36 * k
            x = fx + s * 1.06
            p.tube([(x, fy + .3, z), (x + s * .16, fy + .3, z), (x + s * .16, fy + .3, z + .18), (x, fy + .3, z + .18)], .045, "OI_Burnt", 12, bend=.09)
    cap_pipe(p, [(1.45, fy + .3, 2.2), (1.05, fy + .3, 2.2), (1.05, 2.85, 2.2), (-2.35, 2.85, 2.2), (-2.35, 2.0, 2.2)], .10, bend=.18)

    # ---- pipe rack across the middle: two levels of lines on steel frames, drums and condensers under and on it
    ry = -.62
    for x in (-4.0, -2.0, 0, 2.0, 4.0):
        with p.structure():
            for s in (-1, 1):
                p.ibeam((x, ry + s * .62, .12), (x, ry + s * .62, 3.18), .14, .14, ox, up=(0, 1, 0))
            for z in (2.30, 3.10):
                p.ibeam((x, ry - .62, z), (x, ry + .62, z), .12, .14, ox)
        for s in (-1, 1):
            p.box((x, ry + s * .62, .13), (.28, .28, .03), ox, 0.004)
            p.bolts([(x + a, ry + s * .62 + b, .145) for a in (-.10, .10) for b in (-.10, .10)], (0, 0, 1), .014, "RF_Steel")
            p.prism([(0, 0), (.22, 0), (0, -.22)], .010, ox, T(x, ry + s * .55, 2.23) @ R(0, 0, 90 if s < 0 else -90), 0.001)
    for s in (-1, 1):
        for z in (2.24, 3.04):
            p.ibeam((-4.0, ry + s * .62, z), (4.0, ry + s * .62, z), .10, .12, ox)
        for a, b in ((-4.0, -2.0), (2.0, 4.0)):
            p.tube([(a, ry + s * .62, .3), (b, ry + s * .62, 2.1)], .016, "RF_Steel", 8)
            p.tube([(b, ry + s * .62, .3), (a, ry + s * .62, 2.1)], .016, "RF_Steel", 8)
    lines = [(-.45, 2.48, .085, S), (-.22, 2.47, .075, "RF_Galv"), (-.02, 2.445, .05, S), (.12, 2.45, .055, "RF_Galv"), (.36, 2.51, .11, "RF_Galv"),
             (-.42, 3.29, .10, "RF_Galv"), (-.16, 3.26, .07, S), (.04, 3.25, .06, S), (.32, 3.31, .12, "RF_Galv")]
    for i, (dy, z, r, m) in enumerate(lines):
        x0, x1 = -4.25 + .13 * (i % 3), 4.25 - .17 * (i % 4)
        (cap_pipe if m == "RF_Galv" else pipe)(p, [(x0, ry + dy, z), (x1, ry + dy, z)], r) if m != "RF_Galv" else cap_pipe(p, [(x0, ry + dy, z), (x1, ry + dy, z)], r)
        if i % 2 == 0:
            joint(p, (-1.0 + .7 * (i % 3), ry + dy, z), (1, 0, 0), r)
        for x, s in ((x0, -1), (x1, 1)):
            if i % 2:
                flange(p, (x, ry + dy, z), (s, 0, 0), r * 1.6, n=6, blind=True)
            else:
                pipe(p, [(x, ry + dy, z), (x + s * .02, ry + dy, z), (x + s * .02, ry + dy, .32)], r, .02)
    for k in range(4):                                   # cable tray along the outside
        p.box((0, ry - .78 - .0 * k, 2.72), (8.2, .22, .012), "RF_Galv", 0.001) if k == 0 else None
        p.tube([(-4.1, ry - .84 + .035 * k, 2.735), (-1.0, ry - .83 + .035 * k, 2.735), (4.1, ry - .85 + .036 * k, 2.735)], .012, "RF_Rubber", 6)
    for x in (-3, -1, 1, 3):
        p.box((x, ry - .72, 2.70), (.05, .22, .04), ox, 0.002)
    # condensers lie on top, a reflux drum hangs in the rack
    exchanger(p, (-1.2, ry - .05, 3.78), 1.9, .24)
    exchanger(p, (1.5, ry + .05, 3.78), 1.7, .20, "RF_Galv")
    bullet(p, (.4, ry, 1.30), (1, 0, 0), .42, 1.75, tk)
    for s in (-1, 1):
        p.box((.4 + s * .6, ry, .58), (.12, .72, .95), ox, 0.006)
    gauge(p, (.4, ry - .44, 1.35), (0, -1, 0), .07)
    p.tube([(1.0, ry - .43, 1.05), (1.0, ry - .52, 1.05), (1.0, ry - .52, 1.55), (1.0, ry - .43, 1.55)], .012, "RF_Glass" if False else "RF_Copper", 8, bend=.03)
    grating(p, (-1.0, ry - .98, 3.10), (6.0, .60))
    rail(p, [(-4.0, ry - 1.27, 3.12), (2.0, ry - 1.27, 3.12)], 1.0, 1.0)
    ladder(p, -4.05, ry - 1.0, .10, 3.12, (-1, 0), .40, cage=False)

    # ---- pumps in a row along the front of the rack
    for i, x in enumerate((-2.95, -1.95, -.95)):
        small_pump(p, x, -1.75, 180 if i % 2 else 176)
        pipe(p, [(x - .10, -1.57, .66), (x - .10, -1.57, 1.5), (x - .10, ry - .45, 1.5), (x - .10, ry - .45, 2.44)], .05, .12)
        valve(p, (x - .10, -1.57, 1.05), (0, 0, 1), (0, -1, 0), r=.045, h=.40)

    # ---- day tanks and the pellet tower on the right
    for x, y, r, h, m in ((2.05, -2.45, .62, 1.75, tk), (3.45, -2.25, .72, 2.10, ox)):
        p.lathe([(r + .10, .0), (r + .08, .10), (r, .10)], "RF_Concrete", 36, m=T(x, y, .08), cap=(False, False))
        seams(p, r, .15, .15 + h, 2, 3, m, rivets=m == ox, m=T(x, y, 0))
        with p.at(T(x, y, 0)):
            cone_roof(p, r, .15 + h, .20, m)
            vent(p, (.1, .1, .30 + h))
            patch(p, r, -1.9, .9, .42, .36, ox if m == tk else tk)
        pipe(p, [(x, y + r - .05, .42), (x, y + r + .35, .42)], .06)
        valve(p, (x, y + r + .22, .42), (0, 1, 0), r=.055)
    ladder(p, 3.45 + .72 * math.cos(-.9), -2.25 - .72 * math.sin(.9), .1, 2.2, (math.cos(-.9), math.sin(-.9)), .34, cage=False)
    px, py = -3.55, -2.45                                 # plastic: reactor, hopper on legs, bagging spout
    for a in (-1, 1):
        for b in (-1, 1):
            p.ibeam((px + a * .46, py + b * .46, .10), (px + a * .46, py + b * .46, 2.05), .09, .09, ox, up=(0, 1, 0))
    for z in (1.05, 2.0):
        for s in (-1, 1):
            p.ibeam((px - .46, py + s * .46, z), (px + .46, py + s * .46, z), .07, .08, ox)
            p.ibeam((px + s * .46, py - .46, z), (px + s * .46, py + .46, z), .07, .08, ox)
    p.lathe([(.06, .92), (.07, 1.02), (.42, 1.62), (.44, 1.66), (.44, 2.75), (.40, 2.86), (.16, 2.98)], tk, 40, m=T(px, py, 0), cap=(False, True))
    for z in (1.70, 2.2, 2.7):
        ring(p, (px, py, z), (0, 0, 1), .445, .012, tk + "Edge", 40, 6)
    motor(p, (px, py, 3.22), (0, 0, -1), .13, .34)
    p.lathe([(.075, .92), (.10, .88), (.10, .70), (.12, .66)], "RF_Fabric", 20, m=T(px, py, 0), cap=(False, False))
    p.box((px, py, .30), (.74, .62, .05), "RF_Galv", 0.004)
    for i in range(7):
        p.cyl((px - .30 + .1 * i, py - .30, .355), (px - .30 + .1 * i, py + .30, .355), .028, "RF_Steel", 12)
    for a in (-.32, .32):
        p.box((px + a, py, .20), (.05, .55, .16), ox, 0.004)
    p.lathe([(.02, .38), (.20, .39), (.235, .46), (.235, .60), (.15, .68), (.11, .72)], "RF_Fabric", 22, m=T(px, py, 0), cap=(True, False))
    cap_pipe(p, [(px + .30, py + .1, 2.93), (px + .30, py + .1, 3.55), (px + .30, ry - .16, 3.55), (px + .30, ry - .16, 3.30)], .06, bend=.14)

    # ---- the operators' cabin: patched panels, a dusty window with frame, a desk lamp's worth of light, air unit
    cx, cy = .35, -2.62
    p.box((cx, cy, 1.22), (1.55, 1.25, 2.1), "RF_Sage", 0.012)
    p.box((cx, cy, .14), (1.68, 1.38, .10), "RF_Concrete", 0.012)
    p.prism([(-.88, 0), (.88, .16), (.88, .20), (-.88, .04)], 1.46, "RF_Galv", T(cx, cy, 2.28), 0.004)
    for k in range(10):
        p.box((cx - .78 + .172 * k, cy, 2.32 + .0157 * k + .008), (.03, 1.46, .022), "RF_Galv", 0.002, rot=(0, -5.2, 0))
    wy = cy - .625
    p.box((cx - .30, wy + .02, 1.50), (.72, .05, .62), "RF_Cell", 0.0)
    p.box((cx - .30, wy - .012, 1.50), (.70, .008, .60), "RF_Glass", 0.001)
    for s in (-1, 1):
        p.box((cx - .30 + s * .37, wy - .012, 1.50), (.05, .05, .72), "RF_Graphite", 0.004)
        p.box((cx - .30, wy - .012, 1.50 + s * .335), (.79, .05, .05), "RF_Graphite", 0.004)
    p.box((cx - .30, wy - .012, 1.50), (.025, .03, .62), "RF_Graphite", 0.002)
    p.box((cx - .30, wy - .06, 1.14), (.84, .12, .03), "RF_Galv", 0.003)
    p.box((cx + .42, wy - .012, 1.13), (.60, .04, 1.86), "RF_Graphite", 0.006)
    p.box((cx + .42, wy - .036, 1.55), (.38, .012, .40), "RF_Cell", 0.002)
    p.tube([(cx + .20, wy - .03, 1.12), (cx + .20, wy - .08, 1.12), (cx + .20, wy - .08, 1.26), (cx + .20, wy - .03, 1.26)], .010, "RF_Steel", 8, bend=.02)
    p.box((cx + .42, wy - .25, .12), (.62, .40, .08), "RF_Galv", 0.004)
    for x, z, w, h in ((-.62, .62, .28, .40), (.0, .70, .34, .30)):
        p.box((cx + x + .05, wy - .008, z), (w, .008, h), ox if x < 0 else "RF_Galv", 0.002)
        p.bolts([(cx + x + .05 + a * (w / 2 - .02), wy - .012, z + b * (h / 2 - .02)) for a in (-1, 1) for b in (-1, 1)], (0, -1, 0), .007, "RF_Steel")
    p.box((cx + .92, cy + .12, 1.70), (.32, .62, .44), "RF_Galv", 0.01)
    slots_side(p, (cx + 1.085, cy + .12, 1.70), .50, .34, 7, 1)
    lamp_post(p, cx + .74, wy + .06, 2.35, .55, (0, -1))
    elec_box(p, (cx - .92, cy + .1, 1.05), (.44, .24, .80), "RF_Graphite", yaw=-90)

    # ---- flare: guyed lattice mast, burnt tip, a pilot line, a knock-out drum at its foot
    mx, my = 3.95, 2.95
    H = 10.6
    legs = [Vector((mx + .26 * math.cos(math.radians(a)), my + .26 * math.sin(math.radians(a)), 0)) for a in (90, 210, 330)]
    for i, a in enumerate(legs):
        b = legs[(i + 1) % 3]
        t = Vector((mx, my, 0)).lerp(a, .62)
        p.tube([a + Vector((0, 0, .10)), Vector((t.x, t.y, H - 1.0))], .032, "RF_Galv", 10)
        u = Vector((mx, my, 0)).lerp(b, .62)
        n = 15
        for k in range(n):
            f, g = k / n, (k + 1) / n
            q0, q1 = a.lerp(t, f), b.lerp(u, g)
            z0, z1 = .15 + (H - 1.2) * f, .15 + (H - 1.2) * g
            p.tube([(q0.x, q0.y, z0), (q1.x, q1.y, z1)], .011, "RF_Galv", 6)
            q2 = b.lerp(u, f)
            p.tube([(q0.x, q0.y, z0), (q2.x, q2.y, z0)], .011, "RF_Galv", 6)
        p.box((a.x, a.y, .14), (.22, .22, .14), "RF_Concrete", 0.012)
    pipe(p, [(mx, my, .9), (mx, my, H - .55)], .085)
    for z in (3.2, 6.1, 9.0):
        flange(p, (mx, my, z), (0, 0, 1), .15, n=6)
    p.lathe([(.09, H - .6), (.12, H - .5), (.13, H - .12), (.17, H), (.155, H), (.11, H - .14), (.10, H - .4)], "OI_Burnt", 26, m=T(mx, my, 0), cap=(False, True))
    for a in (0, 120, 240):
        t = math.radians(a)
        p.tube([(mx + .10 * math.cos(t), my + .10 * math.sin(t), H - 1.3), (mx + .20 * math.cos(t), my + .20 * math.sin(t), H - .9), (mx + .19 * math.cos(t), my + .19 * math.sin(t), H + .05)], .016, "OI_Burnt", 8)
        p.tube([(mx + .20 * math.cos(t + .5), my + .20 * math.sin(t + .5), H - 1.6), (mx + (.9 if a != 0 else .45) * math.cos(t + .5) * 1.0, my - abs(.5 * math.sin(t + .5)), 2.9 if a else 6.4)], .005, "RF_Steel", 5) if a == 240 else None
    p.lathe([(.02, .32), (.22, .36), (.25, .46), (.25, .98), (.20, 1.10), (.09, 1.14)], ox, 28, m=T(mx, my, 0))
    pipe(p, [(mx, my - .24, .70), (mx, my - .55, .70)], .085)
    cap_pipe(p, [(mx, my - .55, .70), (mx, ry + .36, .70), (mx, ry + .36, 2.5)], .085, bend=.16)

    # ---- the four ports: a gate valve each inside the edge, then up into the rack or the furnace
    for x, y, run in ((-4.5, 2.0, [(-3.55, 2.0, ZP), (-3.55, 2.0, 1.5), (-2.95, 1.7, 1.5)]), (-4.5, -1.0, [(-3.7, -1.0, ZP), (-3.7, -1.0, 2.36)]),
                      (4.5, 2.0, [(3.75, 2.0, ZP), (3.75, .62, ZP), (3.75, .62, 1.2), (3.75, -.10, 1.2)]), (4.5, -1.0, [(3.55, -1.0, ZP), (3.55, -1.0, 2.36)])):
        s = 1 if x > 0 else -1
        port(p, (x, y, ZP), (s, 0, 0))
        inner = Vector(run[0])
        pipe(p, [(x - s * .07, y, ZP), tuple(inner)] + run[1:], RP, .2)
        valve(p, (x - s * .42, y, ZP), (1, 0, 0), h=.60)

    # ---- small things that show people work here: hose reel, drums on a pallet, a cart of sacks, steps, signs of repair
    from machines import drum
    for i, (x, y) in enumerate(((1.42, -3.05), (1.42, -2.42))):
        pass
    p.box((-2.1, -3.0, .17), (1.0, .8, .10), "RF_Teak", 0.008)
    for k, (dx, dy) in enumerate(((-.27, -.05), (.30, .06))):
        drum(p, (-2.1 + dx, -3.0 + dy, .22), "OI_Oxide" if k else "RF_Olive", 40 * k + 10, tar=k == 1, dent=.015)
    p.box((-1.05, -3.12, .62), (.10, .10, 1.05), ox, 0.004)
    ring(p, (-1.05, -3.20, .92), (0, 1, 0), .22, .026, "RF_Rubber", 28, 8)
    ring(p, (-1.05, -3.25, .91), (0, 1, 0), .20, .026, "RF_Rubber", 28, 8)
    p.box((-1.05, -3.20, 1.16), (.05, .16, .05), "RF_Steel", 0.003)
    lamp_post(p, -4.25, .75, .1, 3.0, (1, -.5))
    lamp_post(p, 1.15, .35, .1, 3.0, (-.6, -1))

    for x0, x1, y0, y1, z1 in ((-3.1, -1.6, .55, 2.1, 9.2), (-1.3, -.4, 1.5, 2.4, 7), (1.4, 3.7, .6, 2.75, 3.6), (-4.1, 4.1, -1.4, .15, 4.1), (-3.3, -.6, -2.2, -1.2, 1.6),
                               (1.4, 4.2, -3.2, -1.5, 2.6), (-4.1, -3.0, -3.0, -1.9, 3.3), (-.55, 1.4, -3.3, -1.95, 2.5), (3.6, 4.3, 2.6, 3.3, 10.6), (-2.65, -1.0, -3.4, -2.6, 1.2)):
        p.hull([(x, y, z) for x in (x0, x1) for y in (y0, y1) for z in (0, z1)])
