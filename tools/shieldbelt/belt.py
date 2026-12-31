"""The shield belts' hard parts (docs/design/shield-belts.md), on the machines' modelling kit (tools/robots/kit.py).

Units worn on the strap: their own frame, x away from the body, y to the wearer's left, z up, the back's middle at the origin.
The strap itself is drawn in the game (WornBelt.cpp), round whoever wears it. `ground_*` are the same units on a coiled strap,
for a belt that lies about.

One module per model for paint.py: `python make.py` writes them and runs it.
"""
import math
import sys
import os
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "robots"))
from kit import *  # noqa: F401,F403,E402
import kit  # noqa: E402

FACE = R("z", 90)  # an outline drawn in (y, z), its depth along x

PAL = {
    "armour": dict(PALETTE["armour"], tint=(150, 74, 40), tile=0.16, detail=0.8, rough=0.44, rvar=0.8, bump=0.00004),
    "frame": dict(PALETTE["frame"], tint=(40, 43, 46), tile=0.16, rough=0.46, detail=0.8, bump=0.00004),
    "steel": dict(PALETTE["steel"], tile=0.12, tint=(134, 130, 124)),
    "alloy": dict(PALETTE["alloy"], tile=0.14, tint=(122, 126, 130)),
    "gun": dict(PALETTE["gun"], tile=0.12, tint=(66, 68, 72)),
    "polymer": dict(PALETTE["polymer"], tile=0.08, tint=(30, 31, 33)),
    "rubber": dict(PALETTE["rubber"], tile=0.10, tint=(34, 34, 34)),
    "cable": dict(PALETTE["cable"], tile=0.06),
    "brass": dict(PALETTE["brass"], tile=0.10, tint=(150, 104, 62), rough=0.34),
    "glass": dict(PALETTE["glass"], tint=(26, 62, 78), rough=0.05),
    "glow": dict(PALETTE["glow"], tint=(120, 176, 186), emit=(90, 190, 215)),
    "fabric": dict(PALETTE["fabric"], tile=0.05, tint=(52, 52, 50), rough=0.88, bump=0.00010),
    "soil": (96, 86, 74),
}


def model(name, grit=0.0):
    M = Model(name)
    M.palette = PAL
    M.edge_reach = 0.0016
    M.dirt, M.chips = 0.55, 0.0
    M.muzzles, M.fx = [], {}
    M.flake = 0.6
    M.grit = grit
    return M


def octagon(w, h, c, c2=None):
    """A plate's outline with cut corners: c at the top, c2 at the bottom."""
    c2 = c if c2 is None else c2
    a, b = w / 2, h / 2
    return [(-a + c2, -b), (a - c2, -b), (a, -b + c2), (a, b - c), (a - c, b), (-a + c, b), (-a, b - c), (-a, -b + c2)]


def screw(p, m, y, z, x, r=0.0021):
    """A recessed socket screw facing away from the body."""
    p.add(lathe([(r * 1.5, 0), (r * 1.5, 0.0006), (r * 1.15, 0.0009), (r * 1.05, 0.0002), (0, 0.0002)], 20), m @ T(x, y, z) @ AX["x"], "steel")
    p.add(cyl(r * 0.95, 0.0014, 0.0003, 20), m @ T(x + 0.0006, y, z) @ AX["x"], "gun")
    p.add(cyl(r * 0.5, 0.0004, 0, 6), m @ T(x + 0.0014, y, z) @ AX["x"], "polymer", smooth=False)


