"""Coil shotgun geometry: the new parts. Millimetres, +X muzzle, +Z up, -Y right, palm at the origin.
Astra's chain shotgun supplies receiver, grip, stock and action (base.py); everything here is new.
Each part: (bone, material, vertices, triangles). build() returns the list."""
import bpy, bmesh, math, numpy as np, mapbox_earcut
from math import sin, cos, pi, radians, hypot
from mathutils import Matrix, Vector
from shapely.geometry import Polygon, Point, box as sbox
from shapely.geometry.polygon import orient
from shapely.affinity import rotate as srot, translate as smove, scale as sscale

PARTS = []
_bone = 'Body'
_M = [Matrix.Identity(4)]
AX = 132.0  # bore height


def on(b):
    global _bone
    _bone = b


class at:
    """with at(x,y,z, rx,ry,rz): local frame"""
    def __init__(s, x=0, y=0, z=0, rx=0, ry=0, rz=0, mir=False):
        s.m = Matrix.Translation((x, y, z)) @ Matrix.Rotation(radians(rz), 4, 'Z') @ Matrix.Rotation(radians(ry), 4, 'Y') @ Matrix.Rotation(radians(rx), 4, 'X')
        if mir: s.m = s.m @ Matrix.Diagonal((1, -1, 1, 1))
    def __enter__(s): _M.append(_M[-1] @ s.m)
    def __exit__(s, *a): _M.pop()


def emit(bm, mat, bevel=0, seg=2, ang=.5):
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    if bevel:
        e = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_face_angle(0) > ang]
        if e: bmesh.ops.bevel(bm, geom=e, offset=bevel, segments=seg, affect='EDGES', clamp_overlap=True, profile=.5)
    bmesh.ops.triangulate(bm, faces=list(bm.faces))
    if bm.calc_volume(signed=True) < 0: bmesh.ops.reverse_faces(bm, faces=list(bm.faces))
    m = _M[-1]; bm.transform(m)
    if m.determinant() < 0: bmesh.ops.reverse_faces(bm, faces=list(bm.faces))
    bm.verts.index_update()
    v = np.array([x.co[:] for x in bm.verts]); f = np.array([[x.index for x in t.verts] for t in bm.faces], np.int32)
    bm.free(); PARTS.append((_bone, mat, v, f))


def poly(p, r=0, n=3):
    a = Polygon(p)
    return a.buffer(-r, join_style='mitre').buffer(r, quad_segs=n) if r else a


def rr(w, h, r=0, x=0, y=0, n=4):
    a = sbox(x - w/2 + r, y - h/2 + r, x + w/2 - r, y + h/2 - r)
    return a.buffer(r, quad_segs=n) if r else a


def ch(w, h, c, x=0, y=0):
    "chamfered rectangle"
    a, b = w/2, h/2
    return Polygon([(x-a+c, y-b), (x+a-c, y-b), (x+a, y-b+c), (x+a, y+b-c), (x+a-c, y+b), (x-a+c, y+b), (x-a, y+b-c), (x-a, y-b+c)])


def ext(s, c, d, mat, bevel=.6, axis='y', seg=2):
    """extrude a 2D outline. axis y: outline in (x,z); x: outline in (y,z); z: outline in (x,y). c = centre along axis"""
    if s.geom_type == 'MultiPolygon':
        for g in s.geoms: ext(g, c, d, mat, bevel, axis, seg)
        return
    s = orient(s, 1); rings = [list(r.coords)[:-1] for r in [s.exterior, *s.interiors]]
    p = np.array(sum(rings, [])); ends = np.cumsum([len(r) for r in rings]).astype('uint32')
    t = mapbox_earcut.triangulate_float64(p, ends).reshape(-1, 3)
    bm = bmesh.new(); L = []
    for o in (c - d/2, c + d/2):
        L.append([bm.verts.new({'y': (a, o, b), 'x': (o, a, b), 'z': (a, b, o)}[axis]) for a, b in p])
    for a in t: bm.faces.new([L[0][i] for i in a]); bm.faces.new([L[1][i] for i in a[::-1]])
    k = 0
    for e in ends:
        n = e - k
        for i in range(n):
            j = (i + 1) % n; bm.faces.new([L[0][k+i], L[1][k+i], L[1][k+j], L[0][k+j]])
        k = e
    # dissolve the cap triangulation so bevels run clean
    bmesh.ops.dissolve_limit(bm, angle_limit=.002, verts=list(bm.verts), edges=list(bm.edges))
    emit(bm, mat, bevel, seg)


