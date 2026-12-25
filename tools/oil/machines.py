"""Oil works: pump jack, water pump, tanks, gas ball, power plant, fuel pump, drums (docs/design/oil.md). Front is -Y.
Their ports are the ones in data/defs/Things/Oil.json (`oil.ports`)."""
from kit import *  # noqa: F403

# The pump jack's levers, metres (UOilSubsystem works out the same four-bar linkage).
JACK = {"pivot": (0, -.30, 3.72), "reach": 2.70, "tail": 2.05, "shaft": (0, 1.95, 1.62), "crank": .55}


def elec_box(p, c, s=(.36, .20, .52), mat="RF_Graphite", yaw=0):
    x, y, z = c
    with p.at(T(x, y, z) @ R(0, 0, yaw)):
        p.box((0, 0, 0), s, mat, 0.008)
        p.box((0, -s[1] / 2 - .006, 0), (s[0] - .05, .012, s[2] - .06), mat, 0.004)
        for k in (-.35, .35):
            p.cyl((-s[0] / 2 + .03, -s[1] / 2 - .012, k * s[2] - .03), (-s[0] / 2 + .03, -s[1] / 2 - .012, k * s[2] + .03), .010, "RF_Steel", 8)
        p.box((s[0] * .32, -s[1] / 2 - .02, 0), (.022, .018, .09), "RF_Steel", 0.003)
        p.box((0, 0, s[2] / 2 + .008), (s[0] + .04, s[1] + .05, .014), mat, 0.003)


def motor(p, c, ax, r=.17, L=.46, mat="OI_Oxide"):
    """An electric motor with cooling fins, end bells, terminal box and feet; ax points at its shaft."""
    ax = Vector(ax).normalized()
    q = ax.to_track_quat("Z", "Y").to_matrix().to_4x4()
    with p.at(T(*c) @ q):
        p.cyl((0, 0, -L / 2), (0, 0, L / 2), r * .86, mat, 28)
        for i in range(26):
            a = 2 * math.pi * i / 26
            with p.at(R(0, 0, math.degrees(a))):
                p.box((r * .93, 0, 0), (r * .16, .007, L * .84), mat, 0.001)
        p.lathe([(r * .96, L / 2 - .02), (r * .96, L / 2 + .02), (r * .55, L / 2 + .06), (r * .22, L / 2 + .07)], mat, 28)
        p.lathe([(r * .75, -L / 2 - .11), (r * .97, -L / 2 - .09), (r * .97, -L / 2 + .01)], mat, 28)
        for i in range(5):
            ring(p, (0, 0, -L / 2 - .113), (0, 0, 1), r * (.18 + .13 * i), .005, "RF_Steel", 20, 5)
        p.cyl((0, 0, L / 2 + .06), (0, 0, L / 2 + .16), .022, "RF_Steel", 14)
    z0 = c[2] - r - .02
    side = ax.cross(Vector((0, 0, 1)))
    for s in (-1, 1):
        d = Vector(c) + side * s * r * .75
        p.box((d.x, d.y, z0 + .02), (abs(side.x) * .10 + abs(ax.x) * L * .8, abs(side.y) * .10 + abs(ax.y) * L * .8, .04), mat, 0.005)
    e = Vector(c) + side * r * 1.05 + Vector((0, 0, r * .25))
    p.box(e, (.12, .12, .13), mat, 0.008)


