"""A head like a picture's, front and side, on our own mesh (docs/design/tieflings.md "Heads").
The same landmark finder looks at the picture and at our plain head, so each of its 478 points is a place on our skin. The plain person is
moved along 100 ways real people differ (ICT-FaceKit) and MakeHuman's own noses and lips until front points and side outline agree; one
smooth warp does the rest.      python3 fit.py 0 4 ...   -> face_<n>.npy (metres, both halves alike)"""
import sys, os, glob, gzip, json, numpy as np, cv2
os.environ.setdefault('SEX', 'm')
sys.path.insert(0, '/home/user/rim3d/tools/races/orc')
import lab as L, solve as Q, rails as RA
import marks as MK
from PIL import Image
T = '/home/user/tf/'; S = L.S; F = L.H.faces
IDS = json.load(open('/home/user/rim3d/tools/races/orc/ids.json'))
MAN = {0, 1, 2, 3, 8, 9, 10, 11}      # 0-7 the human-like sheet, 8-15 the fiendish one
# On the side picture, in the sheet's own pixels: rows of eye, under the nose, mouth line, chin; then places (column, row).
def _g(i, x, y): return (int(i % 8 * 2172 / 8) - 6 + x / 5, 412 + y / 5)
SIDE = {
    0: dict(eye=585, sub=800, mouth=903, chin=1120, at=dict(eye_out=(592, 585), corner=(475, 900), wing=(440, 765), e_tip=(1112, 522), e_lobe=(920, 812), e_root=(885, 595), e_low=(885, 790), e_up=(960, 550), e_back=(1075, 690)), clear=520),
    4: dict(eye=612, sub=828, mouth=933, chin=1125, at=dict(eye_out=(488, 612), corner=(380, 935), wing=(348, 785), e_tip=(1003, 525), e_lobe=(850, 822), e_root=(825, 590), e_low=(818, 800), e_up=(900, 545), e_back=(975, 690)), clear=350),
    1: dict(eye=580, sub=795, mouth=900, chin=1125, at=dict(eye_out=(570, 580), corner=(460, 900), wing=(430, 755), e_tip=(1052, 515), e_lobe=(915, 800), e_root=(860, 585), e_low=(890, 790), e_up=(950, 535), e_back=(1035, 660)), clear=330),
    2: dict(eye=590, sub=795, mouth=905, chin=1115, at=dict(eye_out=(615, 590), corner=(490, 905), wing=(460, 760), e_tip=(1145, 540), e_lobe=(950, 815), e_root=(910, 630), e_low=(925, 800), e_up=(1025, 572), e_back=(1115, 690)), clear=400),
    3: dict(eye=585, sub=800, mouth=912, chin=1132, at=dict(eye_out=(540, 585), corner=(420, 912), wing=(385, 760), e_tip=(1077, 465), e_lobe=(880, 800), e_root=(840, 600), e_low=(855, 790), e_up=(920, 530), e_back=(1040, 650)), clear=290),
    5: dict(eye=632, sub=835, mouth=942, chin=1138, at=dict(eye_out=(595, 630), corner=(452, 942), wing=(425, 790), e_tip=(1135, 585), e_lobe=(920, 850), e_root=(890, 655), e_low=(890, 835), e_up=(980, 610), e_back=(1090, 725)), clear=580),
    6: dict(eye=635, sub=835, mouth=942, chin=1137, at=dict(eye_out=(505, 630), corner=(380, 945), wing=(360, 795), e_tip=(1015, 600), e_lobe=(830, 860), e_root=(828, 665), e_low=(805, 850), e_up=(890, 628), e_back=(985, 740)), clear=735),
    7: dict(eye=610, sub=820, mouth=925, chin=1118, at=dict(eye_out=(475, 610), corner=(355, 925), wing=(330, 775), e_tip=(1005, 575), e_lobe=(820, 845), e_root=(790, 665), e_low=(790, 830), e_up=(880, 605), e_back=(960, 720)), clear=565),
    8: dict(eye=638, sub=870, mouth=990, chin=1235, at=dict(eye_out=(540, 635), corner=(435, 990), wing=(400, 845), e_tip=(1145, 585), e_lobe=(930, 875), e_root=(890, 650), e_low=(890, 860), e_up=(975, 605), e_back=(1090, 730)), clear=700),
    9: dict(eye=630, sub=855, mouth=985, chin=1235, at=dict(eye_out=(540, 632), corner=(425, 980), wing=(410, 820), e_tip=(1175, 560), e_lobe=(920, 860), e_root=(905, 640), e_low=(900, 840), e_up=(990, 585), e_back=(1090, 730)), clear=440),
    10: dict(eye=600, sub=840, mouth=955, chin=1190, at=dict(eye_out=(440, 600), corner=(345, 955), wing=(300, 800), e_tip=(1050, 520), e_lobe=(810, 825), e_root=(785, 610), e_low=(785, 810), e_up=(880, 555), e_back=(990, 680)), clear=612),
    11: dict(eye=600, sub=850, mouth=965, chin=1210, at=dict(eye_out=(430, 600), corner=(345, 965), wing=(300, 810), e_tip=(1000, 475), e_lobe=(800, 805), e_root=(780, 590), e_low=(780, 790), e_up=(860, 510), e_back=(965, 650)), clear=375),
    12: dict(eye=635, sub=860, mouth=985, chin=1180, at=dict(eye_out=(355, 635), corner=(260, 985), wing=(225, 830), e_tip=(960, 535), e_lobe=(760, 830), e_root=(735, 620), e_low=(735, 810), e_up=(810, 570), e_back=(920, 690)), clear=300),
    13: dict(eye=640, sub=870, mouth=995, chin=1200, at=dict(eye_out=(365, 640), corner=(255, 995), wing=(220, 835), e_tip=(950, 560), e_lobe=(715, 865), e_root=(690, 690), e_low=(695, 850), e_up=(790, 610), e_back=(900, 720)), clear=420),
    14: dict(eye=650, sub=870, mouth=1000, chin=1205, at=dict(eye_out=(375, 650), corner=(280, 1000), wing=(240, 835), e_tip=(960, 545), e_lobe=(775, 855), e_root=(760, 640), e_low=(760, 840), e_up=(830, 580), e_back=(925, 690)), clear=700),
    15: dict(eye=645, sub=870, mouth=1000, chin=1210, at=dict(eye_out=(380, 650), corner=(265, 1000), wing=(230, 840), e_tip=(1015, 560), e_lobe=(765, 870), e_root=(740, 660), e_low=(740, 850), e_up=(850, 600), e_back=(960, 720)), clear=640),
}
SP = L.asset  # noqa