def box(x, y, z, w, d, h, mat, bevel=.6, seg=2, c=0, axis='y'):
    "w along x, d along y, h along z; c chamfers the outline seen along axis"
    if axis == 'y': ext(ch(w, h, c, x, z) if c else rr(w, h, 0, x, z), y, d, mat, bevel, 'y', seg)
    elif axis == 'x': ext(ch(d, h, c, y, z) if c else rr(d, h, 0, y, z), x, w, mat, bevel, 'x', seg)
    else: ext(ch(w, d, c, x, y) if c else rr(w, d, 0, x, y), z, h, mat, bevel, 'z', seg)


def lathe(prof, mat, n=48, axis='x', loop=False, p=(0, 0, 0), phase=0, rad=None):
    "prof = [(along, radius)]; loop closes the profile into a ring; rad(angle) scales the radius"
    bm = bmesh.new(); R = []
    for h, r in prof:
        row = []
        for i in range(n):
            a = 2*pi*i/n + phase; q = r*(rad(a) if rad else 1); u, w = q*cos(a), q*sin(a)
            row.append(bm.verts.new({'x': (p[0]+h, p[1]+u, p[2]+w), 'y': (p[0]+u, p[1]+h, p[2]+w), 'z': (p[0]+u, p[1]+w, p[2]+h)}[axis]))
        R.append(row)
    for a, b in zip(R, R[1:] + (R[:1] if loop else [])):
        for i in range(n): bm.faces.new([a[i-1], a[i], b[i], b[i-1]])
    if not loop: bm.faces.new(R[0]); bm.faces.new(R[-1])
    emit(bm, mat)


def cyl(p, r, d, mat, axis='x', n=40, b=.5, hole=0, phase=0):
    l = d/2; b = min(b, l*.8, (r-hole)*.4); q = b*.293
    pr = [(-l, r-b), (-l+q, r-q), (-l+b, r), (l-b, r), (l-q, r-q), (l, r-b)]
    if hole: pr += [(l, hole+b), (l-b, hole), (-l+b, hole), (-l, hole+b)]
    lathe(pr, mat, n, axis, hole > 0, p, phase)


def tube(pts, r, mat, n=12, sub=10, braid=0):
    "smooth cable through points"
    from scipy.interpolate import CubicSpline
    P = np.array(pts, float); t = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]
    N = sub*(len(P)-1)+1; v = CubicSpline(t, P)(np.linspace(0, t[-1], N)); d = np.gradient(v, axis=0); d /= np.linalg.norm(d, axis=1)[:, None]
    up = np.array([0, 0, 1.]) if abs(d[0, 2]) < .9 else np.array([1., 0, 0]); a = np.cross(d[0], up); a /= np.linalg.norm(a)
    bm = bmesh.new(); R = []
    for i in range(N):
        a = a - d[i]*(a @ d[i]); a /= np.linalg.norm(a); b = np.cross(d[i], a); rr_ = r*(1+braid*(i % 2))
        R.append([bm.verts.new(v[i]+rr_*(cos(2*pi*k/n)*a+sin(2*pi*k/n)*b)) for k in range(n)])
    for x, y in zip(R, R[1:]):
        for k in range(n): bm.faces.new([x[k-1], x[k], y[k], y[k-1]])
    bm.faces.new(R[0]); bm.faces.new(R[-1]); emit(bm, mat)