@piece("PumpJack", (3, 7))
def _(p):
    ox = "OI_Oxide"
    # timber mats on the soft ground, a steel skid on them
    for y in (-1.5, -.5, .5, 1.5, 2.5, 3.2):
        for k in range(3):
            p.box((0, y + (k - 1) * .19, .035), (2.3 - .05 * (k % 2), .178, .13), "RF_Teak", 0.012, rot=(0, 0, .5 * (k - 1)))
    with p.structure():
        for s in (-1, 1):
            p.ibeam((s * .62, -1.75, .22), (s * .62, 3.38, .22), .17, .22, ox)
        for y in (-1.6, -.3, .75, 1.5, 2.4, 3.25):
            p.ibeam((-.6, y, .22), (.6, y, .22), .12, .18, ox)
    for s in (-1, 1):
        for y in (-1.3, .3, 1.1, 2.0, 3.0):
            p.box((s * .70, y, .22), (.10, .09, .02), ox, 0.003)
            p.cyl((s * .72, y, .08), (s * .72, y, .27), .014, "RF_Steel", 8)
            p.bolt((s * .72, y, .25), (0, 0, 1), .024, "RF_Steel")
    # samson post: two front legs, two back legs, ties, saddle bearing
    piv = Vector(JACK["pivot"])
    feet_ = [(-.58, -1.15), (.58, -1.15), (-.58, .55), (.58, .55)]
    with p.structure():
        for x, y in feet_:
            p.ibeam((x, y, .33), (x * .30, piv.y + (y - piv.y) * .16, piv.z - .24), .13, .14, ox, up=(0, 1, 0))
    for x, y in feet_:
        p.box((x, y, .345), (.26, .26, .025), ox, 0.004)
        p.bolts([(x + a, y + b, .357) for a in (-.09, .09) for b in (-.09, .09)], (0, 0, 1), .017, "RF_Steel")
    for f in (.30, .62):
        q = [Vector((x, y, .33)).lerp(Vector((x * .30, piv.y + (y - piv.y) * .16, piv.z - .24)), f) for x, y in feet_]
        for a, b in ((0, 1), (2, 3), (0, 2), (1, 3)):
            p.ibeam(q[a], q[b], .07, .08, ox)
    q = [[Vector((x, y, .33)).lerp(Vector((x * .30, piv.y + (y - piv.y) * .16, piv.z - .24)), f) for x, y in feet_] for f in (.02, .30, .62)]
    for k in range(2):
        for a, b in ((0, 2), (1, 3)):
            p.tube([q[k][a], q[k + 1][b]], .018, ox, 8)
            p.tube([q[k][b], q[k + 1][a]], .018, ox, 8)
    p.box((0, piv.y, piv.z - .20), (.52, .46, .05), ox, 0.006)
    for s in (-1, 1):
        p.prism([(-.16, 0), (.16, 0), (.10, .17), (.05, .22), (-.05, .22), (-.10, .17)], .09, "RF_Dark", T(s * .19, piv.y, piv.z - .18) @ R(0, 0, 90))
        p.cyl((s * .15, piv.y, piv.z), (s * .24, piv.y, piv.z), .085, "RF_Dark", 20)
        p.tube([(s * .24, piv.y, piv.z + .02), (s * .30, piv.y + .05, piv.z - .15), (s * .24, piv.y + .20, piv.z - .5)], .008, "RF_Copper", 6)
    ladder(p, 0, -1.02, .35, 3.35, (0, -1), .36, cage=False)
    # gearbox on its pedestal
    sh = Vector(JACK["shaft"])
    with p.structure():
        for s in (-1, 1):
            p.ibeam((s * .30, sh.y - .33, .33), (s * .30, sh.y - .28, sh.z - .42), .12, .12, ox, up=(0, 1, 0))
            p.ibeam((s * .30, sh.y + .43, .33), (s * .30, sh.y + .38, sh.z - .42), .12, .12, ox, up=(0, 1, 0))
    p.box((0, sh.y + .05, sh.z - .39), (.86, 1.0, .06), ox, 0.006)
    prof = [(-.44, -.34), (.55, -.34), (.55, .06), (.36, .22), (.20, .34), (-.16, .40), (-.40, .26), (-.44, .10)]
    p.prism(prof, .50, "OI_Tank", T(0, sh.y, sh.z) @ R(0, 0, 90), 0.02)
    p.prism([(x * 1.04, z * 1.02) for x, z in prof], .03, "OI_Tank", T(0, sh.y, sh.z) @ R(0, 0, 90), 0.006)
    for k in range(9):
        p.bolt((.28 * (-1) ** k, sh.y - .38 + .11 * k, sh.z + .02), ((-1) ** k, 0, 0), .014, "RF_Steel")
    for s in (-1, 1):
        for yy in (0, .38):
            p.lathe([(.17, 0), (.17, .03), (.11, .06), (.075, .065)], "OI_Tank", 24, m=T(s * .25, sh.y + yy, sh.z - .02 * (yy > 0)) @ R(0, 90 * s, 0))
            spin(p, (s * .283, sh.y + yy, sh.z), (1, 0, 0), 6, .14, lambda a, o, s=s: p.bolt(a, (s, 0, 0), .011, "RF_Steel"))
    gauge(p, (.2, sh.y - .40, sh.z + .30), (0, -.3, 1))
    # belt drive in its guard, motor behind
    gx = .40
    p.prism([(-.26, -.24), (.02, -.30), (.95, -.62), (1.12, -.50), (1.12, -.28), (.98, -.16), (.05, .25), (-.10, .28), (-.26, .16)], .12, ox, T(gx, sh.y + .38, sh.z) @ R(0, 0, 90), 0.012)
    for k in range(8):
        a = Vector((gx + .064, sh.y + .38 + .02 + .11 * k, sh.z - .02 - .043 * k))
        p.box(a, (.008, .035, .22 - .012 * k), "RF_Dark", 0.001, rot=(-21, 0, 0))
    motor(p, (.02, 3.0, .73), (1, 0, 0), .19, .50)
    p.box((0, 3.0, .44), (.80, .52, .10), ox, 0.006)
    # crank guard: posts and wire panels both sides
    for s in (-1, 1):
        x = s * 1.18
        for y in (1.1, 1.95, 2.8):
            p.cyl((x, y, 0), (x, y, 1.25), .024, "RF_Galv", 10)
            p.box((x, y, .02), (.12, .12, .012), "RF_Galv", 0.002)
        for z in (.18, .72, 1.23):
            p.tube([(x, 1.1, z), (x, 2.8, z)], .016, "RF_Galv", 8)
        for k in range(1, 27):
            y = 1.1 + 1.7 * k / 27
            p.cyl((x, y, .18), (x, y, 1.23), .0045, "RF_Galv", 5, ch=0, cap=(False, False))
        for k in range(1, 14):
            z = .18 + 1.05 * k / 14
            p.cyl((x, 1.1, z), (x, 2.8, z), .0045, "RF_Galv", 5, ch=0, cap=(False, False))
        p.box((x + s * .012, 1.52, .95), (.006, .30, .20), "RF_Steel", 0.001)
    elec_box(p, (-1.02, 3.22, 1.25), yaw=0)
    p.box((-1.02, 3.36, .65), (.08, .06, 1.4), ox, 0.004)
    p.tube([(-1.02, 3.22, .98), (-1.02, 3.2, .4), (-.6, 3.1, .36), (-.15, 3.0, .78)], .016, "RF_Rubber", 8)
    lamp_post(p, -1.02, 3.40, 1.3, 1.25, (0, -1))
    # wellhead under the horse head: casing, spools, tee, stuffing box
    w = Vector((0, -3.0, 0))
    p.cyl(w + Vector((0, 0, -.5)), w + Vector((0, 0, .10)), .24, "OI_Pipe", 30)
    p.lathe([(.60, -.06), (.55, .05), (.40, .075), (.26, .07)], "RF_Concrete", 26, m=T(*w), cap=(False, False))
    flange(p, w + Vector((0, 0, .13)), (0, 0, 1), .27, n=12)
    p.lathe([(.17, .15), (.19, .20), (.19, .40), (.17, .44)], "RF_Dark", 28, m=T(*w))
    flange(p, w + Vector((0, 0, .47)), (0, 0, 1), .23, n=10)
    p.lathe([(.12, .49), (.13, .55), (.13, .86), (.10, .92)], "RF_Dark", 24, m=T(*w))
    p.lathe([(.10, .90), (.115, .93), (.115, 1.02), (.075, 1.06), (.075, 1.16), (.095, 1.17), (.095, 1.24), (.04, 1.27)], "RF_Steel", 24, m=T(*w))
    for s in (-1, 1):
        p.cyl(w + Vector((s * .10, 0, 1.205)), w + Vector((s * .20, 0, 1.205)), .012, "RF_Steel", 8)
    gauge(p, w + Vector((.0, -.145, .72)), (0, -1, 0))
    # flow line: out of the tee, down to a header along the front, to both sides and back along the skid
    valve(p, (0, -2.0, ZP), (0, 1, 0), r=.10)
    pipe(p, [(0, -2.87, .72), (0, -2.45, .72), (0, -2.45, ZP), (0, -2.24, ZP)], .075, .12)
    pipe(p, [(0, -2.26, ZP), (0, -2.2, ZP)], .10)
    pipe(p, [(0, -1.80, ZP), (0, -1.68, ZP), (-.92, -1.68, ZP), (-.92, 3.10, ZP), (0, 3.10, ZP), (0, 3.44, ZP)][:2] + [(0, -1.62, ZP)], .10, .05, welds=False)
    p.lathe([(.02, -.18), (.12, -.15), (.17, 0), (.12, .15), (.02, .18)], "RF_Dark", 26, m=T(0, -1.55, ZP))
    for s in (-1, 1):
        pipe(p, [(s * .10, -1.55, ZP), (s * 1.02, -1.55, ZP), (s * 1.02, -2.0, ZP), (s * 1.40, -2.0, ZP)], bend=.20)
        port(p, (s * 1.5, -2.0, ZP), (s, 0, 0))
    pipe(p, [(1.02, -1.55, ZP), (1.02, .9, ZP), (.98, .9, ZP)][:2], RP)
    pipe(p, [(1.02, .85, ZP), (1.02, 3.28, ZP), (0, 3.28, ZP), (0, 3.44, ZP)], RP, .09)
    port(p, (0, 3.5, ZP), (0, 1, 0))
    p.cyl((1.02, .55, ZP), (1.02, .95, ZP), RP * 1.18, "RF_Dark", 24)
    for y in (-.6, 2.0):
        saddle(p, (1.02, y, ZP), (0, 1, 0), base=0)
    for x, y, z, sx, sy, sz in ((0, 0.75, .45, 1.5, 5.2, .9), (0, -.3, 2.0, .9, 1.4, 3.4), (0, 1.9, 1.5, 2.4, 1.8, 1.4), (0, -3.0, .6, .55, .55, 1.2), (0, -1.9, .3, 3.0, .9, .6), (1.02, 1, .3, .3, 5, .6)):
        with p.at(T(x, y, z)):
            p.hull([(a * sx / 2, b * sy / 2, c * sz / 2) for a in (-1, 1) for b in (-1, 1) for c in (-1, 1)])

    # ---- moving parts, all at the middle of the stroke: beam level, crank straight up
    p.part("Beam", tuple(piv))
    with p.at(T(*piv)):
        p.ibeam((0, -2.15, .02), (0, JACK["tail"] + .16, .02), .22, .40, "OI_Oxide", tw=.014, tf=.022)
        for y in (-1.75, -1.2, -.6, 0, .6, 1.2, 1.75):
            for s in (-1, 1):
                p.box((s * .058, y, .02), (.10, .012, .35), "OI_Oxide", 0.002)
        p.box((0, 0, -.21), (.30, .55, .04), "RF_Dark", 0.005)
        p.cyl((-.26, 0, 0), (.26, 0, 0), .055, "RF_Steel", 20)
        p.box((0, 0, -.10), (.24, .22, .20), "RF_Dark", 0.01)
        # horse head: a curved face of the reach's radius, cheek plates with lightening holes, ribs
        rr = JACK["reach"]
        A = [math.radians(v) for v in range(-26, 27, 4)]
        out = [(-rr * math.cos(a), rr * math.sin(a)) for a in A]
        inn = [(-1.92, .30), (-1.92, -.30)]
        for s in (-1, 1):
            prof = [(x, z) for x, z in out] + [(-1.98, .36), (-1.90, .24), (-1.90, -.24), (-1.98, -.36)]
            p.prism(prof, .014, "OI_Oxide", T(s * .16, 0, 0) @ R(0, 0, 90), 0.003)
            for k in range(-2, 3):
                p.bolt((s * .168, -2.02, k * .10), (s, 0, 0), .018, "RF_Steel")
        del inn
        for a, b in zip(A, A[1:]):
            u, v = Vector((0, -rr * math.cos(a), rr * math.sin(a))), Vector((0, -rr * math.cos(b), rr * math.sin(b)))
            d = v - u
            with p.at(T(*((u + v) / 2)) @ R(math.degrees(math.atan2(d.z, d.y)) - 0, 0, 0)):
                p.box((0, 0, 0), (.35, d.length + .004, .02), "OI_Oxide", 0.001)
                for s in (-1, 1):
                    p.box((s * .11, 0, .014 if d.z * -1 > 0 else -.014), (.018, d.length + .004, .02), "OI_Oxide", 0)
        for z in (-.62, 0, .62):
            p.box((0, -2.33, z), (.31, .45, .012), "OI_Oxide", 0.002)
        # tail bearing
        p.box((0, JACK["tail"], .24), (.20, .26, .06), "RF_Dark", 0.005)
        p.box((0, JACK["tail"], -.24), (.22, .28, .10), "RF_Dark", 0.008)
        p.cyl((-.20, JACK["tail"], -.24), (.20, JACK["tail"], -.24), .05, "RF_Steel", 18)
    p.part("Crank", tuple(sh))
    with p.at(T(*sh)):
        p.cyl((-.56, 0, 0), (.56, 0, 0), .065, "RF_Steel", 20)
        for s in (-1, 1):
            x = s * .47
            # arm from beyond the wrist pin to the counterweight
            p.prism([(-.13, -1.05), (.13, -1.05), (.15, -.2), (.12, .70), (.06, .78), (-.06, .78), (-.12, .70), (-.15, -.2)], .10, "RF_Dark", T(x, 0, 0) @ R(0, 0, 90), 0.008)
            for y in (-1, 1):
                p.prism([(y * .13, -1.12), (y * .13, -.38), (y * .24, -.30), (y * .47, -.52), (y * .50, -.84), (y * .36, -1.08)], .17, "OI_Tank", T(x + s * .02, 0, 0) @ R(0, 0, 90), 0.018)
                for zz in (-.95, -.62):
                    p.cyl((x + s * .10, y * .30, zz), (x + s * .125, y * .30, zz), .035, "RF_Steel", 6)
            for zz in (.33, .44, .55, .66):
                p.cyl((x - s * .052, 0, zz), (x + s * .053, 0, zz), .040, "RF_Steel" if zz == .55 else "RF_Rubber", 16)
            p.cyl((x, 0, .55), (x + s * .20, 0, .55), .038, "RF_Steel", 16)
            p.cyl((x + s * .20, 0, .55), (x + s * .225, 0, .55), .062, "RF_Steel", 6)
    # pitman: two rods from the equalizer to the wrist pins; pivot at the tail bearing, drawn hanging straight down
    p.part("Pitman", (0, piv.y + JACK["tail"], piv.z - .24))
    L = jack_pitman()
    with p.at(T(0, piv.y + JACK["tail"], piv.z - .24)):
        p.box((0, 0, -.10), (1.34, .15, .16), "OI_Oxide", 0.008)
        p.box((0, 0, -.02), (.26, .20, .12), "RF_Dark", 0.01)
        for s in (-1, 1):
            x = s * .605
            p.ibeam((x, 0, -.15), (x, 0, -L + .12), .10, .10, "OI_Oxide", up=(0, 1, 0))
            p.box((x, 0, -.15), (.13, .13, .14), "RF_Dark", 0.01)
            p.cyl((x - .055, 0, -L), (x + .055, 0, -L), .115, "RF_Dark", 24)
            p.cyl((x - .066, 0, -L), (x + .066, 0, -L), .062, "RF_Steel", 18)
            p.prism([(-.10, 0), (.10, 0), (.05, .22), (-.05, .22)], .07, "RF_Dark", T(x, 0, -L + .06) @ R(0, 0, 90), 0.006)
    # carrier bar and polished rod; the two bridle cables are their own metre-long piece, stretched to the head
    p.part("Rod", (0, piv.y - JACK["reach"], 2.35))
    with p.at(T(0, piv.y - JACK["reach"], 2.35)):
        p.box((0, 0, 0), (.42, .10, .12), "RF_Dark", 0.01)
        for s in (-1, 1):
            p.cyl((s * .11, 0, -.02), (s * .11, 0, .10), .030, "RF_Steel", 14)
            p.cyl((s * .11, 0, -.12), (s * .11, 0, -.06), .034, "RF_Steel", 6)
        p.box((0, 0, .10), (.09, .09, .10), "RF_Steel", 0.006)
        p.cyl((0, 0, -1.95), (0, 0, .22), .0185, "RF_Steel", 14)
    p.part("Cable", (0, piv.y - JACK["reach"], 0))
    for s in (-1, 1):
        p.cyl((s * .11, piv.y - JACK["reach"], 0), (s * .11, piv.y - JACK["reach"], 1), .011, "RF_Steel", 8, ch=0, cap=(False, False))
    p.body()


