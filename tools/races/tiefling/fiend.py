"""The eight fiendish heads (ids 8 to 15): what their picture says (enlarged crops ref<n>.png), and the fiendish parts.
Every part is a rule that finds its own place on any head, so parts mix freely, and `much` (0 to 1, "how fiendish")
makes them smaller, paler and fewer together. person.py calls this."""
import numpy as np
from fit import *
from scipy.interpolate import CubicSpline
import figure as FG
from hide import step, noise, cells, blur
lin = lambda c: np.where(np.asarray(c) <= .04045, np.asarray(c) / 12.92, ((np.asarray(c, float) + .055) / 1.055) ** 2.4)
unit = lambda v: v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)

def h_(front, sd, width, rings, tone, **k): return dict(line=[(a, b, c, d) for (a, b), (c, d) in zip(front, sd)], width=width, rings=rings, tone=tone, **k)
RUST, BONE, INK, NAVY, RAM = (.40, .29, .30), (.42, .39, .36), (.20, .19, .22), (.20, .23, .31), (.42, .34, .33)
HORNS = {
    8: [h_([(640, 360), (685, 290), (712, 215), (700, 130), (660, 70), (602, 30)], [(1165, 345), (1200, 260), (1250, 180), (1330, 140), (1420, 95), (1455, 22)], [118, 108, 90, 62, 38, 3], 26, RUST),
        h_([(700, 480), (748, 440), (798, 385), (823, 330), (830, 295)], [(1205, 425), (1275, 375), (1350, 330), (1440, 308), (1520, 318)], [78, 64, 47, 27, 3], 15, RUST)],
    9: [h_([(395, 335), (330, 262), (250, 245), (165, 290), (110, 400), (100, 530), (150, 625), (205, 590), (215, 520)], [(1215, 300), (1235, 228), (1265, 210), (1300, 255), (1320, 365), (1310, 495), (1270, 590), (1225, 555), (1200, 485)], [160, 178, 185, 160, 135, 115, 85, 50, 6], 40, BONE, side=-1),
        h_([(680, 380), (735, 335), (775, 303), (812, 272)], [(1330, 375), (1360, 335), (1380, 295), (1400, 250)], [128, 126, 122, 116], 9, BONE, side=1, stump=1)],
    10: [h_([(595, 320), (610, 260), (645, 185), (672, 120), (660, 75), (640, 45)], [(1130, 285), (1165, 215), (1225, 165), (1310, 145), (1390, 115), (1435, 65)], [74, 74, 62, 44, 24, 3], 17, (.28, .22, .28))],
    11: [h_([(550, 325), (585, 255), (605, 185), (595, 120), (568, 73)], [(1065, 290), (1095, 220), (1160, 165), (1240, 120), (1303, 52)], [92, 90, 70, 44, 3], 15, INK)],
    12: [h_([(580, 375), (620, 290), (655, 200), (655, 110), (630, 55), (598, 18)], [(1060, 320), (1090, 250), (1140, 180), (1230, 135), (1330, 90), (1410, 15)], [108, 105, 86, 62, 38, 3], 34, NAVY),
         h_([(645, 470), (690, 425), (735, 385), (755, 345), (750, 320)], [(1110, 410), (1180, 370), (1260, 330), (1340, 290), (1382, 250)], [70, 58, 42, 23, 3], 20, NAVY)],
    13: [h_([(545, 310), (610, 245), (690, 235), (760, 300), (784, 420), (765, 520), (715, 568), (665, 520), (668, 435)], [(1075, 290), (1170, 245), (1290, 235), (1420, 290), (1490, 405), (1450, 505), (1370, 550), (1270, 510), (1250, 395)], [122, 138, 148, 145, 130, 105, 80, 50, 4], 58, RAM)],
    14: [h_([(545, 380), (590, 300), (607, 235), (597, 175), (573, 122)], [(1020, 345), (1060, 280), (1100, 220), (1135, 170), (1153, 133)], [66, 62, 48, 28, 3], 20, RUST)],
    15: [h_([(580, 350), (625, 270), (675, 200), (665, 130), (635, 90), (640, 50), (663, 18)], [(1120, 320), (1170, 250), (1240, 190), (1340, 165), (1420, 140), (1445, 85), (1395, 22)], [122, 118, 98, 74, 56, 38, 4], 9, (.30, .23, .28), twist=7.)]}