def screw(x, y, z, r=3.6, face='-y', mat='bolt', cup=True):
    "socket cap screw in a counterbored washer; face = the way the head looks"
    ax = {'-y': (90, 0, 0), 'y': (-90, 0, 0), 'z': (0, 0, 0), '-z': (180, 0, 0), 'x': (0, 90, 0), '-x': (0, -90, 0)}[face]
    with at(x, y, z, *ax):
        if cup: cyl((0, 0, .15), 1.32*r, 1.1, 'blued', 'z', 18, .3, r*1.02)
        n = 18 if r > 2.4 else 12; ph = (x*7+z*3) % 1
        hexr = lambda a: 1/ (cos(((a-ph) % (pi/3))-pi/6)/cos(pi/6))
        bm = bmesh.new(); R = []
        for h, q, hx in [(-1, .96*r, 0), (.75, .96*r, 0), (1.05, .93*r, 0), (1.3, .82*r, 0), (1.3, .52*r, 1), (1.05, .46*r, 1), (.1, .45*r, 1)]:
            R.append([bm.verts.new((q*(hexr(a) if hx else 1)*cos(a), q*(hexr(a) if hx else 1)*sin(a), h)) for a in [2*pi*i/n for i in range(n)]])
        for a, b in zip(R, R[1:]):
            for i in range(n): bm.faces.new([a[i-1], a[i], b[i], b[i-1]])
        bm.faces.new(R[0]); bm.faces.new(R[-1]); emit(bm, mat)


def both(fn):
    "right side as drawn (y<0), mirrored to the left"
    fn(-1)
    with at(mir=True): fn(1)


# ---------------------------------------------------------------- collar: where the coil barrel meets Astra's receiver
def collar():
    on('Body')
    sec = ch(68, 96, 15, 0, 129)
    ext(sec, 239, 13, 'blued', 1.8, 'x', 3)
    ext(sec.buffer(-3.5, join_style='mitre') - Point(0, AX).buffer(17, quad_segs=12), 249, 9, 'steel', 1.0, 'x')
    ext(ch(72, 100, 16, 0, 129) - ch(60, 87, 12, 0, 129), 229.5, 7, 'olive', 1.2, 'x')
    lathe([(252, 27), (257, 27), (258.5, 25.5), (258.5, 18), (253, 18)], 'copper', 64, loop=True, p=(0, 0, AX))
    lathe([(257, 24), (266, 22), (268, 20.5), (268, 15), (257, 15)], 'ceramic', 64, loop=True, p=(0, 0, AX))
    def s(i):
        ext(poly([(226, 104), (240, 92), (252, 92), (252, 170), (240, 170), (226, 158)], 2), -35, 4, 'olive', 1.1)
        ext(poly([(230, 119), (241, 112), (247, 112), (247, 152), (241, 152), (230, 145)], 1.5), -37.2, 2, 'blued', .7)
        for z in (118, 146): screw(240, -38, z, 3.1)
        for k in range(4): box(240.5, -38.1, 126+4*k, 7, 1.2, 1.7, 'steel', .4)
        for z in (99, 163): screw(243, -37, z, 2.6)
    both(s)
    # yokes: the side plates each rail slides in, and the hood that carries the receiver line forward
    def y(i):
        ext(poly([(212, 176), (224, 200), (284, 200), (296, 188), (296, 170), (286, 162), (256, 162), (244, 172), (222, 172)], 2) - rr(20, 6, 2.8, 262, 192), -24.5, 6, 'blued', 1.5, seg=3)
        ext(poly([(222, 88), (246, 88), (258, 99), (286, 99), (296, 91), (296, 72), (284, 60), (238, 60), (224, 74)], 2) - rr(20, 6, 2.8, 262, 68), -24.5, 6, 'blued', 1.5, seg=3)
        for z in (181, 80):
            cyl((278, -28.2, z), 7.4, 2.4, 'steel', 'y', 36, .7); screw(278, -29.6, z, 4.6)
            screw(236, -27.6, 190 if z > 100 else 70, 2.9)
        for j in range(3): box(246+5*j, -27.9, 181 if j < 9 else 0, 2.2, 1.2, 9, 'steel', .4)
    both(y)
    ext(poly([(200, 176), (214, 197), (262, 201), (262, 195), (232, 184), (232, 176)], 1.5), 0, 43, 'olive', 1.8, seg=3)
    for j in range(5): ext(ch(3.4, 24, 1.4, 224+7*j, 0), 199.2+.55*j, 2.4, 'blued', .5, 'z')
    ext(poly([(224, 86), (224, 62), (240, 58), (262, 58), (262, 74), (246, 86)], 1.5), 0, 43, 'olive', 1.8, seg=3)