def emitter(p, m, y, z, x, r, coils=18):
    """The field's lens: a knurled bezel, a wound coil under it, a stepped throat and a domed glass eye."""
    k = m @ T(x, y, z) @ AX["x"]
    p.add(lathe([(r, 0), (r * 1.02, 0.0010), (r * 1.02, 0.0040), (r * 0.97, 0.0052), (r * 0.86, 0.0052), (r * 0.83, 0.0040), (r * 0.83, 0.0006), (r, 0)], 72), k, "alloy")
    for i in range(44):
        p.add(box((0.0009, r * 0.13, 0.0030), 0.0003, 1), k @ R("z", i * 360 / 44) @ T(r * 1.02, 0, 0.0025), "alloy")
    p.add(cyl(r * 0.84, 0.0012, 0.0002, 60), k @ T(0, 0, 0.0002), "polymer")
    for i in range(coils):
        p.add(tube([(r * 0.78, 0, 0.0004), (r * 0.73, 0, 0.0034), (r * 0.60, 0, 0.0030), (r * 0.56, 0, 0.0004)], r * 0.052, 8, 4), k @ R("z", i * 360 / coils), "brass")
    p.add(lathe([(r * 0.55, 0), (r * 0.55, 0.0036), (r * 0.51, 0.0043), (r * 0.46, 0.0040), (r * 0.45, 0.0014), (r * 0.55, 0)], 60), k, "gun")
    p.add(lathe([(r * 0.455, 0.0014), (r * 0.455, 0.0020), (r * 0.415, 0.0022), (r * 0.415, 0.0014), (r * 0.455, 0.0014)], 60), k, "glow")
    p.add(lathe([(r * 0.42, 0.0010), (r * 0.40, 0.0026), (r * 0.31, 0.0043), (r * 0.18, 0.0053), (0, 0.0057)], 52), k, "glass")
    for i in range(3):
        a = math.radians(90 + 120 * i)
        q = k @ T(r * 0.915 * math.cos(a), r * 0.915 * math.sin(a), 0.0050)
        p.add(cyl(r * 0.045, 0.0008, 0.0002, 6), q, "steel", smooth=False)


def gauge(p, m, y, z, x, w, h, bars):
    """The charge window: a hooded frame round a dark pane with a row of cells in it."""
    fr = cut(box((0.0034, w, h), 0.0010, 2), [moved(box((0.01, w - 0.0052, h - 0.0052), 0.0008, 2), T(0, 0, 0))])
    p.add(fr, m @ T(x + 0.0010, y, z), "gun")
    p.add(box((0.0008, w - 0.004, h - 0.004), 0.0002, 1), m @ T(x + 0.0002, y, z), "glass")
    step_ = (w - 0.0072) / bars
    for i in range(bars):
        p.add(box((0.0008, step_ * 0.66, h - 0.0082), 0.0002, 1), m @ T(x + 0.0008, y + (i - (bars - 1) / 2) * step_, z), "glow")
    p.add(box((0.0052, w + 0.001, 0.0014), 0.0005, 2), m @ T(x + 0.0019, y, z + h / 2) @ R("y", 12), "gun")


def switch(p, m, y, z, x):
    """The safety: a bat lever in a slotted plate between two guards."""
    p.add(box((0.0012, 0.0100, 0.0078), 0.0004, 2), m @ T(x, y, z), "steel")
    p.add(cyl(0.0024, 0.0020, 0.0004, 24), m @ T(x + 0.0014, y, z) @ AX["x"], "gun")
    p.add(cyl(0.0008, 0.0070, 0.0003, 14, 0.0013), m @ T(x + 0.0042, y - 0.0014, z) @ R("z", -24) @ AX["x"], "alloy")
    for s in (-1, 1):
        p.add(prism([(0, -0.0035), (0.0058, -0.0022), (0.0058, 0.0022), (0, 0.0035)], 0.0009, 0.0003, 2), m @ T(x, y, z + 0.0047 * s) @ R("x", 90), "gun")


def socket(p, m, y, z, x, s, r=0.0048):
    """Where a cable goes in, at a side: nut, collar and a ribbed boot pointing outward (s: +1 the wearer's left)."""
    k = m @ T(x, y, z) @ AX["y" if s > 0 else "-y"]
    p.add(cyl(r * 1.25, 0.0036, 0.0005, 6), k @ T(0, 0, 0.0014), "steel", smooth=False)
    p.add(lathe([(r, 0.003), (r, 0.0062), (r * 0.86, 0.0070), (r * 0.80, 0.0080)], 28), k, "alloy")
    for i in range(4):
        q = r * (0.82 - 0.07 * i)
        p.add(lathe([(q * 0.8, 0), (q, 0.0004), (q, 0.0018), (q * 0.8, 0.0024)], 22), k @ T(0, 0, 0.0072 + 0.0026 * i), "rubber")