def jack_pitman():
    """The pitman's length: beam level when the crank stands straight across from the tail bearing."""
    y = JACK["pivot"][1] + JACK["tail"] - JACK["shaft"][1]
    z = JACK["pivot"][2] - .24 - JACK["shaft"][2]
    return math.sqrt(y * y + z * z + JACK["crank"] ** 2)


@piece("WaterPump", (2, 3))
def _(p):
    ox = "OI_Oxide"
    pad(p, 1.7, 2.2, .08, cy=.12)
    with p.structure():
        for s in (-1, 1):
            p.ibeam((s * .42, -.85, .17), (s * .42, 1.05, .17), .12, .16, ox)
        for y in (-.75, .1, .95):
            p.ibeam((-.4, y, .17), (.4, y, .17), .10, .14, ox)
    # volute pump: scroll, suction eye to the front, discharge up and back
    c = Vector((0, -.45, .62))
    n = 34
    rs = []
    for i in range(n + 1):
        a = -math.pi / 2 + 2 * math.pi * i / n
        w = .055 + .075 * i / n
        rr = .20 + w * .9
        m = Vector((math.cos(a), 0, math.sin(a)))
        rs.append([tuple(c + m * (rr + w * math.cos(b)) + Vector((0, w * 1.05 * math.sin(b), 0))) for b in (2 * math.pi * k / 12 for k in range(12))])
    p.rings(rs, "RF_Dark")
    p.cyl(c - Vector((0, .09, 0)), c + Vector((0, .09, 0)), .245, "RF_Dark", 32)
    flange(p, c + Vector((0, .10, 0)), (0, 1, 0), .235, n=12, mat="RF_Dark")
    p.lathe([(.16, 0), (.13, .10), (.075, .16), (.075, .34), (.11, .36), (.11, .40)], "RF_Dark", 24, m=T(*(c + Vector((0, .12, 0)))) @ R(-90, 0, 0))
    p.prism([(-.20, -.38), (.20, -.38), (.13, 0), (-.13, 0)], .10, "RF_Dark", T(0, -.42, .62), 0.008)
    p.prism([(-.16, -.38), (.16, -.38), (.09, -.05), (-.09, -.05)], .08, "RF_Dark", T(0, -.10, .62), 0.008)
    # coupling guard and motor
    p.cyl((0, -.02, .62), (0, .14, .62), .12, "OI_Oxide", 20)
    motor(p, (0, .50, .62), (0, -1, 0), .22, .56)
    p.box((0, .5, .33), (.52, .60, .12), ox, 0.006)
    # suction: flange, eccentric reducer, ribbed hose over the bank with a float and strainer
    flange(p, c + Vector((0, -.22, 0)), (0, -1, 0), .19)
    p.cyl(c + Vector((0, -.09, 0)), c + Vector((0, -.20, 0)), .11, "RF_Dark", 24)
    path = [(0, -.70, .62), (0, -.95, .60), (.03, -1.28, .36), (.08, -1.75, .12), (.05, -2.4, .08), (-.06, -3.1, .04), (-.05, -3.8, -.25), (0, -4.3, -.7)]
    p.tube(path, .115, "RF_Rubber", 18)
    P = [Vector(q) for q in path]
    acc = 0
    for a, b in zip(P, P[1:]):
        d = b - a
        for k in range(int(d.length / .085)):
            ring(p, a + d * (k + .5) * .085 / d.length, d, .116, .011, "RF_Rubber", 16, 5)
        acc += d.length
    p.cyl((0, -.72, .62), (0, -.82, .615), .13, "RF_Steel", 24)
    for y, z in ((-2.4, .08), (-3.1, .04)):
        ring(p, (P[4].x if y > -3 else P[5].x, y, z), (0, 1, 0), .125, .016, "RF_Steel", 20, 6)
    # discharge riser to a manifold: check valve, gate valve, gauge, one way back and both sides
    top = .62 + .20 + .13
    pipe(p, [(.285, -.45, top - .42), (.285, -.45, 1.02), (.285, .30, 1.02)], .10, .16)
    joint(p, (.285, -.45, .80), (0, 0, 1), .10)
    valve(p, (.285, .10, 1.02), (0, 1, 0), r=.10, h=.50)
    pipe(p, [(.285, .33, 1.02), (.285, 1.0, 1.02), (.285, 1.0, ZP + .1)], .10, .16)
    gauge(p, (.285, .62, 1.17), (0, 0, 1))
    p.cyl((.285, .62, 1.10), (.285, .62, 1.18), .014, "RF_Copper", 10)
    pipe(p, [(-.9, 1.0, ZP), (.9, 1.0, ZP)])
    p.lathe([(.02, -.19), (.13, -.15), (.18, 0), (.13, .15), (.11, .2)], "RF_Dark", 28, m=T(.285, 1.0, ZP))
    p.cyl((-.62, 1.0, ZP), (-.38, 1.0, ZP), RP * 1.2, "RF_Dark", 24)
    pipe(p, [(-.5, 1.05, ZP), (-.5, 1.42, ZP)])
    port(p, (-.5, 1.5, ZP), (0, 1, 0))
    port(p, (-1.0, 1.0, ZP), (-1, 0, 0))
    port(p, (1.0, 1.0, ZP), (1, 0, 0))
    elec_box(p, (-.62, .10, 1.12), (.34, .18, .46), yaw=-90)
    p.box((-.60, .10, .52), (.06, .06, .9), ox, 0.004)
    p.tube([(-.60, .10, .88), (-.58, .2, .55), (-.32, .45, .72), (-.2, .5, .72)], .015, "RF_Rubber", 8)
    # a rain hood over the motor, patched sheet on four rods
    for x in (-.36, .36):
        for y in (.18, .86):
            p.cyl((x, y, .24), (x, y, 1.18 if x < 0 else .92), .013, "RF_Galv", 8)
    p.hull([(x, y, z) for x in (-.7, .7) for y in (-.9, 1.05) for z in (0, 1.05)])
    p.hull([(x, y, z) for x in (-1, 1) for y in (.85, 1.5) for z in (0, .5)])


