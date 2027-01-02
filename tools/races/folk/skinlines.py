"""A lived-in face by rule, laid over the shared human skin sheet of one person (tools/makehuman/skin_preview.py writes it): the lines a face gets where it folds
(brow, frown, crow's feet, under the eyes, from nose to mouth), sun freckles, broken veins on cheeks and nose, old scars. Every line wavers, breaks and differs
from the other side's. A person's numbers: people.LOOKS `life`. Places are on MakeHuman's layout: u down the face, across = |v - .5166|, the two sides apart."""
import cv2
import numpy as np
import skin_preview as SP
SCARS = {"brow": [(.806, .037), (.822, .034), (.835, .0345), None, (.846, .036), (.862, .038)], "cheek": [(.852, .030), (.866, .040), (.880, .052)], "chin": [(.915, .004), (.934, .011)], "nose": [(.853, -.006), (.858, .008)]}


def lines(a):
    "name: (points, width, depth) for how lined a face is, 0 to 1"
    M, c = a["mouth"], a["corner"]
    L = [([(.7885 + .0088 * i - .0016 * (i % 2), 0.), (.7860 + .0088 * i, .018), (.7885 + .0086 * i, .034), (.7935 + .0080 * i, .044)], .0010, d) for i, d in enumerate((.35, .55, .60, .42))]
    L += [([(.8140, .0058), (.8220, .0066), (.8310, .0088)], .0010, .75), ([(.8195, .0015), (.8290, .0022)], .0008, .30)]
    L += [([(.8365, .0455), (.8315, .0515), (.8265, .0590)], .0007, .55), ([(.8385, .0460), (.8375, .0530), (.8355, .0615)], .0007, .65), ([(.8405, .0455), (.8435, .0520), (.8450, .0600)], .0007, .55), ([(.8425, .0440), (.8480, .0495), (.8530, .0560)], .0007, .35)]
    L += [([(.8425, .0230), (.8465, .0275), (.8480, .0345), (.8450, .0420)], .0009, .60), ([(.8440, .0250), (.8500, .0290), (.8520, .0360), (.8490, .0450)], .0011, .35)]
    L += [([(.8720, .0165), (.8790, .0215), ((.8790 + M) / 2 + .002, .0265), (M + .001, c + .0055)], .0017, .95), ([(M + .004, c + .0012), (M + .014, c + .0025), (M + .022, c + .0015)], .0011, .50)]
    return L