def loop(p, m, y, h, x, s):
    """The bar the strap goes round, at a unit's side."""
    for k in (-1, 1):
        p.add(box((0.0060, 0.0110, 0.0050), 0.0012, 2), m @ T(x, y + 0.0035 * s, k * (h / 2 + 0.0015)), "gun")
    p.add(cyl(0.0022, h + 0.006, 0.0006, 18), m @ T(x, y + 0.0062 * s, 0), "steel")


def fins(p, m, y0, y1, n, x, z, depth, h):
    """A comb of cooling fins standing out of the top."""
    p.add(box((depth + 0.0016, y1 - y0 + 0.004, 0.0020), 0.0005, 2), m @ T(x, (y0 + y1) / 2, z), "gun")
    for i in range(n):
        y = y0 + (y1 - y0) * i / (n - 1)
        a = depth / 2
        p.add(prism([(-a, 0), (a, 0), (a, h * 0.55), (a * 0.72, h), (-a * 0.8, h), (-a, h * 0.8)], 0.0013, 0.0004, 1), m @ T(x, y, z + 0.0006), "alloy")


def shell(p, m, w, h, d, c, c2, inset, mat="armour"):
    """A unit's case: a dark back tray with a soft pad behind it, an anodised hood over it and a recessed face plate."""
    p.add(prism(octagon(w - 0.010, h - 0.010, c, c2), 0.0036, 0.0012, 2), m @ T(0.0018, 0, 0) @ FACE, "rubber")
    for i in range(int((w - 0.03) / 0.008)):
        p.add(box((0.0010, 0.0042, h - 0.026), 0.0004, 1), m @ T(0.0002, -(w - 0.03) / 2 + 0.004 + 0.008 * i, 0), "rubber")
    p.add(prism(octagon(w - 0.003, h - 0.003, c, c2), 0.0080, 0.0012, 2), m @ T(0.0070, 0, 0) @ FACE, "gun")
    face = octagon(w - 2 * inset, h - 2 * inset, c * 0.7, c2 * 0.7)
    hood = cut(prism(octagon(w, h, c, c2), d - 0.0125, 0.0026, 3), [moved(prism(face, d, 0.0006, 1), T(0, 0, 0)), ])
    p.add(hood, m @ T(0.0125 + (d - 0.0125) / 2, 0, 0) @ FACE, mat)
    p.add(prism(octagon(w - 2 * inset - 0.0010, h - 2 * inset - 0.0010, c * 0.7, c2 * 0.7), 0.0060, 0.0008, 2), m @ T(d - 0.0062, 0, 0) @ FACE, "frame")
    # the joint between hood and tray, held by side latches
    for s in (-1, 1):
        for z in (-h * 0.2, h * 0.2):
            p.add(box((0.0090, 0.0024, 0.0090), 0.0008, 2), m @ T(0.0120, s * (w / 2 + 0.0004), z), "steel")
            p.add(cyl(0.0014, 0.0026, 0.0003, 16), m @ T(0.0140, s * (w / 2 + 0.0008), z) @ AX["y"], "gun")
    return d - 0.0032  # the face's height off the body


def light(p, m=Matrix()):
    """The small one: one narrow case, a small lens, three cells."""
    w, h, d = 0.098, 0.064, 0.032
    x = shell(p, m, w, h, d, 0.013, 0.009, 0.0065)
    emitter(p, m, 0.0205, 0.0010, x, 0.0195, 14)
    gauge(p, m, -0.0215, 0.0118, x, 0.0310, 0.0130, 3)
    switch(p, m, -0.0285, -0.0085, x)
    for y in (-0.0125, -0.0165):
        p.add(box((0.0016, 0.0016, 0.0120), 0.0004, 1), m @ T(x, y, -0.0100), "polymer")
    for y, z in ((-0.0375, 0.0205), (-0.0375, -0.0205), (0.0405, 0.0195), (0.0405, -0.0205)):
        screw(p, m, y, z, x, 0.0016)
    fins(p, m, -0.026, 0.026, 11, 0.0200, h / 2 + 0.0002, 0.0130, 0.0052)
    for s in (-1, 1):
        loop(p, m, s * w / 2, 0.040, 0.0070, s)
    socket(p, m, 0.0485, -0.0170, 0.0215, 1, 0.0040)
    p.add(box((0.0060, 0.040, 0.0024), 0.0008, 2), m @ T(0.0200, 0, -h / 2 - 0.0004), "gun")