def cone_roof(p, r, z, rise, mat="OI_Tank"):
    p.lathe([(r + .05, z - .05), (r + .05, z), (r, z + .01), (r * .66, z + rise * .36), (r * .33, z + rise * .70), (.20, z + rise)], mat, 72, cap=(False, True))
    for i in range(14):
        a = 2 * math.pi * i / 14
        u = Vector((r * math.cos(a), r * math.sin(a), z + .016))
        v = Vector((.2 * math.cos(a), .2 * math.sin(a), z + rise + .004))
        p.tube([u, v], .007, mat + "Edge", 5)


def vent(p, c):
    x, y, z = c
    p.cyl((x, y, z), (x, y, z + .30), .07, "OI_Pipe", 18)
    flange(p, (x, y, z + .20), (0, 0, 1), .13, n=6)
    p.lathe([(.08, .30), (.17, .33), (.17, .40), (.02, .47)], "RF_Dark", 20, m=T(x, y, z))


def side_line(p, r, y, name_r=RP):
    """Where a tank's pipe leaves its foot: nozzle, valve, port on the footprint's edge (y = +-2.5)."""
    s = 1 if y > 0 else -1
    pipe(p, [(0, s * (r - .1), ZP), (0, s * 2.42, ZP)] if abs(y) - r < .8 else [(0, s * (r - .1), ZP), (0, s * 2.42, ZP)])
    port(p, (0, y, ZP), (0, s, 0))
    disc(p, (0, s * (r + .004), ZP), (0, 1, 0), RP + .13, .014, "OI_Oxide", 28)
    spin(p, (0, s * (r + .012), ZP), (0, 1, 0), 10, RP + .10, lambda a, o: p.bolt(a, (0, s, 0), .011, "RF_Steel"))


@piece("CrudeTank", (5, 5))
def _(p):
    r, h = 1.98, 3.15
    pad(p, 4.7, 4.7, .10, curb=False)
    p.lathe([(r + .28, .08), (r + .22, .17), (r + .02, .18)], "RF_Concrete", 48, cap=(False, False))
    m = T(0, 0, .16)
    seams(p, r, .02, h, 4, 7, "OI_Oxide", rivets=True, m=m)
    p.lathe([(r + .07, .0), (r + .07, .018), (r - .01, .02)], "OI_Oxide", 72, m=m, cap=(True, False))
    ring(p, (0, 0, .16 + h), (0, 0, 1), r + .02, .035, "OI_Oxide", 72, 8)
    cone_roof(p, r, .16 + h, .42, "OI_Oxide")
    for a, z, w, q in ((-1.05, 1.1, .8, .62), (-2.25, 2.3, .55, .5), (.35, 1.7, .9, .5), (2.3, .75, .7, .7), (1.2, 2.55, .5, .42)):
        patch(p, r, a, z + .16, w, q, "OI_Tank" if w > .6 else "RF_Galv")
    manway(p, r, -2.0, .82, mat="OI_Oxide")
    ladder(p, r * math.cos(-.62), r * math.sin(-.62), .12, h + .16, (math.cos(-.62), math.sin(-.62)), cage=False)
    vent(p, (.35, .3, h + .46))
    # hatch and gauge float: a board with a pointer on wires
    p.cyl((1.1, -.8, h + .22), (1.1, -.8, h + .42), .22, "OI_Oxide", 24)
    p.box((1.1, -.8, h + .45), (.50, .50, .03), "RF_Galv", 0.004)
    a = -1.45
    for k in range(11):
        z = .5 + k * .25
        c = Vector(((r + .05) * math.cos(a), (r + .05) * math.sin(a), z))
        p.box(c, (.20 if k % 2 == 0 else .14, .008, .018), "RF_Dark", 0, rot=(0, 0, math.degrees(a) + 90))
    p.box(((r + .04) * math.cos(a), (r + .04) * math.sin(a), 1.75), (.30, .012, 2.75), "OI_Tank", 0.002, rot=(0, 0, math.degrees(a) + 90))
    p.box(((r + .07) * math.cos(a), (r + .07) * math.sin(a), 1.9), (.22, .02, .05), "RF_Copper", 0.003, rot=(0, 0, math.degrees(a) + 90))
    for s in (-1, 1):
        side_line(p, r, s * 2.5)
    # drum filling: a stub with a small valve and a drip tray on the front
    q = Vector((r * math.cos(-1.0), r * math.sin(-1.0), .85))
    d = Vector((math.cos(-1.0), math.sin(-1.0), 0))
    pipe(p, [q - d * .05, q + d * .30, q + d * .30 - Vector((0, 0, .25))], .05, .08)
    valve(p, q + d * .16, d, r=.045)
    e = q + d * .32
    p.lathe([(.30, .10), (.31, .20), (.29, .20), (.28, .12)], "RF_Dark", 20, m=T(e.x, e.y, 0))
    p.lathe([(.28, .125), (.02, .127)], "OI_Tar", 20, m=T(e.x, e.y, 0), cap=(False, True))
    # black runs under the hatch and the filling pipe
    for a0, w, q0 in ((-.98, .22, 1.0), (-.80, .13, 1.6)):
        patch(p, r + .002, a0, .16 + q0 / 2, w, q0 * .98, "OI_Tar")
    n = 16
    p.hull([(r * 1.04 * math.cos(2 * math.pi * k / n), r * 1.04 * math.sin(2 * math.pi * k / n), z) for k in range(n) for z in (0, h + .5)])