def load(f):
    d = np.zeros((L.NV, 3)); a = np.array([l.split() for l in gzip.open(f, 'rt') if l.strip() and l[0] != '#'], float); d[a[:, 0].astype(int)] = a[:, 1:]; return L.B.metres(d)


def modes():
    f = T + 'modes.npy'
    if not os.path.exists(f): np.save(f, np.stack([load(g) for g in sorted(glob.glob(T + 'ict/*.target.gz'))]))
    return np.load(f)


MIR = Q.MIR
_all = L.base('m'); from scipy.spatial import cKDTree
MIRA = cKDTree(_all).query(_all * [-1, 1, 1])[1]
sym = lambda D: (D + D[MIRA] * [-1, 1, 1]) / 2
HAND = ['nose-width1-', 'nose-width2-', 'nose-width3-', 'nose-point-width-', 'nose-flaring-', 'nose-volume-', 'nose-base-', 'nose-hump-', 'nose-greek-', 'nose-curve-', 'nose-point-', 'nose-scale-depth-', 'nose-nostrils-width-', 'mouth-upperlip-volume-', 'mouth-lowerlip-volume-', 'mouth-upperlip-height-', 'mouth-lowerlip-height-', 'mouth-cupidsbow-', 'mouth-angles-',
        'chin-width-', 'chin-prominent-', 'chin-height-', 'chin-bones-', 'eye-height1-', 'eye-height2-', 'eye-height3-', 'eye-push1-', 'eye-push2-', 'eye-corner1-', 'eye-corner2-', 'eye-bag-', 'eye-bag-height-', 'eye-epicanthus-', 'cheek-bones-', 'cheek-inner-', 'cheek-volume-', 'head-scale-horiz-', 'head-scale-depth-', 'forehead-scale-vert-', 'forehead-nubian-', 'forehead-temple-', 'eyebrows-trans-', 'chin-jaw-drop-']