def ordinary(p, m=Matrix()):
    """The usual one."""
    w, h, d = 0.146, 0.086, 0.041
    x = shell(p, m, w, h, d, 0.018, 0.012, 0.0080)
    emitter(p, m, 0.0310, 0.0, x, 0.0285, 20)
    p.add(prism(octagon(0.062, 0.030, 0.006, 0.004), 0.0014, 0.0004, 1), m @ T(x, -0.0300, 0.0140) @ FACE, "gun")
    gauge(p, m, -0.0300, 0.0140, x + 0.0006, 0.0500, 0.0175, 5)
    switch(p, m, -0.0420, -0.0140, x)
    # a filter cartridge that screws out, and a data port under its cap
    p.add(lathe([(0.0072, 0), (0.0072, 0.0030), (0.0064, 0.0042), (0.0030, 0.0042), (0.0026, 0.0030), (0, 0.0030)], 40), m @ T(x, -0.0220, -0.0145) @ AX["x"], "alloy")
    for i in range(16):
        p.add(box((0.0008, 0.0012, 0.0026), 0.0002, 1), m @ T(x, -0.0220, -0.0145) @ AX["x"] @ R("z", i * 22.5) @ T(0.0072, 0, 0.0017), "alloy")
    p.add(box((0.0030, 0.0085, 0.0060), 0.0008, 2), m @ T(x + 0.0006, -0.0065, -0.0220), "rubber")
    for i in range(5):
        p.add(box((0.0014, 0.0013, 0.0105), 0.0004, 1), m @ T(x, -0.0520 - 0.0029 * i + 0.0060, -0.0170 - 0.0), "polymer") if i > 2 else None
    for y, z in ((-0.0560, 0.0300), (-0.0580, -0.0300), (0.0560, 0.0300), (0.0600, -0.0290), (0.0, 0.0310), (0.0, -0.0320)):
        screw(p, m, y, z, x)
    fins(p, m, -0.044, 0.044, 17, 0.0245, h / 2 + 0.0002, 0.0190, 0.0068)
    # heat pipes from the lens to the comb, over the face's edge
    for y in (0.0170, 0.0450):
        p.add(tube([(x - 0.001, y, 0.0270), (x + 0.0022, y, 0.0300), (x + 0.0024, y * 0.96, 0.0370), (x - 0.0020, y * 0.94, 0.0445)], 0.0017, 10, 6), m, "brass")
    for s in (-1, 1):
        loop(p, m, s * w / 2, 0.050, 0.0080, s)
        socket(p, m, s * 0.0725, -0.0255, 0.0265, s)
    for i in range(9):
        p.add(box((0.0110, 0.0034, 0.0014), 0.0004, 1), m @ T(0.0260, -0.0280 + 0.0070 * i, -h / 2 - 0.0001), "polymer")