@piece("FuelTank", (5, 5))
def _(p):
    r, h = 1.98, 3.3
    pad(p, 4.7, 4.7, .10)
    p.lathe([(r + .28, .08), (r + .22, .17), (r + .02, .18)], "RF_Concrete", 48, cap=(False, False))
    m = T(0, 0, .16)
    seams(p, r, .02, h, 3, 5, "OI_Tank", m=m)
    ring(p, (0, 0, .16 + h), (0, 0, 1), r + .02, .035, "OI_Tank", 72, 8)
    cone_roof(p, r, .16 + h, .36)
    # stairs winding up the shell
    a0, a1, n = -.55, 1.75, 17
    pts = []
    for i in range(n):
        a = a0 + (a1 - a0) * i / (n - 1)
        z = .28 + (h - .02) * i / (n - 1)
        rr = r + .34
        c = (rr * math.cos(a), rr * math.sin(a), z)
        with p.at(T(*c) @ R(0, 0, math.degrees(a))):
            p.box((0, 0, 0), (.60, .23, .03), "RF_Galv", 0.003)
            for k in range(6):
                p.box((-.25 + .1 * k, 0, .018), (.012, .20, .006), "RF_Galv", 0)
            p.box((-.30, 0, -.10), (.02, .05, .22), "RF_Galv", 0.002)
        pts.append(((r + .62) * math.cos(a), (r + .62) * math.sin(a), z))
        if i % 2 == 0:
            p.cyl(pts[-1], Vector(pts[-1]) + Vector((0, 0, 1.0)), .018, "RF_Galv", 8, ch=0)
    for zz in (1.0, .52):
        p.tube([(x, y, z + zz) for x, y, z in pts], .018, "RF_Galv", 8, bend=.05)
    p.tube([(x, y, z - .05) for x, y, z in pts], .03, "RF_Galv", 6, bend=.05)
    rail(p, [((r - .08) * math.cos(a1 + .15 + 2 * math.pi * k / 18), (r - .08) * math.sin(a1 + .15 + 2 * math.pi * k / 18), .18 + h) for k in range(17)], .95, 2.0)
    vent(p, (-.3, .35, h + .44))
    vent(p, (.45, -.2, h + .42))
    manway(p, r, -2.2, .85)
    for a, z, w, q in ((-1.25, 2.5, .7, .45), (2.7, 1.3, .8, .55)):
        patch(p, r, a, z, w, q, "OI_Oxide")
    # cooling water ring with sprinklers, fed from a dry riser
    ring(p, (0, 0, h + .02), (0, 0, 1), r + .10, .025, "OI_Oxide", 60, 8)
    for k in range(12):
        a = 2 * math.pi * k / 12
        p.cyl(((r + .10) * math.cos(a), (r + .10) * math.sin(a), h + .01), ((r + .06) * math.cos(a), (r + .06) * math.sin(a), h - .07), .014, "RF_Copper", 8)
        p.box(((r + .05) * math.cos(a), (r + .05) * math.sin(a), h + .02), (.12, .03, .012), "RF_Galv", 0.001, rot=(0, 0, math.degrees(a)))
    p.tube([((r + .10) * math.cos(2.9), (r + .10) * math.sin(2.9), h), ((r + .10) * math.cos(2.9), (r + .10) * math.sin(2.9), .3)], .03, "OI_Oxide", 10)
    gauge(p, (r * math.cos(-1.75), r * math.sin(-1.75), 1.5), (math.cos(-1.75), math.sin(-1.75), 0), .10)
    for s in (-1, 1):
        side_line(p, r, s * 2.5)
    k = 16
    p.hull([(r * 1.04 * math.cos(2 * math.pi * i / k), r * 1.04 * math.sin(2 * math.pi * i / k), z) for i in range(k) for z in (0, h + .5)])


def bullet(p, c, ax, r, L, mat="OI_Tank", bands=3, seg=48):
    """A lying pressure vessel: shell in rings with weld beads, dished ends."""
    q = Vector(ax).to_track_quat("Z", "Y").to_matrix().to_4x4()
    d = r * .42
    with p.at(T(*c) @ q):
        dome = [(r * math.cos(t), d * math.sin(t)) for t in (math.pi / 2 * k / 7 for k in range(8))]
        prof = [(a, -L / 2 - b) for a, b in dome[::-1]] + [(a, L / 2 + b) for a, b in dome]
        p.lathe(prof, mat, seg)
        for i in range(bands + 1):
            ring(p, (0, 0, -L / 2 + L * i / bands), (0, 0, 1), r, .007, mat + "Edge" if mat + "Edge" in rflib.MATS else mat, seg, 6)


@piece("FuelTankSmall", (2, 4))
def _(p):
    r, L, z = .72, 2.55, 1.72
    bullet(p, (0, .05, z), (0, 1, 0), r, L)
    with p.structure():
        for y in (-.95, 1.05):
            for s in (-1, 1):
                p.ibeam((s * .70, y, .06), (s * .52, y, z - .42), .10, .12, "OI_Oxide", up=(0, 1, 0))
                p.box((s * .70, y, .05), (.30, .30, .12), "RF_Concrete", 0.015)
            p.box((0, y, z - .62), (1.18, .10, .10), "OI_Oxide", 0.004)
            p.prism([(-.60, -.30), (.60, -.30), (.62, .0)] + [((r + .02) * math.sin(t), -(r + .02) * math.cos(t) + .60) for t in (math.pi * k / 24 for k in range(9, -10, -1))] + [(-.62, .0)], .09, "OI_Oxide", T(0, y, z - .60), 0.004)
    for s in (-1, 1):
        for a, b in ((0, 1), (1, 0)):
            ya, yb = (-.95, 1.05) if a == 0 else (1.05, -.95)
            p.tube([(s * .69, ya, .30), (s * .57, yb, z - .62)], .014, "RF_Steel", 8)
    manway(p, r, 0, 0, .0001) if False else None
    p.cyl((0, -.4, z + r - .05), (0, -.4, z + r + .14), .21, "OI_Tank", 28)
    flange(p, (0, -.4, z + r + .16), (0, 0, 1), .27, n=12, blind=True)
    vent(p, (0, .8, z + r - .03))
    ladder(p, .0, -1.55, .05, z + r - .1, (0, -1), .40, cage=False)
    p.box((0, .15, z + r + .10), (.44, 2.1, .03), "RF_Galv", 0.003)
    for k in range(20):
        p.box((0, -.85 + .105 * k, z + r + .12), (.40, .02, .012), "RF_Galv", 0)
    rail(p, [(.26, -.85, z + r + .11), (.26, 1.2, z + r + .11), (-.26, 1.2, z + r + .11), (-.26, -.85, z + r + .11)], .9, 1.05)
    # bottom outlet to both ports
    for s, x, y in ((1, -.5, 2.0), (-1, .5, -2.0)):
        pipe(p, [(0, s * .55, z - r + .03), (0, s * .55, .62), (0, s * .55, ZP), (x, s * .55, ZP)][:1] + [(0, s * .55, ZP), (x, s * .55, ZP), (x, s * 1.92, ZP)], bend=.18)
        port(p, (x, y, ZP), (0, s, 0))
    valve(p, (0, .55, .66), (0, 0, 1), (-1, 0, 0), h=.46)
    # filling hose on its hook for drums
    p.box((.66, .2, 1.05), (.05, .30, .40), "OI_Oxide", 0.004)
    ring(p, (.76, .2, .98), (1, .1, 0), .26, .024, "RF_Rubber", 28, 8)
    ring(p, (.80, .2, .97), (1, -.1, 0), .24, .024, "RF_Rubber", 28, 8)
    p.box((.72, .2, 1.20), (.10, .06, .05), "RF_Steel", 0.004)
    p.tube([(.40, -.1, 1.1), (.55, 0, .95), (.70, .08, .75), (.80, .2, .71)], .024, "RF_Rubber", 8)
    gauge(p, (0, -1.52, z + .15), (0, -1, 0), .08)
    with p.at(T(0, 0, 0)):
        patch(p, r, -.6, -.35, .5, .4, "OI_Oxide", m=T(0, 0, z) @ R(-90, 0, 0))
        patch(p, r, 2.6, .55, .6, .5, "RF_Galv", m=T(0, 0, z) @ R(-90, 0, 0))
    p.hull([(x, y, zz) for x in (-.72, .72) for y in (-1.5, 1.6) for zz in (.95, 2.5)])
    for y in (-.95, 1.05):
        p.hull([(x, y + d, zz) for x in (-.8, .8) for d in (-.12, .12) for zz in (0, 1.2)])