def hands():
    "MakeHuman's own sliders as ways: the plus and minus ends apart"
    o, n = [], []
    for h in HAND:
        for e in ('incr', 'decr', 'up', 'down', 'forward', 'backward', 'convex', 'concave', 'in', 'out'):
            t = []
            for p in ('', 'l-', 'r-'):
                if p + h + e in L.H.names: t.append(L.B.metres(L.H.target(p + h + e)))
            if t: o.append(sym(sum(t))); n.append(h + e)
    return np.stack(o), n


def seen(p, tag, view='front', scale=3000, size=(900, 1000), centre=None):
    "our head as the finder likes it: skin, lips, brows and eyes in colour"
    f = f'/tmp/see_{tag}.png'; c = centre or (0., float(p[IDS['eye_in'], 2]) - .03)
    J = dict(p=np.asarray(p).tolist(), out=f, view=view, centre=c, scale=scale, size=size)
    np.savez(f'/tmp/see_{tag}.npz', p=p[:S], faces=F, **eyeballs(p), lips=RA.LIPS)
    json.dump({**J, 'p': None, 'npz': f'/tmp/see_{tag}.npz'}, open(f'/tmp/see_{tag}.json', 'w')); return f'/tmp/see_{tag}.json', f


G = json.load(open(L.D + 'mesh_metadata/basemesh_vertex_groups.json'))
ids = lambda n: np.concatenate([np.arange(a, b + 1) for a, b in G[n]]).astype(int)
EYE = [ids('helper-l-eye'), ids('helper-r-eye')]


def eyeballs(p):
    o = {}
    for k, e in enumerate(EYE): q = p[e]; o[f'e{k}'] = np.r_[(q.max(0) + q.min(0)) / 2, np.ptp(q[:, 0]) / 2]
    return o


def blender(js):
    import subprocess
    r = subprocess.run(['blender', '-b', '--python', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'see.py'), '--', *js], capture_output=True, text=True)
    if 'SEEDONE' not in r.stdout: print(r.stdout[-1500:], r.stderr[-1500:])


def places(p, lm, scale, size, centre):
    "each landmark as a spot on our skin: three corners and shares"
    x = (lm[:, 0] - size[0] / 2) / scale + centre[0]; z = -(lm[:, 1] - size[1] / 2) / scale + centre[1]
    tri = np.concatenate([F[:, [0, 1, 2]], F[:, [0, 2, 3]]]); tri = tri[(tri[:, 0] != tri[:, 1]) & (tri[:, 1] != tri[:, 2]) & (tri[:, 0] != tri[:, 2])]
    a, b, c = (p[tri[:, k]] for k in range(3)); n = np.cross(b - a, c - a); ok = (n[:, 1] < -1e-9) & (a[:, 2] > centre[1] - .2); tri = tri[ok]; a, b, c = a[ok], b[ok], c[ok]
    C, W = [], []
    for X, Z in zip(x, z):
        d = (b[:, 2] - c[:, 2]) * (a[:, 0] - c[:, 0]) + (c[:, 0] - b[:, 0]) * (a[:, 2] - c[:, 2]); d = np.where(abs(d) < 1e-14, 1e-14, d)
        u = ((b[:, 2] - c[:, 2]) * (X - c[:, 0]) + (c[:, 0] - b[:, 0]) * (Z - c[:, 2])) / d; v = ((c[:, 2] - a[:, 2]) * (X - c[:, 0]) + (a[:, 0] - c[:, 0]) * (Z - c[:, 2])) / d; w = 1 - u - v
        hit = np.minimum(np.minimum(u, v), w) > -1e-6; y = u * a[:, 1] + v * b[:, 1] + w * c[:, 1]
        if hit.any(): k = np.where(hit, y, 9).argmin(); W.append([u[k], v[k], w[k]])
        else:
            m = (a + b + c) / 3; k = ((m[:, 0] - X) ** 2 + (m[:, 2] - Z) ** 2).argmin(); W.append([1 / 3] * 3)
        C.append(tri[k])
    return np.array(C), np.array(W)