def heavy(p, m=Matrix(), s=1):
    """One of the big one's pair: taller, two lenses one over the other's coil, a caged capacitor stack. s mirrors its layout."""
    w, h, d = 0.118, 0.108, 0.049
    x = shell(p, m, w, h, d, 0.020, 0.016, 0.0085)
    emitter(p, m, 0.0150 * s, 0.0110, x, 0.0310, 22)
    emitter(p, m, 0.0330 * s, -0.0325, x, 0.0110, 10)
    gauge(p, m, -0.0355 * s, 0.0150, x, 0.0150, 0.0440, 1)
    for i in range(6):
        p.add(box((0.0009, 0.0072, 0.0040), 0.0002, 1), m @ T(x + 0.0009, -0.0355 * s, -0.0005 + 0.0062 * i), "glow")
    switch(p, m, -0.0360 * s, -0.0180, x)
    # three capacitor cans in a cage along the bottom
    for i in range(3):
        k = m @ T(x + 0.0008, -0.0230 * s + i * 0.0165 * s, -0.0335) @ AX["y"]
        p.add(lathe([(0, -0.0068), (0.0050, -0.0068), (0.0058, -0.0058), (0.0058, 0.0058), (0.0050, 0.0068), (0, 0.0068)], 32), k, "alloy")
        p.add(lathe([(0.0060, -0.0016), (0.0062, -0.0012), (0.0062, 0.0012), (0.0060, 0.0016)], 32), k, "brass")
    p.add(tube([(x, -0.0310 * s, -0.0440), (x + 0.0085, -0.0290 * s, -0.0440), (x + 0.0085, 0.0170 * s, -0.0440), (x, 0.0190 * s, -0.0440)], 0.0011, 8, 6), m, "steel")
    p.add(tube([(x, -0.0310 * s, -0.0240), (x + 0.0085, -0.0290 * s, -0.0240), (x + 0.0085, 0.0170 * s, -0.0240), (x, 0.0190 * s, -0.0240)], 0.0011, 8, 6), m, "steel")
    for y, z in ((-0.0420, 0.0430), (0.0420, 0.0430), (-0.0445, -0.0400), (0.0470, -0.0180), (-0.0470, 0.0), (0.0, 0.0455)):
        screw(p, m, y * s, z, x, 0.0023)
    fins(p, m, -0.032, 0.032, 13, 0.0290, h / 2 + 0.0002, 0.0250, 0.0085)
    for y in (0.0010, 0.0290):
        p.add(tube([(x - 0.001, y * s, 0.0400), (x + 0.0026, y * s, 0.0430), (x + 0.0028, y * 0.96 * s, 0.0490), (x - 0.0020, y * 0.94 * s, 0.0560)], 0.0020, 10, 6), m, "brass")
    for q in (-1, 1):
        loop(p, m, q * w / 2, 0.052, 0.0090, q)
        socket(p, m, q * 0.0585, -0.0240, 0.0300, q, 0.0054)
        for z in (0.006, 0.014, 0.022):
            p.add(box((0.0160, 0.0016, 0.0022), 0.0005, 1), m @ T(0.0310, q * w / 2, z), "polymer")


def pod(p, m=Matrix(), s=1):
    """A capacitor pod on the strap: a can in a clip, its own little state lamp and the cable's way in."""
    w, h, d = 0.050, 0.062, 0.029
    p.add(prism(octagon(w - 0.006, h - 0.006, 0.006), 0.0034, 0.0010, 2), m @ T(0.0017, 0, 0) @ FACE, "rubber")
    p.add(prism(octagon(w, h, 0.009, 0.007), 0.0110, 0.0018, 3), m @ T(0.0085, 0, 0) @ FACE, "frame")
    p.add(cyl(0.0148, 0.0480, 0.0022, 44), m @ T(0.0155, 0, 0), "armour")
    for z in (-0.0165, 0.0165):
        p.add(lathe([(0.0150, -0.0026), (0.0158, -0.0020), (0.0158, 0.0020), (0.0150, 0.0026)], 44), m @ T(0.0155, 0, z), "steel")
        for q in (-1, 1):
            p.add(box((0.0120, 0.0040, 0.0052), 0.0010, 2), m @ T(0.0100, q * 0.0172, z), "steel")
            p.add(cyl(0.0014, 0.0014, 0.0003, 6), m @ T(0.0166, q * 0.0176, z) @ AX["x"], "gun", smooth=False)
    p.add(cyl(0.0100, 0.0050, 0.0012, 32), m @ T(0.0155, 0, 0.0262), "gun")
    p.add(cyl(0.0062, 0.0040, 0.0008, 6), m @ T(0.0155, 0, 0.0292), "steel", smooth=False)
    p.add(cyl(0.0100, 0.0050, 0.0012, 32), m @ T(0.0155, 0, -0.0262), "gun")
    p.add(box((0.0030, 0.0110, 0.0170), 0.0008, 2), m @ T(0.0292, 0, 0), "gun")
    for i in range(3):
        p.add(box((0.0009, 0.0062, 0.0024), 0.0003, 1), m @ T(0.0309, 0, -0.0045 + 0.0045 * i), "glow")
    for q in (-1, 1):
        loop(p, m, q * w / 2, 0.042, 0.0070, q)
    socket(p, m, -s * 0.0245, -0.0230, 0.0110, -s, 0.0038)