@piece("GasTank", (5, 5))
def _(p):
    r, z = 1.72, 2.62
    pad(p, 4.7, 4.7, .10)
    prof = [(r * math.cos(t), r * math.sin(t)) for t in (math.radians(v) for v in range(-90, 91, 6))]
    p.lathe(prof, "OI_Tank", 64, m=T(0, 0, z))
    for v in (-45, 0, 45):
        t = math.radians(v)
        ring(p, (0, 0, z + r * math.sin(t)), (0, 0, 1), r * math.cos(t), .008, "OI_TankEdge", 64, 6)
    for i in range(10):                                   # upright welds between the petals, each course shifted
        for lo, hi, off in ((-45, 0, 0), (0, 45, .5)):
            a = 2 * math.pi * (i + off) / 10
            p.tube([(r * 1.001 * math.cos(math.radians(v)) * math.cos(a), r * 1.001 * math.cos(math.radians(v)) * math.sin(a), z + r * 1.001 * math.sin(math.radians(v))) for v in range(lo, hi + 1, 9)], .008, "OI_TankEdge", 5)
    legs = 8
    for i in range(legs):
        a = 2 * math.pi * (i + .5) / legs
        d = Vector((math.cos(a), math.sin(a), 0))
        c = d * (r - .04)
        p.box((c.x, c.y, .16), (.36, .36, .16), "RF_Concrete", 0.02, rot=(0, 0, math.degrees(a)))
        with p.structure():
            p.cyl((c.x, c.y, .22), (c.x, c.y, z + .22), .095, "OI_Oxide", 20)
        disc(p, (c.x, c.y, .255), (0, 0, 1), .17, .03, "OI_Oxide", 20)
        spin(p, (c.x, c.y, .27), (0, 0, 1), 6, .135, lambda q, o: p.bolt(q, (0, 0, 1), .014, "RF_Steel"))
        p.lathe([(.098, z + .20), (.10, z + .24), (.05, z + .30), (.01, z + .31)], "OI_Oxide", 20, m=T(c.x, c.y, 0))
        b = 2 * math.pi * (i + 1.5) / legs
        e = Vector((math.cos(b), math.sin(b), 0)) * (r - .04)
        for u, v in ((.45, 1.75), (1.75, .45)):
            p.tube([(c.x, c.y, u), (e.x, e.y, v)], .015, "RF_Steel", 8)
        m_ = (c + e) / 2
        disc(p, (m_.x, m_.y, 1.10), tuple(m_.normalized()), .07, .02, "OI_Oxide", 14)
    # crown platform with safety valves, a ladder up to it, the equator walk
    ring_floor(p, z + .02, r + .05, r + .62, 200, 340)
    ladder(p, (r + .62) * math.cos(math.radians(270)), (r + .62) * math.sin(math.radians(270)) - .02, .1, z + .05, (0, -1), cage=True)
    a = math.radians(205)
    st = [(r * 1.02 * math.cos(math.radians(v)) * math.cos(a), r * 1.02 * math.cos(math.radians(v)) * math.sin(a), z + r * 1.02 * math.sin(math.radians(v))) for v in range(0, 73, 8)]
    d = Vector((-math.sin(a), math.cos(a), 0))
    for s in (-1, 1):
        p.tube([tuple(Vector(q) + d * s * .22) for q in st], .018, "RF_Galv", 8, bend=.05)
        p.tube([tuple(Vector(q) + d * s * .26 + (Vector(q) - Vector((0, 0, z))).normalized() * .75) for q in st], .016, "RF_Galv", 8, bend=.05)
    for q, q2 in zip(st, st[1:]):
        for k in range(3):
            e = Vector(q).lerp(Vector(q2), k / 3)
            p.cyl(e - d * .22, e + d * .22, .012, "RF_Galv", 6, ch=0)
    grating(p, (0, 0, z + r + .10), (1.3, 1.3))
    rail(p, [(-.65, -.65, z + r + .1), (.65, -.65, z + r + .1), (.65, .65, z + r + .1), (-.65, .65, z + r + .1)], .95, .65, closed=True)
    for x in (-.3, .3):
        p.cyl((x, .1, z + r - .05), (x, .1, z + r + .35), .05, "OI_Pipe", 16)
        flange(p, (x, .1, z + r + .30), (0, 0, 1), .10, n=6)
        p.lathe([(.06, .35), (.075, .45), (.055, .62), (.03, .66)], "RF_Copper", 16, m=T(x, .1, z + r))
        p.tube([(x, .1, z + r + .45), (x + .18, .1, z + r + .45), (x + .18, .1, z + r + 1.5)], .035, "OI_Pipe", 12, bend=.07)
    pipe(p, [(0, 0, z - r + .05), (0, 0, ZP + .16)], .10)
    p.lathe([(.02, -.19), (.13, -.15), (.18, 0), (.13, .15), (.11, .2)], "RF_Dark", 28, m=T(0, 0, ZP))
    for s in (-1, 1):
        pipe(p, [(0, s * .1, ZP), (0, s * 2.42, ZP)])
        port(p, (0, s * 2.5, ZP), (0, s, 0))
        saddle(p, (0, s * 1.95, ZP), (0, 1, 0), base=.10)
    valve(p, (0, 1.2, ZP), (0, 1, 0))
    gauge(p, (.0, -r * 1.0 * math.cos(math.radians(20)), z - r * math.sin(math.radians(20))), (0, -1, -.36), .09)
    patch(p, r * .985, -1.1, .2, .5, .4, "OI_Oxide", m=T(0, 0, z))
    p.hull([(1.75 * math.cos(2 * math.pi * k / 14) * q, 1.75 * math.sin(2 * math.pi * k / 14) * q, zz) for k in range(14) for zz, q in ((0, 1), (3.0, 1), (4.3, .4))])