# ---------------------------------------------------------------- core: ceramic and copper stack with glass sight gaps
def core():
    on('Body')
    lathe([(255, 9), (255, 12.6), (572, 12.6), (572, 9)], 'graphite', 48, loop=True, p=(0, 0, AX))
    for i in range(27):
        x = 276+11*i
        if x > 566: break
        cyl((x, 0, AX), 14.6 if i % 3 else 15.8, 4.2 if i % 3 else 5.6, 'copper' if i % 3 else 'steel', n=48, b=.6, hole=12.3)
    for y in (-1, 1):
        for z in (-1, 1): cyl((410, y*21.5, AX+z*17.5), 3.1, 312, 'chrome', n=20, b=.6)
    for x in (268, 560):
        ext(ch(56, 48, 9, 0, AX) - Point(0, AX).buffer(16.2, quad_segs=10), x, 8, 'blued', 1.0, 'x')
        for y in (-1, 1):
            for z in (-1, 1): screw(x+(4 if x > 400 else -4), y*21.5, AX+z*17.5, 3.4, 'x' if x > 400 else '-x', cup=False)


def glowtubes():
    # plasma liner seen between the stages: its own bones so the game can light one stage at a time
    for i, (a, b) in enumerate([(272, 366), (368, 462), (464, 558)]):
        on(f'Charge{i+1}'); cyl(((a+b)/2, 0, AX), 13.3, b-a, 'glow', n=40, b=.3, hole=12.5)


# ---------------------------------------------------------------- three coil carriages that run forward on the rods
def coil(k, x0):
    on(f'Coil{k+1}'); W = 34
    ring = lambda w, h, c: ch(w, h, c, 0, AX)
    bore = Point(0, AX).buffer(17, quad_segs=12)
    for s in (-1, 1):
        ext(ring(66, 53, 12) - bore, x0+s*(W/2-3), 6, 'blued', 1.1, 'x')
        ext(ring(58, 47, 11) - Point(0, AX).buffer(18.6, quad_segs=12), x0+s*(W/2+.6), 2, 'steel', .5, 'x')
        cyl((x0+s*(W/2+1.9), 0, AX), 23, 1.6, 'ceramic', n=56, b=.5, hole=17.6)
        for a in range(8):
            t = a*pi/4+pi/8; screw(x0+s*(W/2+1.8), 25.4*cos(t)*1.02, AX+21.6*sin(t), 1.5, 'x' if s > 0 else '-x', cup=False)
    # windings: separate turns so they catch light one by one
    for j in range(9):
        t = x0-W/2+7.6+j*2.35
        lathe([(t+1.15*cos(q), 23.3+1.15*sin(q)) for q in np.linspace(0, 2*pi, 6, endpoint=False)], 'copper', 44, loop=True, p=(0, 0, AX), rad=lambda a: 1+.22*abs(cos(a))**3)
    cyl((x0, 0, AX), 21.5, W-10, 'graphite', n=40, b=.5, hole=17.2)
    def side(i):
        # armour cheek with a slot over the windings
        out = poly([(x0-19, 118), (x0-12, 110), (x0+12, 110), (x0+19, 118), (x0+19, 146), (x0+12, 154), (x0-12, 154), (x0-19, 146)], 1.5)
        ext(out - rr(21, 15, 4, x0, AX), -34, 6, 'ceramic', 1.5, seg=3)
        ext(rr(25, 19, 5, x0, AX) - rr(20, 14, 3.5, x0, AX), -37, 2.2, 'blued', .7)
        for j in range(4): box(x0-6.3+j*4.2, -33.6, AX, 1.3, 5, 15, 'blued', .4)
        for dx in (-1, 1):
            for dz in (-1, 1): screw(x0+dx*12.6, -36.9, AX+dz*15.8, 2.2)
        box(x0, -37.2, 113.6, 12, 1, 2.6, 'amber' if k == 2 else 'steel', .4)
        # rod runners
        for z in (-1, 1): cyl((x0, -21.5, AX+z*17.5), 5.6, W+7, 'steel', n=24, b=.8, hole=3.3)
    both(side)