def strap(p, line, h=0.046, t=0.0052):
    """A webbing strap through (point, outward) pairs, for the belts that lie about."""
    bm = bmesh.new()
    sec = [(-t / 2, -h / 2 + 0.002), (-t / 2, h / 2 - 0.002), (-t / 2 + 0.0012, h / 2), (t / 2 - 0.0012, h / 2), (t / 2, h / 2 - 0.002), (t / 2 + 0.0006, h * 0.38), (t / 2, h * 0.34),
           (t / 2 + 0.0012, 0.0), (t / 2, -h * 0.34), (t / 2 + 0.0006, -h * 0.38), (t / 2, -h / 2 + 0.002), (t / 2 - 0.0012, -h / 2), (-t / 2 + 0.0012, -h / 2)]
    rings = [[bm.verts.new(q + o * a + Vector((0, 0, b))) for a, b in sec] for q, o in line]
    n = len(sec)
    for a, b in zip(rings, rings[1:] + rings[:1]):
        for k in range(n):
            bm.faces.new((a[k], b[k], b[(k + 1) % n], a[(k + 1) % n]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    p.add(bm, None, "fabric")


def ring(rx, ry, power=2.3, n=140, sag=0.0):
    out = []
    pts = []
    for i in range(n):
        a = 2 * math.pi * i / n
        c, s = math.cos(a), math.sin(a)
        pts.append(Vector((rx * math.copysign(abs(c) ** (2 / power), c), ry * math.copysign(abs(s) ** (2 / power), s), 0.024 + sag * math.sin(3 * a) * 0.5)))
    for i in range(n):
        t = pts[(i + 1) % n] - pts[i - 1]
        out.append((pts[i], Vector((t.y, -t.x, 0)).normalized()))
    return out


def on(line, a):
    """The frame of a unit that sits on the strap at angle a (degrees from the front, + the wearer's left)."""
    want = Vector((math.cos(math.radians(a)), math.sin(math.radians(a)), 0))
    q, o = max(line, key=lambda k: Vector((k[0].x, k[0].y, 0)).normalized().dot(want))
    m = Matrix.Translation(q + o * 0.0032)
    return m @ Matrix.Rotation(math.atan2(o.y, o.x), 4, "Z")


def cable(p, line, a0, a1, z=-0.016, out=0.012, r=0.0028):
    pts = []
    for i in range(9):
        a = a0 + (a1 - a0) * i / 8
        k = on(line, a)
        pts.append(tuple(k @ Vector((out * (0.55 + 0.45 * math.sin(math.pi * i / 8)), 0, z - 0.004 * math.sin(math.pi * i / 8)))))
    p.tube(pts, r, "cable", 10)


def build_light():
    M = model("ShieldBeltGenLight"); light(M.part("Body")); return M


def build_ordinary():
    M = model("ShieldBeltGen"); ordinary(M.part("Body")); M.decals = [("S-33", "Body", (0.0405, 0.044, -0.0390), "x", 0.0040)]; return M


def build_heavy():
    M = model("ShieldBeltGenHeavy"); heavy(M.part("Body")); M.decals = [("S-57", "Body", (0.0485, -0.030, 0.0498), "x", 0.0042)]; return M


def build_pod():
    M = model("ShieldBeltPod"); pod(M.part("Body")); return M


def build_ground_light():
    M = model("Apparel_ShieldBeltLight"); p = M.part("Body")
    l = ring(0.130, 0.165, 2.2)
    strap(p, l, 0.036)
    light(p, on(l, 0) @ T(0, 0, 0.0085))
    return M


def build_ground_heavy():
    M = model("Apparel_ShieldBeltHeavy"); p = M.part("Body")
    l = [(q + Vector((0, 0, 0.004)), o) for q, o in ring(0.150, 0.195, 2.4)]
    strap(p, l, 0.056)
    for s in (-1, 1):
        heavy(p, on(l, 30 * s) @ T(0, 0, 0.0265), -s)
        pod(p, on(l, 76 * s) @ T(0, 0, 0.004), s)
        cable(p, l, 52 * s, 66 * s, -0.010)
    cable(p, l, -8, 8, 0.002, 0.030, 0.0036)
    return M