EARS = {8: [(776, 520), (695, 702), (693, 560)], 9: [(228, 485), (300, 690), (300, 560)], 10: [(767, 487), (650, 685), (655, 580)], 11: [(722, 485), (625, 680), (625, 560)], 12: [(718, 528), (632, 710), (640, 580)], 13: [(700, 535), (620, 700), (640, 590)], 14: [(715, 515), (655, 680), (655, 590)], 15: [(733, 530), (615, 718), (625, 600)]}
BROW = {8: ([(525, 560), (560, 545), (600, 533), (640, 530), (664, 547)], [(530, 570), (575, 565), (620, 552), (662, 552)]), 9: ([(562, 535), (610, 520), (650, 505), (690, 502), (718, 520)], [(565, 555), (615, 550), (665, 530), (717, 528)]),
        10: ([(495, 530), (530, 522), (575, 508), (605, 503), (628, 515)], [(497, 545), (540, 540), (590, 525), (626, 522)]), 11: ([(445, 520), (480, 512), (530, 500), (560, 497), (590, 512)], [(447, 536), (490, 532), (540, 520), (588, 520)]),
        12: ([(465, 545), (505, 530), (550, 515), (575, 513), (605, 535)], [(468, 560), (515, 550), (560, 535), (605, 540)]), 13: ([(462, 540), (500, 528), (545, 517), (570, 520), (602, 540)], [(463, 553), (505, 547), (555, 532), (602, 545)]),
        14: ([(460, 562), (500, 545), (540, 532), (565, 527), (597, 540)], [(462, 576), (510, 566), (555, 547), (597, 545)]), 15: ([(462, 545), (500, 533), (545, 520), (580, 518), (605, 530)], [(465, 560), (510, 552), (560, 535), (605, 538)])}
HAIRLINE = {8: 385, 9: 250, 10: 335, 11: 345, 12: 335, 13: 345, 14: 372, 15: 355}
YELLOW, SILVER, RED = (.72, .43, .05), (.52, .54, .55), (.62, .05, .035)
_k = dict(freck=0., age=.4)
LOOK = {
    8: dict(_k, skin=(.62, .27, .26), lip=(.47, .19, .19), iris=YELLOW, beard=.35, age=.55, brow=(.004, .0036, .004), hair=(.02, .018, .02), fiend=dict(slit=1, bumps=('horn', 'brow'))),
    9: dict(_k, skin=(.30, .30, .36), lip=(.27, .25, .33), iris=YELLOW, beard=1., age=.6, brow=(.004, .0036, .004), hair=(.10, .10, .12), fiend=dict(slit=1, bumps=('jaw',))),
    10: dict(_k, skin=(.41, .29, .40), lip=(.27, .16, .25), iris=SILVER, beard=0., age=.45, brow=(.006, .005, .006), hair=(.45, .42, .43), fiend=dict(slit=1, fangs=1, scales=('temple',))),
    11: dict(_k, skin=(.70, .60, .56), lip=(.53, .34, .33), iris=RED, beard=.12, age=.4, brow=(.010, .007, .006), hair=(.07, .055, .05), fiend=dict(slit=1, cracks=1)),
    12: dict(_k, skin=(.26, .33, .56), lip=(.13, .14, .23), iris=(.75, .36, .04), beard=0., age=.25, brow=(.005, .005, .008), hair=(.45, .44, .47), fiend=dict(slit=1, bumps=('cheek',))),
    13: dict(_k, skin=(.62, .26, .27), lip=(.36, .12, .13), iris=YELLOW, beard=0., age=.25, brow=(.006, .004, .004), hair=(.025, .02, .022), fiend=dict(slit=1, scales=('temple', 'neck', 'root'))),
    14: dict(_k, skin=(.77, .64, .61), lip=(.40, .10, .13), iris=RED, beard=0., age=.2, freck=.25, brow=(.006, .005, .006), hair=(.02, .018, .022), fiend=dict(slit=1, fangs=1)),
    15: dict(_k, skin=(.45, .30, .41), lip=(.27, .17, .24), iris=SILVER, beard=0., age=.3, brow=(.05, .03, .045), hair=(.45, .43, .42), fiend=dict(slit=1, bumps=('ridge',)))}


