"""What the whole figure adds to the head: body and stance, tail, underwear and the body's own skin detail (places in sneed's front and side pictures)."""
import numpy as np, cv2, os
from fit import *
import hide as HD, parts as PT, strokes
from scipy.interpolate import CubicSpline, PchipInterpolator
unit = lambda v: v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)
MAN_ = dict(sf=(405., 1236., 1115.), ss=(298., 874., 778., 652.), up=(.069, -.017, -.264), low=(.022, -.115, -.24), hand=(-.01, -.05, -1.),
    tail=[(318, 425, 653), (340, 455, 658), (350, 500, 662), (355, 550, 670), (366, 600, 690), (386, 632, 722), (411, 645, 760), (435, 630, 800), (447, 602, 818), (443, 578, 813)], tip=(431, 550, 808))
WOMAN_ = dict(sf=(862., 1236., 1068.), ss=(1112., 874., 749., 1498.), up=(.058, -.012, -.25), low=(.050, -.095, -.24), hand=(0., -.05, -1.),
    tail=[(1136, 425, 1498), (1159, 455, 1500), (1171, 490, 1503), (1180, 540, 1510), (1191, 592, 1528), (1211, 632, 1560), (1236, 646, 1597), (1262, 631, 1632), (1275, 603, 1650), (1272, 580, 1646)], tip=(1260, 554, 1640))


class Stand:
    "the pictures' own places on the standing figure"
    def __init__(o, n):
        o.men = n in MAN; o.sex = 'm' if o.men else 'f'; o.k = MAN_ if o.men else WOMAN_; o.B = B = L.base(o.sex); o.foot = B[:S, 2].min(); o.eye = np.mean([B[e][:, 2].mean() for e in EYE]); h = o.eye - o.foot; o.SF, o.SS = o.k['sf'][2] / h, o.k['ss'][2] / h; o.heel = B[:S][B[:S, 2] < o.foot + .04][:, 1].max(); o.form = np.load(f'{T}form_{o.sex}.npy')
    def turns(o, P):
        "our body under this head, arms down as in the pictures"
        J = L.joints(P); Tn = {}
        for s, sg in (('_l', 1), ('_r', -1)):
            f = np.array([sg, 1, 1]); a, b, c, d = (J[x + s] for x in ('upperarm', 'lowerarm', 'hand', 'middle_01')); ru = L.rot(b - a, np.array(o.k['up']) * f); rl = L.rot(ru @ (c - b), np.array(o.k['low']) * f) @ ru; Tn['upperarm' + s], Tn['lowerarm' + s], Tn['hand' + s] = ru, rl, L.rot(rl @ (d - c), np.array(o.k['hand']) * f) @ rl
        return Tn
    def body(o, P): P = P + (o.form - o.B); q = L.pose(P, o.turns(P))[0]; o.done = strokes.height(o, q[:S], Q.normals(q[:S]), 11); return q
    def side(o, x, y, back): return np.array([(o.k['ss'][3] - back) / o.SS, o.heel + (x - o.k['ss'][0]) / o.SS, o.foot + (o.k['ss'][1] - y) / o.SS])
    def px(o, p, back=False): return (np.c_[abs(p[:, 0]) * o.SS, o.k['ss'][1] - (p[:, 2] - o.foot) * o.SS] if back else np.c_[abs(p[:, 0]) * o.SF, o.k['sf'][1] - (p[:, 2] - o.foot) * o.SF])