# ---------------------------------------------------------------- the two rails
def jaw_top():
    on('JawTop')
    o = poly([(262, 162), (262, 186), (274, 196), (430, 196), (470, 188), (607, 183), (626, 172), (628, 164), (612, 158.5), (560, 160)], 2.5)
    cut = [srot(rr(15, 9, 3, 300+27*i, 179), -28) for i in range(5)]
    for c in cut: o = o - c
    ext(o, 0, 40, 'olive', 2.6, seg=3)
    ext(poly([(266, 158), (566, 157), (600, 156), (600, 163), (266, 166)], 1), 0, 27, 'graphite', 1.0)
    for y in (-1, 1): box(424, y*8.5, 156.2, 310, 5, 2.2, 'copper', .5)
    # rib cage under the slots, spine plate, rail teeth
    for i in range(12): box(290+11*i, 0, 178, 4, 35, 11, 'blued', .6)
    ext(ch(178, 27, 6, 352, 0), 197.4, 5, 'blued', 1.0, 'z')
    for i in range(16): ext(poly([(-11.5, 199), (-14, 203), (-11.5, 206.5), (11.5, 206.5), (14, 203), (11.5, 199)]), 273+10.6*i, 5.4, 'blued', .55, 'x')
    ext(ch(124, 22, 5, 530, 0), 188.5, 4, 'blued', .9, 'z')
    for x in (480, 580): screw(x, 0, 190.6, 2.8, 'z')
    def s(i):
        ext(poly([(446, 188), (476, 183), (598, 178), (613, 171), (598, 168), (478, 169.5), (446, 173)], 2), -20.6, 3, 'blued', .9)
        for j in range(7): ext(srot(rr(4, 9, 1, 492+11*j, 175), -28), -22.4, 1.6, 'steel', .45)
        for x, z in ((456, 180), (586, 174.5)): screw(x, -22.6, z, 2.7)
        for x, z in ((272, 171), (440, 190)): screw(x, -20.6, z, 3.1)
        box(355, -20.6, 166.5, 150, 2, 3, 'steel', .6)
        box(352, -20.8, 191, 120, 1.6, 2, 'blued', .5)
        # light seam that shows the charge along the rail
    both(s)
    for i, (a, b) in enumerate([(284, 330), (336, 382), (388, 434)]):
        on(f'Charge{i+1}')
        for y in (-1, 1): box((a+b)/2, y*20.4, 161.6, b-a, 1.6, 2.6, 'glow', .4)
    on('JawTop')
    # prong tip
    ext(poly([(596, 184), (629, 173), (641, 164), (640, 158), (606, 157)], 1.5), 0, 30, 'steel', 1.6, seg=3)
    for i in range(4): ext(srot(rr(2.6, 26, 1, 0, 0), 0).intersection(rr(9, 24, 0)), 0, .1, 'steel', 0, 'z') if False else box(613+5.4*i, 0, 180.6-2.1*i, 2.4, 23, 3.4, 'blued', .5)
    for y in (-1, 1):
        ext(poly([(606, 178), (626, 171.5), (634, 165), (606, 163)], 1), y*15.2, 2, 'scorch', .6); screw(613, y*16.1, 170, 2.6, 'y' if y > 0 else '-y')
    ext(poly([(604, 158.5), (636, 159.5), (636, 156), (604, 155)], .8), 0, 18, 'copper', .7)