@piece("GasPowerPlant", (4, 7))
def _(p):
    ox, tk = "OI_Oxide", "OI_Tank"
    pad(p, 3.9, 6.9, .12)
    with p.structure():
        for s in (-1, 1):
            p.ibeam((s * .95, -3.2, .24), (s * .95, 3.0, .24), .18, .24, ox)
        for y in (-3.0, -2.0, -1.0, 0, 1.0, 2.0, 2.9):
            p.ibeam((-.9, y, .24), (.9, y, .24), .12, .18, ox)
    # turbine enclosure: ribbed container panels, doors with louvres
    x0, y0, y1, z1 = 1.12, -.75, 2.35, 2.45
    for s in (-1, 1):
        n = 26
        for k in range(n):
            y = y0 + (y1 - y0) * (k + .5) / n
            p.box((s * (x0 - (.018 if k % 2 else 0)), y, 1.42), (.012, (y1 - y0) / n + .012, z1 - .42), tk, 0.002)
        for z in (.40, z1):
            p.box((s * x0, (y0 + y1) / 2, z), (.07, y1 - y0 + .06, .09), tk, 0.006)
        for y in (y0, .75, y1):
            p.box((s * (x0 + .012), y, 1.42), (.06, .09, z1 - .4), tk, 0.006)
        for y in (.05, 1.55):
            p.box((s * (x0 + .018), y, 1.32), (.03, .86, 1.72), tk, 0.006)
            slots_side(p, (s * (x0 + .034), y, 1.75), .62, .55, 9, s)
            for z in (.75, 1.9):
                p.cyl((s * (x0 + .04), y - .41, z - .05), (s * (x0 + .04), y - .41, z + .05), .016, "RF_Steel", 8)
            p.tube([(s * (x0 + .04), y + .34, 1.18), (s * (x0 + .085), y + .34, 1.18), (s * (x0 + .085), y + .34, 1.32), (s * (x0 + .04), y + .34, 1.32)], .010, "RF_Steel", 6, bend=.02)
    for y, sg in ((y0, -1), (y1, 1)):
        p.box((0, y, 1.42), (2 * x0, .05, z1 - .40), tk, 0.004)
        for k in range(12):
            p.box((-x0 + .09 + .187 * k, y + sg * .03, 1.42), (.09, .02, z1 - .5), tk, 0.004)
    p.box((0, (y0 + y1) / 2, z1 + .03), (2 * x0 + .10, y1 - y0 + .10, .06), tk, 0.008)
    for y in (-.3, .3, .9, 1.5, 2.1):
        p.box((0, y, z1 + .075), (2 * x0, .05, .04), tk, 0.004)
    # air intake house on the roof at the back: weather hoods over filter panels
    p.box((0, 1.55, z1 + .95), (1.95, 1.45, 1.25), tk, 0.012)
    for s in (-1, 1):
        for i in range(3):
            z = z1 + .55 + .38 * i
            for j in range(2):
                y = 1.2 + .70 * j
                p.box((s * .985, y, z), (.02, .62, .28), "RF_Fabric", 0.003)
                for k in range(9):
                    p.box((s * 1.0, y - .28 + .07 * k, z), (.02, .010, .27), "RF_Galv", 0)
            p.box((s * 1.12, 1.55, z + .20), (.34, 1.45, .012), "RF_Galv", 0.002, rot=(0, s * 32, 0))
            for yy in (.84, 2.26):
                p.prism([(0, 0), (s * .28, -.17), (0, -.17)], .008, "RF_Galv", T(s * .98, yy, z + .285), 0.001)
    p.box((0, 1.55, z1 + 1.60), (2.1, 1.6, .05), tk, 0.008)
    ladder(p, .0, 2.30, .3, z1 + 1.55, (0, 1), .42, cage=False)
    # exhaust: diffuser, silencer, stack with a scorched lip
    p.box((0, -.35, z1 + .30), (1.0, .9, .55), "OI_Burnt", 0.012)
    p.cyl((0, -.35, z1 + .55), (0, -.35, z1 + 1.0), .52, "RF_Galv", 36, r2=.44)
    seams(p, .44, z1 + .98, z1 + 2.55, 3, 2, tk, m=T(0, -.35, 0))
    p.lathe([(.44, z1 + 2.55), (.46, z1 + 2.62), (.46, z1 + 3.05), (.40, z1 + 3.05), (.395, z1 + 2.3)], "OI_Burnt", 40, m=T(0, -.35, 0), cap=(False, True))
    for a in (45, 165, 285):
        c = Vector((.45 * math.cos(math.radians(a)), .45 * math.sin(math.radians(a)) - .35, z1 + 2.3))
        e = Vector((.95 * math.cos(math.radians(a)), .85 * math.sin(math.radians(a)) + .1, z1 + .08))
        p.tube([c, e], .007, "RF_Steel", 6)
        p.cyl(c.lerp(e, .5), c.lerp(e, .56), .016, "RF_Steel", 8)
    ring(p, (0, -.35, z1 + 1.8), (0, 0, 1), .455, .02, "RF_Dark", 36, 6)
    # generator with its cooler box, shaft cover
    g = -1.85
    p.cyl((0, g - .85, 1.05), (0, g + .75, 1.05), .66, tk, 48)
    for i in range(24):
        a = math.radians(15 * i)
        if math.sin(a) > -.75:
            with p.at(T(0, 0, 1.05) @ R(0, -math.degrees(a), 0)):
                p.box((.685, g - .05, 0), (.06, 1.36, .014), tk, 0.002)
    for y in (g - .85, g + .75):
        ring(p, (0, y, 1.05), (0, 1, 0), .67, .035, tk, 48, 8)
        spin(p, (0, y - .04 if y < g else y + .04, 1.05), (0, 1, 0), 18, .64, lambda q, o, y=y: p.bolt(q, (0, -1 if y < g else 1, 0), .015, "RF_Steel"))
    p.lathe([(.60, 0), (.50, .16), (.24, .22), (.24, .36), (.10, .40)], tk, 40, m=T(0, g - .86, 1.05) @ R(90, 0, 0))
    for k in range(12):
        a = 2 * math.pi * k / 12
        with p.at(T(0, g - 1.0, 1.05) @ R(0, math.degrees(a), 0)):
            p.box((.40, 0, 0), (.16, .02, .05), "RF_Dark", 0.004, rot=(0, 0, 18))
    p.cyl((0, g + .75, 1.05), (0, y0, 1.05), .20, ox, 24)
    for s in (-1, 1):
        p.box((s * .58, g, .50), (.24, 1.2, .30), ox, 0.01)
    p.box((0, g, 1.92), (.95, 1.0, .42), tk, 0.012)
    slots_front(p, (0, g - .505, 1.92), .75, .30, 6)
    # transformer: tank, radiator fins, three bushings; and the switch cabinet
    tx, ty = 1.42, -2.55
    p.box((tx, ty, .72), (.56, .80, .92), "RF_Graphite", 0.015)
    for k in range(9):
        p.box((tx + .38, ty - .34 + .085 * k, .72), (.20, .016, .74), "RF_Graphite", 0.003)
    for k in (-1, 0, 1):
        b = Vector((tx, ty + k * .25, 1.18))
        p.lathe([(.06, 0), (.06, .04)] + [q for i in range(5) for q in ((.030, .05 + .055 * i), (.062, .065 + .055 * i), (.058, .078 + .055 * i), (.032, .09 + .055 * i))] + [(.014, .34), (.014, .42)], "OI_Oxide", 18, m=T(*b))
        p.tube([b + Vector((0, 0, .40)), b + Vector((-.25, .1, .62)), (.42, g + .2 + k * .1, 2.18)], .014, "RF_Rubber", 8)
    elec_box(p, (-1.48, -2.2, .95), (.55, .36, 1.55), "RF_Graphite", yaw=-90)
    gauge(p, (-1.68, -2.35, 1.45), (-1, 0, 0), .06)
    p.tube([(-1.45, -2.0, .2), (-1.2, -1.6, .16), (-.5, -1.55, .2), (-.3, -1.6, .5)], .03, "RF_Rubber", 8)
    # gas: from either side through a filter pot and a shut-off to the turbine
    for s in (-1, 1):
        pipe(p, [(s * 1.92, 2.0, ZP), (s * 1.52, 2.0, ZP), (s * 1.52, 2.68, ZP), (s * .2, 2.68, ZP)], bend=.18)
        port(p, (s * 2.0, 2.0, ZP), (s, 0, 0))
    p.lathe([(.02, .10), (.19, .14), (.21, .22), (.21, .95), (.19, 1.02), (.05, 1.10)], ox, 28, m=T(0, 2.70, 0))
    flange(p, (0, 2.70, .84), (0, 0, 1), .26, n=10, mat=ox)
    pipe(p, [(.55, 2.68, ZP), (.55, 2.68, 1.15), (.55, 2.30, 1.15)], .085, .14)
    valve(p, (.55, 2.68, .72), (0, 0, 1), (0, 1, 0), r=.08, h=.42)
    gauge(p, (0, 2.92, .62), (0, 1, 0))
    lamp_post(p, 1.75, -3.25, .1, 2.7, (-1, .4))
    p.hull([(x, y, z) for x in (-1.18, 1.18) for y in (y0, y1 + .05) for z in (0, 4.1)])
    p.hull([(x, y, z) for x in (-.8, .8) for y in (-3.1, y0) for z in (0, 2.15)])
    p.hull([(x, y, z) for x in (1.1, 1.95) for y in (-3.0, -2.1) for z in (0, 1.55)])
    p.hull([(x, y, z) for x in (-1.75, -1.25) for y in (-2.55, -1.85) for z in (0, 1.75)])
    p.hull([(x, y, z) for x in (-2, 2) for y in (1.8, 2.95) for z in (0, .6)])


def slots_side(p, c, w, h, n, s):
    x, y, z = c
    p.box((x - s * .004, y, z), (.008, w + .04, h + .04), "RF_Dark", 0.001)
    for i in range(n):
        p.box((x + s * .008, y, z - h / 2 + h * (i + .5) / n), (.030, w, .006), "RF_Galv", 0, rot=(0, s * 35, 0))