def fetch(sex):
    "the finder's points on our plain person"
    f = f'{T}places_{sex}.npz'
    if os.path.exists(f): z = np.load(f); return z['c'], z['w']
    p = L.base(sex); j, png = seen(p, 'base' + sex); blender([j]); im = Image.open(png).convert('RGBA'); w = Image.new('RGBA', im.size, (255,) * 4); w.alpha_composite(im)
    lm = MK.find(np.array(w.convert('RGB'))[..., ::-1]); q = json.load(open(j)); c, w = places(p[:S], lm, q['scale'], q['size'], q['centre']); np.savez(f, c=c, w=w)
    v = np.array(Image.open(png).convert('RGB'))[..., ::-1].copy(); [cv2.circle(v, (int(a), int(b)), 2, (0, 200, 0), -1) for a, b, _ in lm]; cv2.imwrite(T + f'places_{sex}.png', v); return c, w


OVAL = [10, 338, 297, 332, 284, 251, 389, 356, 454, 323, 361, 288, 397, 365, 379, 378, 400, 377, 152, 148, 176, 149, 150, 136, 172, 58, 132, 93, 234, 127, 162, 21, 54, 103, 67, 109]
LIDS = [33, 246, 161, 160, 159, 158, 157, 173, 133, 155, 154, 153, 145, 144, 163, 7]; LIDS += [263, 466, 388, 387, 386, 385, 384, 398, 362, 382, 381, 380, 374, 373, 390, 249]
LIP = [61, 146, 91, 181, 84, 17, 314, 405, 321, 375, 291, 185, 40, 39, 37, 0, 267, 269, 270, 409, 78, 95, 88, 178, 87, 14, 317, 402, 318, 324, 308, 191, 80, 81, 82, 13, 312, 311, 310, 415]
NOSE = [1, 2, 4, 5, 6, 19, 94, 97, 98, 99, 48, 49, 64, 102, 129, 131, 60, 59, 75, 166, 218, 219, 235, 240, 326, 327, 328, 278, 279, 294, 331, 358, 360, 290, 289, 305, 392, 438, 439, 455, 460, 168, 197, 195]
BROW = [70, 63, 105, 66, 107, 46, 53, 52, 65, 55, 300, 293, 334, 296, 336, 276, 283, 282, 295, 285]


def earpart(P):
    "the skin points of the ears themselves"
    w = np.linalg.norm(sum(L.H.target(s + 'ear-trans-backward') for s in ('l-', 'r-')), axis=1)[:S]; r = P[IDS['e_root']]; return (w > .55 * w.max()) & (P[:S, 1] > r[1] - .006) & (abs(P[:S, 0]) > r[0] - .006)