def spur(p, n, way, h, r, seed, skin, tip=(.80, .74, .66), lean=.6, foot=.9, axis=None):
    "a little spike of bone: a wide foot under the skin, bent towards `way`"
    U, V = 22, 24; rng = np.random.default_rng(seed); u = np.linspace(0, 1, U); n = unit(n); way = unit(way - n * (way @ n)); b = np.cross(n, way)
    if axis is not None: n = unit(axis); way = unit(way - n * (way @ n)) if abs(unit(way) @ n) < .98 else unit(np.cross(n, [0, 1, 0])); b = np.cross(n, way)
    c = p + n * (h * u - .0010)[:, None] + way * (h * lean * u ** 1.8)[:, None]; rad = r * ((1 - u) ** .85 * (1 - .35 * np.sin(np.pi * u) ** 1.5) + foot * np.clip(1 - u / .28, 0, 1) ** 2); a = np.linspace(0, 6.2832, V, endpoint=False)
    w = 1 + .10 * np.sin(3 * a + rng.uniform(0, 6))[None] * (1 - u)[:, None] + .05 * rng.normal(0, 1, (U, V)) * (1 - u)[:, None]; P = c[:, None] + ((np.cos(a) * w)[..., None] * way + (np.sin(a) * w)[..., None] * b) * rad[:, None, None]
    t = step(.18, .75, u + .06 * np.sin(5 * a + rng.uniform(0, 6))[:, None].T.repeat(U, 0)[:, 0] if 0 else u)[:, None, None]; C = lin(np.array(skin) * .80) * (1 - t) + lin(tip) * t; C = np.broadcast_to(C, P.shape) * (1 + .12 * rng.normal(0, 1, (U, V, 1)) - .25 * np.exp(-((u - .30) / .10) ** 2)[:, None, None])
    F = [(i * V + j, i * V + (j + 1) % V, (i + 1) * V + (j + 1) % V, (i + 1) * V + j) for i in range(U - 1) for j in range(V)]; return P.reshape(-1, 3), F, np.clip(C, .002, 1).reshape(-1, 3)