def jaw_bottom():
    on('JawBottom')
    o = poly([(262, 101), (262, 74), (276, 62), (300, 62), (312, 68), (438, 68), (458, 78), (590, 87), (612, 95), (614, 101), (598, 106), (556, 104)], 2.5)
    ext(o, 0, 40, 'blued', 2.4, seg=3)
    ext(poly([(266, 98), (600, 101), (600, 108), (560, 108), (266, 106)], 1), 0, 27, 'graphite', 1.0)
    for y in (-1, 1): box(424, y*8.5, 108.3, 310, 5, 2.2, 'copper', .5)
    def s(i):
        ext(poly([(268, 97), (268, 78), (279, 70), (330, 70), (346, 78), (446, 78), (462, 84), (584, 92), (602, 97), (596, 101), (300, 100)], 2) - smove(rr(56, 6, 2.5), 508, 92.6), -21, 4, 'olive', 1.2)
        for j in range(5): ext(srot(rr(4, 5.4, 1, 487+10.5*j, 92.6), 24), -21, 3, 'steel', .4)
        for x, z in ((276, 89), (335, 86), (452, 88), (574, 95.5)): screw(x, -23.2, z, 2.9)
        for j in range(3): ext(srot(rr(4.4, 9, 0, 296+8*j, 84), -28), -23.2, 1.2, 'amber', .35)
        ext(ch(74, 11, 3, 394, 88.5), -23.2, 2, 'blued', .6)
        for x in (362, 426): screw(x, -24.2, 88.5, 1.7, cup=False)
    both(s)
    for i, (a, b) in enumerate([(284, 330), (336, 382), (388, 434)]):
        on(f'Charge{i+1}')
        for y in (-1, 1): box((a+b)/2, y*20.4, 103.2, b-a, 1.6, 2.4, 'glow', .4)
    on('JawBottom')
    ext(poly([(590, 88), (612, 91), (630, 98), (634, 104), (628, 108), (602, 108)], 1.5), 0, 30, 'steel', 1.6, seg=3)
    for y in (-1, 1):
        ext(poly([(598, 92), (612, 94), (627, 100), (627, 104), (598, 104)], 1), y*15.2, 2, 'scorch', .6); screw(604, y*16.1, 98, 2.6, 'y' if y > 0 else '-y')
    ext(poly([(598, 107.5), (628, 107), (628, 110), (598, 110.5)], .8), 0, 18, 'copper', .7)
    # angled hand stop, polymer
    g = poly([(318, 69), (330, 40), (346, 14), (356, 8), (380, 8), (388, 14), (396, 34), (416, 58), (438, 69)], 6, 5)
    ext(g, 0, 34, 'polymer', 5.5, seg=5)
    def h(i):
        ext(poly([(334, 58), (344, 37), (355, 20), (377, 20), (386, 38), (400, 58)], 5, 4), -17, 3, 'stipple', 1.1, seg=3)
        for j in range(6):
            z = 24+6*j; box(364, -18.8, z, 18+j*4.5, 1.5, 2.6, 'polymer', .6)
        screw(410, -17.4, 62, 2.8); screw(326, -17.2, 62, 2.6)
    both(h)
    ext(ch(128, 30, 4, 378, 0), 68, 6, 'blued', 1.0, 'z')


# ---------------------------------------------------------------- muzzle: twelve bores, one for each slug
def muzzle():
    on('Body')
    h = Point(0, AX).buffer(24, quad_segs=16)
    holes = [(0+7.2*cos(a), AX+7.2*sin(a)) for a in (pi/2, pi/2+2*pi/3, pi/2+4*pi/3)] + [(17*cos(a), AX+17*sin(a)) for a in [2*pi*i/9+.17 for i in range(9)]]
    f = h
    for y, z in holes: f = f - Point(y, z).buffer(4.1, quad_segs=5)
    ext(f, 590, 22, 'steel', .9, 'x')
    ext(h.buffer(-1), 572, 8, 'scorch', .6, 'x')
    for y, z in holes: cyl((601.3, y, z), 5, 1.6, 'scorch', n=20, b=.4, hole=4.0)
    lathe([(566, 21), (566, 26), (569, 27.5), (598, 27.5), (603, 26.2), (603, 24.6), (601, 23.6), (566, 23.6)], 'blued', 64, loop=True, p=(0, 0, AX))
    for x in (573, 579): cyl((x, 0, AX), 28.4, 2.6, 'copper', n=64, b=.5, hole=27)
    for i in range(12):
        a = 2*pi*i/12
        if abs(sin(a)) > .75: continue
        with at(589, 0, AX, rx=math.degrees(a)): box(0, 27.7, 0, 13, 2.4, 4.4, 'steel', .6)
    on('Charge3'); ext(h.buffer(-2), 577, 1.2, 'glow', .2, 'x'); on('Body')