def tail(st, P, skin, seed=0, rows=420, around=72):
    "thick at the root, evenly thinner, an arrow at the end; rings of skin, fine scales, a paler underside"
    from hide import noise
    pts = np.array([st.side(*a) for a in st.k['tail']]); q = P[:S]; i = np.argmin(np.linalg.norm(q - pts[0], axis=1)); pts = np.r_[[pts[0] + [0, -.045, .010]], pts]; l = np.r_[0, np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))]; ln = l[-1]; cs = CubicSpline(l / ln, pts); t = np.linspace(0, 1, rows); c = cs(t); D = unit(np.gradient(c, axis=0))
    s = np.zeros_like(c); s[0] = unit(np.cross(D[0], [1, 0, 0]))
    for j in range(1, rows): s[j] = unit(s[j - 1] - D[j] * (s[j - 1] @ D[j]))
    b = np.cross(D, s); a = np.linspace(0, 2 * np.pi, around, endpoint=False); A, U = np.meshgrid(a, t * ln); r0 = (.0275 if st.men else .0250); r = PchipInterpolator([0, .06, .14, .5, .85, 1], [r0 * 1.75, r0 * 1.35, r0 * 1.04, r0 * .84, r0 * .58, r0 * .40])(t)
    p0 = np.stack([np.cos(A) * r[:, None], np.sin(A) * r[:, None], U], -1).reshape(-1, 3); n_ = lambda c_, sd, o=1, m=(1, 1, 1): noise(p0 * np.array(m), c_, 900 + sd + seed, o).reshape(A.shape)
    ring = n_(.010, 1, 2, (.25, .25, 1)); fine = n_(.0022, 2, 2); fold = np.exp(-(np.abs(n_(.007, 3, 2, (.35, .35, 1))) / .10) ** 2); big = n_(.035, 4, 2)
    R = r[:, None] * (1 + .020 * ring + .008 * fine - .022 * fold + .02 * big); p = c[:, None] + (np.cos(A) * R)[..., None] * s[:, None] + (np.sin(A) * R)[..., None] * b[:, None]
    lin = lambda v: np.where(np.asarray(v) <= .04045, np.asarray(v) / 12.92, ((np.asarray(v, float) + .055) / 1.055) ** 2.4); base = lin(np.array(skin) * [1.02, .98, 1.]); col = base * (1 + .16 * big + .10 * fine + .08 * ring - .30 * fold)[..., None]; col = col * (1 - .12 * (t[:, None] ** 2))[..., None]
    F_ = [(i_ * around + j, i_ * around + (j + 1) % around, (i_ + 1) * around + (j + 1) % around, (i_ + 1) * around + j) for i_ in range(rows - 1) for j in range(around)]; out = [dict(mat='tail', p=p.reshape(-1, 3), faces=F_, col=np.clip(col, .002, 1).reshape(-1, 3), rough=.5, grain=900)]
    # the arrow: a flat pointed leaf with two barbs swept back, a ridge down the middle, sharp edge
    e, tp = c[-1], st.side(*st.k['tip']); d = unit(tp - e); w = unit(np.cross(d, [.55, -1, .1])); nn = np.cross(d, w); Ls = .078; W = 41; H = 90; v = np.linspace(-1, 1, W); u = np.linspace(-.16, 1, H); hw = np.interp(u, [-.16, 0, .10, .30, .7, 1], [.0, .012, .0235, .0205, .0085, .0004]); hw[u < .10] = np.interp(u[u < .10], [-.16, .10], [.0265, .0245]); inner = np.interp(u, [-.16, .02], [.86, 0]); P2 = []; C2 = []
    for sgn in (1, -1):
        for j, x in enumerate(u):
            f = np.sign(v) * (inner[j] + (1 - inner[j]) * abs(v)); f[W // 2] = 0 if inner[j] < .02 else f[W // 2 - 1]; th = .0085 * np.clip(1 - abs(f), 0, 1) ** .7 * np.interp(x, [-.16, .05, 1], [.35, 1, .25]); P2.append(e + d * (x * Ls + .012) + (f * hw[j])[:, None] * w + (sgn * th)[:, None] * nn); C2.append(np.outer(1 - .25 * abs(f) - .2 * max(x, 0) + .10 * np.sin(f * 23 + x * 40) * .5, base * .62))
    fc = lambda o_, flip: [((o_ + i_ * W + j, o_ + i_ * W + j + 1, o_ + (i_ + 1) * W + j + 1, o_ + (i_ + 1) * W + j)[::-1 if flip else 1]) for i_ in range(H - 1) for j in range(W - 1) if not (inner[i_] > .02 and j in (W // 2 - 1, W // 2))]
    out.append(dict(mat='barb', p=np.concatenate(P2), faces=fc(0, 0) + fc(H * W, 1), col=np.clip(np.concatenate(C2), .002, 1), rough=.42, grain=900)); return out


CLOTH = dict(m=(None, None), f=([np.array(v, float) for v in ([(0, 605), (110, 577), (150, 570), (150, 600), (110, 602), (75, 624), (40, 655), (12, 684), (0, 684)], [(0, 438), (110, 434), (110, 385), (92, 380), (80, 352), (64, 312), (62, 262), (51, 262), (48, 310), (32, 346), (0, 361)])], [np.array(v, float) for v in ([(0, 419), (75, 405), (110, 402), (110, 420), (75, 428), (50, 447), (25, 464), (8, 480), (0, 480)], [(0, 319), (90, 317), (90, 290), (64, 291), (44, 279), (27, 232), (33, 185), (23, 185), (14, 210), (0, 215)])]))
def cloth(st, s, f):
    "0..1: under cloth, and how near its hem"
    men = st.men; z = f.p[:, 2] - st.foot; arm = s.on_arm; ia = [i for i, b in enumerate(L.BN) if b.startswith(('upperarm', 'lowerarm', 'hand'))]; Wa = f.on(L.W[:S][:, ia].sum(1))
    if men: m = ((z > .797) & (z < 1.0 + .01 * f.n[:, 1]) & (arm < .3)).astype('f4')
    else:
        m = np.zeros(len(z), 'f4')
        for back, polys in ((False, CLOTH['f'][0]), (True, CLOTH['f'][1])):
            q = st.px(f.p, back); band = (st.px(f.p)[:, 1] > 384) & (st.px(f.p)[:, 1] < 640); side = ((f.n[:, 1] > 0) == back) | band; arm = Wa
            for g in polys: im = np.zeros((1400, 400), 'u1'); cv2.fillPoly(im, [np.round(g * 2).astype(int) * [1, 1]], 1) if g[:, 1].max() * 2 < 1400 else cv2.fillPoly(im, [np.round(g).astype(int)], 1); k = 2 if g[:, 1].max() * 2 < 1400 else 1; x = np.clip((q[:, 0] * k).astype(int), 0, 399); y = np.clip((q[:, 1] * k).astype(int), 0, 1399); m = np.maximum(m, im[y, x] * side * (Wa < .42))
    m = HD.blur(s, m, .0012); w = HD.blur(s, (m > .5).astype('f4'), .006); return np.clip((m - .5) * 6 + .5, 0, 1), np.clip(1 - abs(w - .72) / .2, 0, 1) * (m > .5)


def dressed(st, s, f, C, h, rough, skin, wear=True):
    "muscle, veins, nipples and cloth on the finished skin (colour, height in metres, roughness)"
    from hide import noise, step
    HD.texel(s) if not hasattr(s, 'texel') else 0; men = st.men; off = 1 - s.on_head
    if True:
        import mh_muscles as MU, mh_muscle_map as MM
        def rel(): fig = MU.Figure.load(MM.MUSCLES); spot = np.einsum('tk,tkj->tj', s.share, fig.p[s.corner]); return np.stack(MU.relief(fig, spot, fibres=True))
        high = HD.kept(('m', len(s.p)), rel)[0]; hp = np.clip(HD.blur(s, high, .0045) - HD.blur(s, high, .022), -.006, .006); fine = (strokes.height(st, f.p, f.n, 7.5) - f.on(st.done)) * off; soft = f.on(st.done) * off; h = h + fine * .7; C = C * (1 + (np.array([.01, -.12, -.13], 'f4') if men else np.array([-.03, -.05, -.03], 'f4')) * off[:, None]) * (1 + 16 * np.clip(fine + .6 * soft, -.006, .003))[:, None]; h = h + hp * (.04 if men else .02) * off * np.clip(s.on_arm + (s.leg != 0), 0, 1); C = C * (1 + .6 * np.minimum(hp, 0) * off)[:, None]
    sk = np.array(skin, 'f4'); mix = lambda C, t, a: C + (np.asarray(t, 'f4') - C) * np.clip(a, 0, 1)[:, None]
    big = noise(s.p, .07, 201, 3); C = mix(C, sk * [.80, .70, .74], .16 * step(.0, .9, big) * off); C = mix(C, np.minimum(sk * 1.12, 1), .12 * step(.1, .9, -big) * off)
    ve = np.exp(-(np.abs(noise(s.p * np.array([1, 1, .45]), .020, 202, 2)) / .055) ** 2) * step(.25, .7, noise(s.p, .09, 203, 1) * .5 + .5) * off; lim = np.clip(s.on_arm * 1.0 + .35 * (s.leg != 0), 0, 1); C = mix(C, sk * [.70, .62, .78], .16 * ve * lim); h = h + .00030 * ve * lim * (1 if men else .3)
    if men:
        c = np.array([80., 367.]); q = st.px(f.p); r = np.hypot(q[:, 0] - c[0], q[:, 1] - c[1]) / st.SF; on = (f.n[:, 1] < -.2) * (s.on_arm < .3); ar = step(.0135, .0095, r + .0012 * noise(s.p, .004, 205, 2)) * on; C = mix(C, sk * [.62, .48, .50], .8 * ar); nip = np.exp(-(r / .0040) ** 4) * on; h = h + .0022 * nip + .00012 * ar * noise(s.p, .0018, 206, 2)
    if not wear: return C, h, rough, 0 * h      # the game's sheets: the whole body, no cloth painted on it
    m, hem = cloth(st, s, f); w = noise(s.p, .0016, 207, 1); crease = noise(s.p * np.array([1, 1, 2.2]), .035, 208, 3); C = mix(C, np.array([.175, .175, .19]) * (1 + .10 * w + .14 * crease + .10 * hem)[:, None], m); h = h * (1 - m) + m * (.0014 + .00005 * w + .0010 * crease + .0005 * hem); rough = np.clip(rough + .06 * off + .05 * noise(s.p, .02, 209, 3) * off, 0, 1) * (1 - m) + .82 * m; return C, h, rough, m