def spurs(P, n, lm, horns, much, skin, kinds):
    "bony bumps, each kind found from the head's own marks: round the horn roots, on the brow, the cheekbone, the jaw, or a torn ridge over the brow"
    q = P[:S]; nv = L.H.smooth(Q.normals(q), 2); tr = cKDTree(q[:, [0, 2]][nv[:, 1] < .25]); fr = np.nonzero(nv[:, 1] < .25)[0]; t3 = cKDTree(q); rng = np.random.default_rng(90 + n); out = []
    face = lambda x, z: fr[(lambda i: i[np.argmin(q[fr[i], 1])])(tr.query([x, z], k=6)[1])]
    def add(p, way, h, r, lean=.6, up=0.):
        d, i = t3.query(p, k=4); w = 1 / (d + 1e-4); w /= w.sum(); nn = unit((nv[i] * w[:, None]).sum(0)); a = (q[i] * w[:, None]).sum(0); p = p - nn * ((p - a) @ nn); k = .45 + .55 * much; out.append(spur(p, nn, np.asarray(way, float), h * k, r * (.7 + .3 * much), len(out) + n * 50, skin, lean=lean, **(dict(foot=.35, axis=nn * (1 - up) + unit(np.asarray(way, float)) * up) if up else {})))
    m = lambda j: lm[j]
    for sg, br, chk, jw in ((1, [285, 295, 282, 283, 276], (346, 323), (365, 378)), (-1, [55, 65, 52, 53, 46], (117, 93), (136, 149))):
        if 'horn' in kinds:
            for hn in horns:
                o, ax, r = hn.o * [sg, 1, 1], hn.ax * [sg, 1, 1], hn.rr; e = unit(np.cross(ax, [0, 1, 0])); g = np.cross(ax, e)
                for _ in range(11):
                    a = rng.uniform(0, 6.28); p = o + (np.cos(a) * e + np.sin(a) * g) * r * rng.uniform(1.25, 1.95)
                    if t3.query(p)[0] < .012 and p[1] < o[1] + .01: add(p, p - o, rng.uniform(.0014, .0032), rng.uniform(.0016, .0030), .2)
        c = CubicSpline(np.linspace(0, 1, 5), np.array([m(j) for j in br]))
        if 'brow' in kinds:
            for t in np.linspace(.05, 1.12, 9): add(c(t) + [sg * rng.normal(0, .0015), 0, .0105 + rng.uniform(0, .010) * (t > .4)], [sg * .5, 0, 1.], rng.uniform(.0014, .0034), rng.uniform(.0015, .0028), .3)
        if 'ridge' in kinds:
            for t in np.linspace(.12, 1.10, 9): add(c(t) + [0, 0, .0075 + .007 * t + rng.normal(0, .0012)], [sg * 1., .5, .55], (.004 + .008 * t ** 1.5) * rng.uniform(.7, 1.25), .0032 + .0022 * t, 1.1)
        if 'cheek' in kinds:
            a, b = m(chk[0]), m(chk[1])
            for t, hh in zip((.35, .62, .90, 1.18), (.0050, .0068, .0090, .0110)): x = a + (b - a) * t; add(np.array([x[0], x[1], x[2] - .006 + .024 * (t - .35)]), [sg * .6, .8, .6], hh, .0028 + .0010 * t, .8)
        if 'jaw' in kinds:
            for j, hh in zip(jw, (.013, .017)): add(m(j) + [0, 0, .004], [sg * .25, -.2, 1.], hh, .0046, .0, .62)
    if not out: return None
    N = np.cumsum([0] + [len(o[0]) for o in out]); return dict(mat='horn', p=np.concatenate([o[0] for o in out]), faces=[tuple(int(v) + int(k) for v in f) for o, k in zip(out, N) for f in o[1]], col=np.concatenate([o[2] for o in out]), rough=.42, coat=.15, grain=1500)


def fangs(lm, much, men):
    "two short eye teeth, out from under the upper lip and over the lower"
    ps, cs, fs = [], [], []; hw = abs(lm[291, 0] - lm[61, 0]) / 2; mid = (lm[291] + lm[61]) / 2; ln = (.0062 if men else .0058) * (.4 + .6 * much)
    for sg, j in ((1, 311), (-1, 81)):
        U, V = 16, 20; u = np.linspace(0, 1, U); a = np.linspace(0, 6.2832, V, endpoint=False); x = mid[0] + sg * hw * .50; y = np.interp(x, np.sort(lm[[78, 81, 13, 311, 308], 0]), lm[[78, 81, 13, 311, 308]][np.argsort(lm[[78, 81, 13, 311, 308], 0])][:, 1]); z = lm[j, 2]
        c = np.c_[x - sg * .0004 * u, y + .0008 - .0034 * np.sin(u * 1.5), z + .0016 - (ln + .0016) * u]; r = .00125 * np.clip(1 - u ** 2.2, .02, 1); ps.append((c[:, None] + np.stack([np.cos(a), np.sin(a), 0 * a], -1)[None] * r[:, None, None]).reshape(-1, 3)); cs.append(np.repeat(lin((.86, .82, .74)) * (1 - .25 * np.clip(1 - u / .3, 0, 1))[:, None], V, 0)); k = len(ps) - 1; fs += [tuple(v + k * U * V for v in (i * V + j2, i * V + (j2 + 1) % V, (i + 1) * V + (j2 + 1) % V, (i + 1) * V + j2)) for i in range(U - 1) for j2 in range(V)]
    return dict(mat='tooth', p=np.concatenate(ps), faces=fs, col=np.concatenate(cs), rough=.18, coat=.6, grain=0)