# ---------------------------------------------------------------- power cell instead of the drum
def cell():
    on('Cell')
    with at(140, 0, 34, ry=-9):
        body = poly([(-41, 2), (-38, -92), (-30, -101), (30, -101), (41, -90), (44, 2)], 4, 4)
        win = [rr(19, 58, 6, -15.5, -45, 5), rr(19, 58, 6, 14.5, -45, 5)]
        o = body
        for w in win: o = o - w
        ext(o, 0, 44, 'polymer', 3.2, seg=3)
        ext(poly([(-35, 0), (-35, 8), (-30, 14), (32, 14), (37, 8), (37, 0)], 2), 0, 38, 'blued', 1.6)
        ext(rr(62, 26, 2, 1, 0), 20, 14, 'steel', 1.0, 'z')
        for i in range(5): box(-20+10*i, 0, 28, 5, 20, 5, 'copper', .7)
        for x in (-15.5, 14.5):
            on('CellGlow'); cyl((x, 0, -45), 7.4, 62, 'glow', 'z', 32, 2.2); on('Cell')
            cyl((x, 0, -17), 9.3, 6, 'copper', 'z', 32, .9); cyl((x, 0, -73), 9.3, 6, 'copper', 'z', 32, .9)
            for z in (-31, -45, -59): cyl((x, 0, z), 9.0, 1.8, 'steel', 'z', 32, .4, 7.5)
        def s(i):
            fr = body.buffer(-5, join_style='mitre')
            for w in win: fr = fr - w.buffer(2.6, quad_segs=5)
            ext(fr, -22, 4, 'olive', 1.3, seg=3)
            for x in (-15.5, 14.5):
                ext(rr(24, 63, 8, x, -45, 6) - rr(18.6, 57.6, 5.6, x, -45, 5), -23.8, 3, 'blued', .8)
            for x, z in ((-32, -8), (35, -8), (-29, -88), (32, -87)): screw(x, -24.3, z, 2.7)
            ext(ch(30, 9, 2, 0, -89), -24.3, 1.6, 'blued', .5)
            for j in range(4): ext(srot(rr(3.2, 6.4, 0, -9+6*j, -89), -28), -25.3, .9, 'amber', .3)
            for j in range(6): box(-41.2, -11, -20-11*j, 2.6, 18, 4.4, 'polymer', .8)
        both(s)
        # base shoe and pull loop
        ext(poly([(-33, -98), (-27, -108), (28, -108), (37, -97)], 2), 0, 48, 'rubber', 2.4, seg=3)
        ext(poly([(-20, -106), (-14, -122), (14, -122), (22, -106)], 4, 5) - poly([(-12, -100), (-9, -116), (9, -116), (13, -100)], 3, 4), 0, 12, 'amber', 1.8, seg=3)


# ---------------------------------------------------------------- pop-up radiator on the spine, and the sight
def radiator():
    on('Body')
    ext(ch(128, 46, 7, -36, 0) - rr(110, 32, 3, -36, 0), 186, 9, 'blued', 1.3, 'z')
    ext(rr(112, 34, 2, -36, 0), 183, 3, 'scorch', .5, 'z')
    for x in (-94, 22):
        for y in (-18, 18): screw(x, y, 190.3, 2.7, 'z')
    on('Radiator')
    ext(rr(107, 29, 2.4, -36, 0), 186, 4, 'copper', .9, 'z')
    for i in range(19):
        x = -86+5.55*i
        ext(poly([(-13.6, 186), (-13.6, 194), (-10.5, 197.5), (10.5, 197.5), (13.6, 194), (13.6, 186)]), x, 2.1, 'fin', .45, 'x')
    for y in (-1, 1): box(-36, y*8.6, 197.4, 106, 3.4, 2, 'steel', .6)


def sight():
    on('Body')
    ext(ch(66, 34, 5, 82, 0), 185.5, 8, 'blued', 1.2, 'z')
    ext(poly([(56, 188), (58, 199), (64, 203), (98, 203), (108, 197), (110, 188)], 1.5), 0, 29, 'polymer', 1.8, seg=3)
    hood = poly([(-19, 198), (-19, 229), (-13, 236), (13, 236), (19, 229), (19, 198)], 1.5) - poly([(-15.2, 203), (-15.2, 227.5), (-11.5, 232), (11.5, 232), (15.2, 227.5), (15.2, 203)], 1.5)
    ext(hood, 95, 14, 'blued', 1.1, 'x')
    ext(poly([(-15.6, 202), (-15.6, 228), (-11.7, 232.4), (11.7, 232.4), (15.6, 228), (15.6, 202)]), 98, 1.6, 'glass', .3, 'x')
    for y in (-1, 1):
        ext(poly([(66, 200), (88, 200), (88, 226), (80, 214), (66, 207)], 1.5), y*17, 4, 'blued', 1.0)
        cyl((74, y*20, 203), 5, 4, 'steel', 'y', 24, .7); screw(100, y*19.4, 215, 2.2, 'y' if y > 0 else '-y')
    # three charge pips under the glass, facing the shooter
    ext(poly([(56, 195), (62, 203.8), (66, 203.8), (66, 195)], .6), 0, 24, 'blued', .5)
    for i in range(3):
        on(f'Charge{i+1}')
        with at(58.6, -7+7*i, 200.2, ry=-34): box(0, 0, 0, 1.6, 5, 4.2, 'glow', .4)
    on('Charge1'); cyl((97, 0, 214.5), .9, .6, 'glow', 'x', 16, .1); on('Body')