def draw(home, sex, life, seed):
    "life: lined 0..1, freckles 0..1, veins 0..1, rough 0..1, scars [(name, side)]"
    rng = np.random.default_rng(seed + 77); (u0, v0, uw, vh), W, H = SP.PARTS["skin"]; f = lambda k: f"{home}/skin_{sex}_{k}.png"; col, nor, rou = cv2.imread(f("colour"), -1).astype("f4") / 65535, cv2.imread(f("normal"), -1).astype("f4") / 65535 * 2 - 1, cv2.imread(f("rough"), 0).astype("f4") / 255; H, W = rou.shape
    U, V = np.meshgrid(u0 + (np.arange(W) + .5) / W * uw, v0 + (np.arange(H) + .5) / H * vh); U, V = U.astype("f4"), V.astype("f4"); fy = np.abs(V - .5166); ease = lambda x: np.clip(x, 0, 1) ** 2 * (3 - 2 * np.clip(x, 0, 1)); face = ease((U - .755) / .02) * ease((.100 - fy) / .035) * ease((.960 - U) / .02)        # fades out before the ears and the throat: an edge here shows as a seam
    lip = SP.rgba(SP.RULES + "makeup.png")[..., 3] > .5; r, c = np.nonzero(lip); h_, w_ = lip.shape; lu, lv = .78 + (c + .5) / w_ * .15, .5166 + (r + .5) / h_ * .15; ok = lu > .86; lu, lv = lu[ok], lv[ok] - .5166; k = np.argmax(lv); at = dict(mouth=float(lu[lv > lv.max() - .0012].mean()), corner=float(lv.max()))
    px = lambda p, s: (int((p[0] - u0) / uw * W * 16), int((.5166 + s * p[1] - v0) / vh * H * 16)); pit = np.zeros((H, W), "f4"); up = np.zeros((H, W), "f4"); pale = np.zeros((H, W), "f4")
    low = cv2.resize(rng.normal(0, 1, (H // 90, W // 90)).astype("f4"), (W, H), interpolation=cv2.INTER_CUBIC)
    def stroke(pts, width, much, side, to, waver=.0006):
        P = np.array(pts, float); t = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]; t /= t[-1]; n = 60; x = np.linspace(0, 1, n); from scipy.interpolate import PchipInterpolator as C
        q = np.stack([C(t, P[:, j])(x) for j in (0, 1)], 1) + np.stack([np.convolve(rng.normal(0, 1, n + 12), np.ones(13) / 13, "valid") * waver * 2.5 for _ in (0, 1)], 1); a = np.sin(np.pi * np.clip(x * .94 + .03, 0, 1)) ** .6 * np.clip(1 + np.convolve(rng.normal(0, 1, n + 8), np.ones(9) / 9, "valid") * .7, .25, 1.5); im = np.zeros((H, W), "f4"); w = max(1, int(width / uw * W * .55))
        for i in range(n - 1): cv2.line(im, px(q[i], side), px(q[i + 1], side), float(a[i]), w, cv2.LINE_AA, 4)
        s = width / uw * W * .55; im = cv2.GaussianBlur(im, (0, 0), s); m = im.max(); to += im / max(m, 1e-6) * much
    for side in (1, -1):
        for pts, width, deep in lines(at): stroke([(u + rng.normal(0, .0006), v) for u, v in pts], width, deep * life.get("lined", .5) * rng.uniform(.7, 1.15), side, pit)
    for name, side in life.get("scars", ()):
        run = []
        for p in SCARS[name] + [None]:
            if p: run.append(p); continue
            stroke(run, .0011, 1., side, pale, .0003); stroke(run, .0012, .30, side, up, .0003); stroke(run, .0004, .35, side, pit, .0003); run = []
    # leathery: small cushions between the finest lines, more where the sun and the wind get at it
    n1 = [cv2.GaussianBlur(rng.normal(0, 1, (H, W)).astype("f4"), (0, 0), s) for s in (2.2, 5.5)]; n1 = [a / a.std() for a in n1]; cush = (n1[0] * .5 + n1[1] * .5) * life.get("rough", .5) * .050 * np.clip(1 + .4 * low, .3, 2)
    h = (up * 1.3 - pit * 1.9 + cush) * face; k = 5.5; gx, gy = cv2.Sobel(h, cv2.CV_32F, 1, 0, ksize=3) / 8 * k, cv2.Sobel(h, cv2.CV_32F, 0, 1, ksize=3) / 8 * k        # the sheet's own normals say which way is up: height falling along u leans to +u
    nor[..., 2] = np.clip(nor[..., 2] - gx, -.85, .85); nor[..., 1] = np.clip(nor[..., 1] - gy, -.85, .85); nor[..., 0] = np.sqrt(np.clip(1 - nor[..., 1] ** 2 - nor[..., 2] ** 2, .05, 1))
    mk = lambda a, t: col[..., :3].__imul__(1 + np.clip(a, 0, 1)[..., None] * (np.array(t[::-1], "f4") - 1)); lum = float(col[..., :3][face > .5].mean()); soft = .55 + .45 * lum
    mk(np.clip(pit, 0, 1) * .6 * face, (.80 * soft + .2, .69 * soft + .2, .64 * soft + .2)); mk(pale * .9 * face, (1.16, 1.10, 1.10))
    T = SP.rgba(SP.RULES + "tile.png"); rep = lambda ch, k, o: SP.crop(T[..., ch], U=(U * k + o) % 1, V=(V * k + o * 1.7) % 1, wrap=True, interp=cv2.INTER_LINEAR); sun = np.exp(-((fy - .018) / .034) ** 2) * np.exp(-((U - .846) / .034) ** 2) + .35 * (U < .82) * (fy < .05)
    fr = np.clip((rep(0, 4.5, rng.random()) - (.80 - .34 * life.get("freckles", 0))) * 4, 0, 1) * sun * (life.get("freckles", 0) > 0); mk(fr * .75 * face, (.80, .62, .48))
    vn = np.exp(-((fy - .040) / .016) ** 2 - ((U - .868) / .018) ** 2) + 1.1 * np.exp(-(fy / .012) ** 2 - ((U - .876) / .013) ** 2); ridged = np.abs(cv2.GaussianBlur(rng.normal(0, 1, (H, W)).astype("f4"), (0, 0), 7)); ridged = np.exp(-(ridged / ridged.std()) ** 2 * 9); mk((.45 + .55 * ridged) * vn * life.get("veins", 0) * face, (1., .70, .66)); mk(np.clip(low * .5, 0, 1) * .5 * life.get("rough", .5) * face, (.95, .86, .82))
    cv2.imwrite(f("colour"), (np.clip(col, 0, 1) * 65535).astype("u2")); cv2.imwrite(f("normal"), ((np.clip(nor, -1, 1) * .5 + .5) * 65535).astype("u2")); cv2.imwrite(f("rough"), (np.clip(rou + np.clip(pit, 0, 1) * .10 * face + .05 * life.get("rough", .5) * face, 0, 1) * 255).astype("u1"))