def hide_(s, f, P, n, lm, horns, C, h, sk, k, much):
    "scales at the temple, round the horn roots and down the neck; skin that cracks along the neck"
    c = lambda *v: np.array(v, 'f4'); p = f.p; ax = abs(p[:, 0]); mix = lambda C, t, a: C + (np.asarray(t, 'f4') - C) * np.clip(a, 0, 1)[:, None]; eye = lm[[33, 263], 2].mean(); ch = P[IDS['chin'], 2]; er = P[IDS['e_root']]
    if k.get('scales'):
        w = np.zeros(len(p)); wob = .16 * noise(s.p, .016, 81, 3)
        out_ = np.abs(lm[[46, 276], 0]).mean()
        if 'temple' in k['scales']: hr = horns[0].o; a, b = np.array([hr[1] + .006, hr[2]]), np.array([np.mean(lm[[127, 356], 1]) - .012, eye - .012]); t = np.clip(((p[:, 1:] - a) @ (b - a)) / ((b - a) @ (b - a)), 0, 1); d = np.linalg.norm(p[:, 1:] - a - t[:, None] * (b - a), axis=1); w = np.maximum(w, step(1.05, .55, d / (.023 - .006 * t) + wob) * (ax > out_ * .92) * step(out_ * .92, out_ * 1.02, ax))
        if 'neck' in k['scales']: d = np.hypot((p[:, 1] - er[1] - .010) / .030, (p[:, 2] - (ch - .030)) / .062); w = np.maximum(w, step(1.05, .6, d + wob) * (p[:, 2] < ch + .030) * (s.ears < .3))
        if 'root' in k['scales']:
            for hn in horns: d = np.linalg.norm(p * np.where(p[:, :1] < 0, [-1, 1, 1], [1, 1, 1]) - hn.o, axis=1) / hn.rr; w = np.maximum(w, step(2.5, 1.7, d + 2 * wob) * (p[:, 2] < hn.o[2] + .006) * (p[:, 1] < hn.o[1] + .02))
        e, own = cells(s, .0066, 91); e = np.asarray(e); w = w * much; rag = np.sin(own * 77.7) * .5 + .5; on = w > .12 + .5 * rag * (w < .75); edge = step(.05, .30, e); hgt = edge * (.6 + .4 * np.clip(e, 0, 1)); w2 = np.where(on, np.clip(w * 1.6, 0, 1), 0)
        h = h + w2 * (.00062 * hgt - .00036); C = mix(C, sk * c(.40, .30, .34), .85 * w2 * (1 - step(.02, .22, e))); C = mix(C, np.minimum(sk * c(1.10, 1.06, 1.12) + .03, 1), .45 * w2 * step(.25, .6, e) * (.4 + .6 * rag)); C = mix(C, sk * c(.72, .62, .70), .5 * w2 * (rag < .4))
    if k.get('cracks'):
        d = np.hypot(np.clip(ax - .030, None, 0) / .020, (p[:, 2] - (ch - .045)) / .065); w = step(1.1, .5, d + .25 * noise(s.p, .018, 83, 3)) * (p[:, 2] < ch + .012) * (p[:, 1] < er[1] + .045) * much; w = np.maximum(w, .45 * much * step(.9, .4, np.linalg.norm((p * [0, 1, 1] - [0, er[1] - .02, ch + .035]) / [1, .022, .022], axis=1)) * (ax > .04))
        e, o1 = cells(s, .0125, 92); e2, o2 = cells(s, .0055, 93); jag = .10 * noise(s.p, .0022, 94, 2); has = step(.35, .6, .5 + .5 * noise(s.p, .013, 95, 2)); l1 = step(.13, .02, np.asarray(e) + jag); l2 = step(.09, .01, np.asarray(e2) + jag) * has * .7; ln = np.maximum(l1 * (.35 + .65 * step(.3, .6, .5 + .5 * noise(s.p, .02, 96, 2))), l2) * w
        lip_ = step(.34, .12, np.asarray(e) + jag) * w; h = h + .00016 * lip_ - .00060 * ln; C = mix(C, np.minimum(sk * 1.10 + .03, 1), .35 * lip_); C = mix(C, sk * c(.42, .27, .26), .85 * ln)
    return C, h