def hairline(P, pc, back, n):
    "middle of the skull and the hairline over it: degrees round, degrees up"
    eye = np.mean([P[e][:, 2].mean() for e in EYE]); c = np.array([0, P[IDS['e_root'], 1] - .002, eye + .022]); z = pc.z(back / 3) - c[2]; q = P[:S]; f = q[(abs(q[:, 0]) < .012) & (abs(q[:, 2] - pc.z(back / 3)) < .012) & (q[:, 1] < c[1])]; a0 = float(np.degrees(np.arctan2(z, abs(f[:, 1].min() - c[1]))))
    H = [(0, a0), (16, a0 + 2), (28, a0 + 2)] if n in MAN else [(0, a0 - .5), (7, a0 + 1.5), (18, a0 + 4.5), (30, a0 + 1.5)]; H += [(40, a0 - 3), (52, a0 - 10), (62, 0 if n in MAN else 4), (72, -17 if n in MAN else -8), (80, -24 if n in MAN else -14), (90, -2), (100, -2), (112, -22), (135, -38), (180, -44)]; return c, np.array(H, float).T


def outline(i):
    "the face's front edge on the side picture: column by row (sheet pixels)"
    im, (x0, y0) = MK.crop(i, True); g = im.min(2).astype(float); o = {}; sk_ = 22 if i in (5, 6, 7, 9) else 12 if i > 11 else 8      # past the neighbour's hair
    for r in range(im.shape[0]):
        k = np.nonzero(g[r, sk_:] < 205)[0]
        if len(k):
            c = k[0] + sk_; a, b = g[r, c - 1], g[r, c]; o[r + y0] = x0 + c - 1 + np.clip((a - 205) / max(a - b, 1), 0, 1)
    return o