def slots_front(p, c, w, h, n):
    x, y, z = c
    p.box((x, y + .002, z), (w + .04, .008, h + .04), "RF_Dark", 0.001)
    for i in range(n):
        p.box((x, y - .010, z - h / 2 + h * (i + .5) / n), (w, .030, .006), "RF_Galv", 0, rot=(35, 0, 0))


@piece("FuelPump", (1, 2))
def _(p):
    p.box((0, -.05, .06), (.92, 1.4, .16), "RF_Concrete", 0.02)
    for s in (-1, 1):                                # hoop guards against bumpers
        p.tube([(s * .40, -.62, .05), (s * .40, -.62, .62), (s * .12, -.62, .62), (s * .12, -.62, .05)], .032, "OI_Oxide", 12, bend=.12)
    c = "OI_Oxide"
    p.box((0, .05, .78), (.62, .42, 1.28), c, 0.02)
    p.box((0, .05, 1.52), (.70, .50, .22), "OI_Tank", 0.03)
    p.lathe([(.17, 0), (.18, .03), (.16, .06), (.02, .065)], "OI_Tank", 28, m=T(0, .05, 1.63))
    p.box((0, -.17, 1.13), (.50, .02, .34), "RF_Graphite", 0.006)
    for x, z, r in ((-.12, 1.17, .085), (.12, 1.17, .085), (0, 1.03, .03)):
        gauge(p, (x, -.18, z), (0, -1, 0), r)
    p.box((0, -.17, .58), (.50, .016, .56), "OI_Tank", 0.006)
    slots_front(p, (0, -.18, .42), .36, .16, 5)
    for x in (-.22, .22):
        for z in (.33, .83):
            p.bolt((x, -.178, z), (0, -1, 0), .010, "RF_Steel")
    # nozzle in its holster, hose in a loop
    p.box((.36, -.02, 1.02), (.10, .14, .22), "RF_Graphite", 0.008)
    p.tube([(.41, -.04, 1.16), (.45, -.06, 1.05), (.44, -.10, .93)], .022, "RF_Steel", 10)
    p.box((.43, -.03, 1.13), (.05, .10, .13), "RF_Dark", 0.012, rot=(18, 0, 0))
    p.tube([(.41, .02, 1.18), (.44, .20, 1.10), (.47, .28, .70), (.46, .16, .32), (.44, -.04, .28), (.42, -.12, .52), (.36, .02, .74), (.31, .10, .80)], .024, "RF_Rubber", 12)
    pipe(p, [(0, .26, .30), (0, .92, .30)])
    port(p, (0, 1.0, ZP), (0, 1, 0))
    p.box((0, .30, .30), (.34, .10, .34), "RF_Dark", 0.01)
    p.tube([(-.18, .28, .25), (-.22, .30, .9), (-.22, .28, 1.45)], .016, "OI_Pipe", 8)
    lamp_post(p, -.38, .34, .1, 2.25, (.3, -1))
    p.hull([(x, y, z) for x in (-.36, .48) for y in (-.2, .3) for z in (0, 1.7)])


def drum(p, c, mat, yaw=0.0, tar=False, dent=0.0, lying=False, plug="RF_Steel"):
    """A 200 litre steel drum: rolled hoops, chimes, sunk lid with its two bungs."""
    r, h = .286, .88
    m = T(*c) @ R(0, 0, yaw)
    if lying:
        m = T(c[0], c[1], c[2] + r) @ R(0, 0, yaw) @ R(90, 0, 0) @ T(0, 0, -h / 2)
    prof = [(r - .012, .012), (r + .003, .0), (r + .006, .010), (r, .022), (r, .10)]
    for z in (.29, .59):
        prof += [(r, z - .028), (r + .011, z - .010), (r + .011, z + .010), (r, z + .028)]
    prof += [(r, .78), (r, h - .022), (r + .006, h - .010), (r + .003, h), (r - .012, h - .002), (r - .014, h - .018)]
    rs, ms = [], []
    seg = 40
    for q in prof:
        ring_ = []
        for k in range(seg):
            a = 2 * math.pi * k / seg
            rr = q[0]
            if dent:
                rr -= dent * max(0.0, math.cos(a - 1.0)) ** 14 * math.exp(-((q[1] - .45) / .16) ** 2)
            ring_.append((rr * math.cos(a), rr * math.sin(a), q[1]))
        rs.append(ring_)
        ms.append(mat)
    with p.at(m):
        p.rings(rs, ms, (True, True))
        p.box((.0, -r + .02, h - .016), (.004, .004, .004), mat, 0)
        for x, rr in ((.18, .030), (-.18, .018)):
            p.cyl((x, 0, h - .020), (x, 0, h - .004), rr, plug, 16)
            p.box((x, 0, h - .001), (rr * 1.3, .008, .010), plug, 0.001)
        for k in (-1, 0, 1):
            p.box((0, .06 * k, h - .017), (.30 - .06 * abs(k), .010, .006), mat, 0.002)
        if tar:
            v, f = [], []
            n = 12
            rng = p.rng
            for i in range(n + 1):
                a = -.5 + 1.0 * i / n
                d = .10 + .30 * abs(math.sin(i * 1.7)) * rng.uniform(.5, 1.2)
                for z in (h - .012, h - .03, h - .03 - d * .5, h - .03 - d):
                    rr = r + (.0025 if z > h - .03 - d + .001 else .0005)
                    if abs(z - .59) < .03:
                        rr += .011
                    v.append((rr * math.cos(a), rr * math.sin(a), z))
            for i in range(n):
                for k in range(3):
                    f.append((4 * i + k + 1, 4 * i + 4 + k + 1, 4 * i + 4 + k, 4 * i + k))
            p.add(v, f, "OI_Tar")
            p.lathe([(.085, h - .0165), (.03, h - .013), (.01, h - .012)], "OI_Tar", 16, m=T(.20, .02, 0), cap=(False, True))


@piece("CrudeOil")
def _(p):
    drum(p, (0, 0, 0), "OI_Oxide", 20, tar=True, dent=.02)


@piece("Chemfuel")
def _(p):
    drum(p, (0, 0, 0), "RF_Olive", -35, dent=.012, plug="RF_Copper")
    # a stencilled band in the drum's own paint, scuffed off by handling
    ring(p, (0, 0, .44), (0, 0, 1), .2865, .003, "OI_Tank", 40, 4)
    ring(p, (0, 0, .47), (0, 0, 1), .2865, .003, "OI_Tank", 40, 4)


@piece("Plastic")
def _(p):
    # one woven sack of pellets, slumped, its mouth sewn shut; a few pellets lost
    nx, ny = 22, 14
    L, W, H = .58, .38, .15
    rows = []
    for i in range(nx + 1):
        u = 2 * i / nx - 1
        e = (1 - abs(u) ** 5) ** .5 if abs(u) < 1 else 0
        w = W / 2 * (.90 + .10 * e) * (1 + .03 * math.sin(9 * u))
        h = H * max(.10, e) * (1 + .07 * math.sin(5.1 * u + .7))
        r = []
        for k in range(ny * 2):
            a = 2 * math.pi * k / (ny * 2)
            y = math.copysign(abs(math.cos(a)) ** .75, math.cos(a)) * w
            z = math.sin(a)
            z = h * (.50 + .50 * z) if z >= 0 else h * (.5 + .5 * max(-1, z * 1.6))
            z += .006 * math.sin(26 * u + 11 * y * 3) * e
            r.append((u * L / 2, y, max(0.0, z)))
        rows.append(r)
    p.rings(rows, "RF_Fabric")
    for s in (-1, 1):
        p.box((s * (L / 2 + .012), 0, .012), (.035, W * .88, .010), "RF_Fabric", 0.002)
        for k in range(15):
            p.box((s * (L / 2 + .010), -W * .41 + W * .82 * k / 14, .018), (.008, .012, .003), "OI_Tank", 0)
    for i in range(26):
        a, q = p.rng.uniform(0, 6.28), p.rng.uniform(.0, .06)
        x, y = (L / 2 + .03 + q) * math.cos(a), (W / 2 + .03 + q) * math.sin(a)
        p.cyl((x, y, 0), (x, y, .004), .0022, "OI_Tank", 6, ch=0)