# ---------------------------------------------------------------- cables, reserve capacitors in the stock
def cables():
    on('Body')
    for (y, z, dz, m) in ((-33, 99, -9, 'braid'), (-36.5, 107, -8, 'cable')):
        tube([(196, y+1, z-6), (207, y-5.5, z-7+dz*.35), (226, y-9.5, z-10+dz*.5), (247, y-6, z-9), (262, y+7, z-10), (274, y+13, z-11)], 3.4, m, 14, 12, .05 if m == 'braid' else 0)
    tube([(196, 34, 100), (209, 40, 92), (228, 43, 89), (249, 39, 90), (263, 26, 88), (275, 20, 86)], 3.8, 'braid', 14, 12, .05)
    for y, z in ((-33, 93), (-36.5, 101), (34, 100)):
        with at(196, y, z): cyl((0, 0, 0), 5.4, 11, 'steel', n=6, b=.8); cyl((7, 0, 0), 4.6, 5, 'amber', n=24, b=.6)
    # stock bank: two reserve capacitors in the open frame
    for z, a, b in ((107, -311, -242), (81, -311, -262)):
        cyl(((a+b)/2, 0, z), 11, b-a, 'ceramic', n=40, b=1.6)
        for x in (a+3, b-3): cyl((x, 0, z), 11.9, 7, 'copper', n=40, b=.9)
        for x in (a+12, b-12): cyl((x, 0, z), 11.5, 2, 'blued', n=40, b=.5)
        cyl((b+4, 0, z), 5, 9, 'steel', n=6, b=.8)
        ext(rr(b-a-30, 5.5, 2, (a+b)/2, z), 0, 22.7, 'amber', .3)
    ext(poly([(-319, 63), (-319, 124), (-314, 124), (-314, 74), (-312, 66)], 1), 0, 26, 'blued', 1.1)
    tube([(-238, 0, 107), (-231, 0, 104), (-229, 0, 97), (-236, 0, 88), (-247, 0, 82), (-256, 0, 81)], 2.6, 'braid', 12, 10, .05)


def screen():
    on('Body')
    ext(ch(92, 34, 7, -15, 117) , -34, 4.6, 'blued', 1.1, seg=3)
    ext(rr(76, 20, 3, -15, 118), -36.2, 1.2, 'screen', .4)
    for x in (-56.5, 26.5): screw(x, -36.6, 117, 2.6)
    for i in range(12):
        on(f'Charge{i//4+1}'); ext(srot(rr(3.4, 11, .5, -46+5.6*i, 118), -14), -37, .8, 'glow', .2)
    on('Body')


COILS = (293, 338, 383)      # rest, packed to the rear
COIL_RUN = (16, 62, 108)     # forward stroke of each at full charge


def build():
    PARTS.clear()
    collar(); core(); glowtubes()
    for k, x in enumerate(COILS): coil(k, x)
    jaw_top(); jaw_bottom(); muzzle(); cell(); radiator(); sight(); screen(); cables()
    return PARTS


if __name__ == '__main__':
    p = build(); print(len(p), 'parts', sum(len(a[3]) for a in p), 'triangles')
    for b, m, v, f in p:
        e = np.sort(np.concatenate([f[:, [0, 1]], f[:, [1, 2]], f[:, [2, 0]]]), axis=1); u, c = np.unique(e, axis=0, return_counts=True)
        if (c != 2).any(): print('open', b, m, v.min(0).round(), v.max(0).round())