def fit(i, amount=1., show=True):
    sex = 'm' if i in MAN else 'f'; B = L.base(sex); C, W = fetch(sex); lm = np.load(f'{T}marks_{i}.npy')[:468]; C, W = C[:468], W[:468]; sd = SIDE[i]
    M1 = np.stack([sym(m) for m in modes()]); M2, names = hands(); M = np.concatenate([M1, M2]); n1 = len(M1)
    keep = np.r_[np.full(n1, 1.), np.full(len(M2), 1.5)]; on = lambda P: np.einsum('kj,kji->ki', W, P[C])
    b = on(B); w = np.full(468, .5); w[LIDS] = 1.6; w[LIP] = 1.5; w[NOSE] = 1.2; w[OVAL] = 1.0; w[BROW] = .25; up = b[:, 2] > b[105, 2] + .012; w[up] = .12
    # front picture -> metres: size and place by all the points, on the plain head; the middle line by the pairs
    xy = np.c_[lm[:, 0], -lm[:, 1]]; mid = np.median([(xy[a, 0] + xy[b_, 0]) / 2 for a, b_ in ((33, 263), (133, 362), (61, 291), (129, 358), (234, 454), (172, 397))]); X = np.c_[xy[:, 0] - mid, xy[:, 1]]
    ew = (w > .3); s = np.sqrt(((b[ew][:, [0, 2]] - b[ew][:, [0, 2]].mean(0)) ** 2).sum() / ((X[ew] - X[ew].mean(0)) ** 2).sum()); z0 = b[ew, 2].mean() - s * X[ew, 1].mean(); gx, gz = X[:, 0] * s, X[:, 1] * s + z0
    # side picture: its rows onto the front's
    fr = lambda *k: float(np.mean([lm[j, 1] for j in k])); rows_f = [fr(33, 133, 263, 362), lm[2, 1] + 1.0, fr(13, 14), lm[152, 1]]; px = lambda r: 412 + r / 5; rows_s = [px(sd[k]) for k in ('eye', 'sub', 'mouth', 'chin')]
    k_ = (rows_f[3] - rows_f[0]) / (rows_s[3] - rows_s[0]); rs = [rows_s[0] - 100, *rows_s, rows_s[3] + 100]; rf = [rows_f[0] - 100 * k_, *rows_f, rows_f[3] + 100 * k_]
    zs = lambda r: -np.interp(r, rs, rf) * s + z0; ss = s * k_
    edge = outline(i); top = px(sd['clear']); R = np.array([r for r in edge if r >= top and r <= rows_s[3] + 2]); ex = np.array([edge[r] for r in R]); ez = zs(R); o = np.argsort(ez); ez, ex = ez[o], ex[o]
    MIDV = np.r_[RA.path(IDS['fore_hi'], IDS['up_low'], RA.MID), RA.path(IDS['low_top'], IDS['chin'], RA.MID)]; at = {('e_up' if k == 'e_up' else k): v for k, v in sd['at'].items()}
    vid = dict(eye_out=IDS['eye_out'], corner=RA.CORNER, wing=IDS['wing'])
    c = np.zeros(len(M)); Y0 = None; P = B.copy()
    for it in range(14):
        q = on(P); rows, rhs, ww = [], [], []
        def add(coef, g, v): rows.append(coef); rhs.append(g); ww.append(v)
        mo = np.einsum('kj,mkji->mki', W, M[:, C]); q0 = on(B)
        # where along our own middle line the picture's outline lies: same height
        pm = P[MIDV]; use = (pm[:, 2] < ez.max()) & (pm[:, 2] > ez.min()); xs = np.interp(pm[:, 2], ez, ex)
        off = np.median(pm[use, 1] - xs[use] * ss) if it == 0 else off + np.mean(pm[use, 1] - xs[use] * ss - off) * .6 if it < 5 else off
        A = [(mo[:, k, 0], gx[k] - q0[k, 0], w[k]) for k in range(468)] + [(mo[:, k, 2], gz[k] - q0[k, 2], w[k]) for k in range(468)]
        # outline: distance along its normal
        ny = np.gradient(ex * ss, ez + np.arange(len(ez)) * 1e-9)
        for v, u, x_ in zip(MIDV, use, xs):
            if not u: continue
            sl = np.clip(np.interp(P[v, 2], ez, ny), -3, 3); L_ = np.sqrt(1 + sl * sl); A.append(((M[:, v, 1] - sl * M[:, v, 2]) / L_, (x_ * ss + off - P[v, 1]) / L_ + ((P - B)[v, 1] - sl * (P - B)[v, 2]) / L_, 2.2))
        for n, v in vid.items(): X_, Yr = _g(i, *at[n]); A.append((M[:, v, 1], X_ * ss + off - B[v, 1], 1.5))
        J = np.array([a[0] for a in A]); y = np.array([a[1] for a in A]); v = np.array([a[2] for a in A])
        r = np.abs(J @ c - y) * 1000; v = v / np.sqrt(1 + (r / 4) ** 2)
        J1 = J * v[:, None] * 1000; y1 = y * v * 1000; H = J1.T @ J1 + np.diag((keep / amount * 3.2) ** 2); g = J1.T @ y1
        # MakeHuman's sliders only go one way
        lo = np.r_[np.full(n1, -2.6), np.zeros(len(M2))]; hi = np.r_[np.full(n1, 2.6), np.full(len(M2), 1.)]; free = np.ones(len(M), bool); cn = c.copy()
        for _ in range(12):
            cn[free] = np.linalg.solve(H[np.ix_(free, free)], g[free] - H[np.ix_(free, ~free)] @ cn[~free]); bad = free & ((cn < lo) | (cn > hi))
            if not bad.any(): break
            cn = np.clip(cn, lo, hi); free &= ~bad
        c = cn; P = B + np.tensordot(c, M, 1)
    q = on(P); e = np.hypot(q[:, 0] - gx, q[:, 2] - gz) * 1000
    if show:
        print(i, 'front mm: mean %.2f lids %.2f lips %.2f nose %.2f edge %.2f' % (e[~up].mean(), e[LIDS].mean(), e[LIP].mean(), e[NOSE].mean(), e[[k for k in OVAL if not up[k]]].mean()), 'way max', round(abs(c[:n1]).max(), 2), [(names[k], round(float(c[n1 + k]), 2)) for k in np.argsort(-c[n1:])[:9]])
    # the rest by one smooth warp
    pts, d, loose = [], [], []
    for k in range(468):
        if up[k] or k in BROW: continue
        pts.append(q[k]); d.append([gx[k] - q[k, 0], 0, gz[k] - q[k, 2]]); loose.append(1.2 / w[k])
    pm = P[MIDV]; use = (pm[:, 2] < ez.max()) & (pm[:, 2] > ez.min())
    for v_, u in zip(MIDV, use):
        if u:
            sl = np.clip(np.interp(P[v_, 2], ez, ny), -3, 3); t = (np.interp(P[v_, 2], ez, ex) * ss + off - P[v_, 1]) / (1 + sl * sl); pts.append(P[v_]); d.append([0, t, -sl * t]); loose.append(.6)
    for n, v_ in vid.items(): X_, _r = _g(i, *at[n]); pts.append(P[v_]); d.append([0, X_ * ss + off - P[v_, 1], 0]); loose.append(2.)
    far = np.nonzero((P[:S, 2] > B[IDS['eye_in'], 2] + .085) | (P[:S, 1] > B[IDS['e_root'], 1]) & (P[:S, 2] > .5))[0][::25]; pts += list(P[far]); d += [np.zeros(3)] * len(far); loose += [1.] * len(far)
    pts, d, loose = np.array(pts), np.array(d), np.array(loose); pts = np.r_[pts, pts * [-1, 1, 1]]; d = np.r_[d, d * [-1, 1, 1]]; loose = np.r_[loose, loose]
    _, u = np.unique(np.round(pts, 4), axis=0, return_index=True); pts, d, loose = pts[u], d[u], loose[u]
    K = lambda x: np.exp(-(np.linalg.norm(x[:, None] - pts[None], axis=2) / .022) ** 1.)
    sol = np.linalg.solve(K(pts) + np.diag((loose * .55) ** 2), d); hd = np.nonzero(P[:, 2] > .45)[0]; D = np.zeros_like(P); D[hd] = K(P[hd]) @ sol
    for e_ in EYE: D[e_] = D[e_].mean(0)
    D = sym(D); P = P + D; q = on(P); e = np.hypot(q[:, 0] - gx, q[:, 2] - gz) * 1000
    if show: print('   after the warp %.2f, moved most %.1f mm' % (e[~up].mean(), np.linalg.norm(D, axis=1).max() * 1000))
    pic = dict(s=s, z0=z0, mid=mid, ss=ss, off=off, rs=list(rs), rf=list(rf)); json.dump({k: (np.asarray(v_).tolist()) for k, v_ in pic.items()}, open(f'{T}pic_{i}.json', 'w')); np.save(f'{T}way_{i}.npy', c)
    return P


class Pic:
    "metres to the sheet's pixels and back, for one head"
    def __init__(o, i): o.i = i; o.__dict__.update(json.load(open(f'{T}pic_{i}.json')))
    def z(o, row): return -np.asarray(row, float) * o.s + o.z0
    def x(o, col): return (np.asarray(col, float) - o.mid) * o.s
    def zs(o, row):
        "side view's rows; past the marks it goes on at the same slope"
        r, a, b = np.asarray(row, float), np.array(o.rs, float), np.array(o.rf, float); k = (b[-1] - b[0]) / (a[-1] - a[0]); return o.z(np.interp(r, a, b) + k * (np.minimum(r - a[0], 0) + np.maximum(r - a[-1], 0)))
    def y(o, col): return np.asarray(col, float) * o.ss + o.off
    def g(o, x, y): c, r = _g(o.i, x, y); return o.y(c), o.zs(r)


if __name__ == '__main__':
    for n in map(int, sys.argv[1:]): np.save(f'{T}face_{n}.npy', fit(n))
