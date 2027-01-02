"""Skin layers for any humanoid race on the shared body: fold lines of age, weathered skin, freckles, ruddy cheeks and old scars, each with a slider from 0 to 1,
laid OVER the base skin (which is only read). Every race uses MakeHuman's layout, so one set fits all.
    python3 tools/makehuman/skin_layers.py build        # writes assets/skin_layers/*.png and layers.json (needs the shared rules in skin_preview.RULES)
    apply(colour, normal, rough, area, layers)          # the one way to lay them on: pictures call it, a game's material follows layers.json `how`
layers = dict(age=, weathered=, freckles=, ruddy=, pattern=0..7, scars={"cheek_l": 1.0}). Nothing set, nothing changed, to the last bit.
Sheets cover AREA of the layout (u down the face, v across it, the face's middle at .5166), 8 bit, 128 = flat where a height goes both ways."""
import json, os, sys
import cv2
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); OUT = os.path.join(HERE, "..", "..", "assets", "skin_layers"); AREA = (.755, .4166, .205, .200); PX, TILE = 1024, 1024; MID = .5166
SEEDS = (62, 610, 647, 330, 531, 684, 33, 57); SLIDERS = ("age", "weathered", "freckles", "ruddy"); PLACES = ("brow", "cheek", "chin", "nose"); SCAR_NAMES = [f"{p}_{s}" for p in PLACES for s in "lr"]
SCARS = {"brow": [(.806, .037), (.822, .034), (.835, .0345), None, (.846, .036), (.862, .038)], "cheek": [(.852, .030), (.866, .040), (.880, .052)], "chin": [(.915, .004), (.934, .011)], "nose": [(.853, -.006), (.858, .008)]}
NUM = dict(reach=1.50, fold=1.9, scar=1.3, cushion=.050, cushion_reach=4., blotch_reach=4., slope=5.5, fold_tint=[.80, .69, .64], fold_tint_much=.60, scar_tint=[1.16, 1.10, 1.10], scar_tint_much=.90, freckle_tint=[.80, .62, .48], freckle_tint_much=.75, freckle_from=.80, freckle_gain=.34, freckle_edge=4.,
           ruddy_tint=[1., .70, .66], weather_tint=[.95, .86, .82], weather_tint_much=.5, fold_rough=.10, weather_rough=.05, tile=[.3, .3], pores=.70, shine=-.25)
ease = lambda x: np.clip(x, 0, 1) ** 2 * (3 - 2 * np.clip(x, 0, 1))


def folds(a):
    "(points as (u, distance from the middle)), width, depth of every fold, on one side"
    M, c = a["mouth"], a["corner"]
    L = [([(.7885 + .0088 * i - .0016 * (i % 2), 0.), (.7860 + .0088 * i, .018), (.7885 + .0086 * i, .034), (.7935 + .0080 * i, .044)], .0010, d) for i, d in enumerate((.35, .55, .60, .42))]
    L += [([(.8140, .0058), (.8220, .0066), (.8310, .0088)], .0010, .75), ([(.8195, .0015), (.8290, .0022)], .0008, .30)]
    L += [([(.8365, .0455), (.8315, .0515), (.8265, .0590)], .0007, .55), ([(.8385, .0460), (.8375, .0530), (.8355, .0615)], .0007, .65), ([(.8405, .0455), (.8435, .0520), (.8450, .0600)], .0007, .55), ([(.8425, .0440), (.8480, .0495), (.8530, .0560)], .0007, .35)]
    L += [([(.8425, .0230), (.8465, .0275), (.8480, .0345), (.8450, .0420)], .0009, .60), ([(.8440, .0250), (.8500, .0290), (.8520, .0360), (.8490, .0450)], .0011, .35)]
    L += [([(.8720, .0165), (.8790, .0215), ((.8790 + M) / 2 + .002, .0265), (M + .001, c + .0055)], .0017, .95), ([(M + .004, c + .0012), (M + .014, c + .0025), (M + .022, c + .0015)], .0011, .50)]
    return L


def stroke(rng, pts, width, much, side, to, waver=.0006):
    from scipy.interpolate import PchipInterpolator as C
    u0, v0, uw, vh = AREA; S = to.shape[0]; P = np.array(pts, float); t = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]; t /= t[-1]; n = 60; x = np.linspace(0, 1, n); q = np.stack([C(t, P[:, j])(x) for j in (0, 1)], 1) + np.stack([np.convolve(rng.normal(0, 1, n + 12), np.ones(13) / 13, "valid") * waver * 2.5 for _ in (0, 1)], 1)
    a = np.sin(np.pi * np.clip(x * .94 + .03, 0, 1)) ** .6 * np.clip(1 + np.convolve(rng.normal(0, 1, n + 8), np.ones(9) / 9, "valid") * .7, .25, 1.5); im = np.zeros_like(to); w = max(1, int(width / uw * S * .55)); px = lambda p: (int((p[0] - u0) / uw * S * 16), int((MID + side * p[1] - v0) / vh * S * 16))
    for i in range(n - 1): cv2.line(im, px(q[i]), px(q[i + 1]), float(a[i]), w, cv2.LINE_AA, 4)
    im = cv2.GaussianBlur(im, (0, 0), width / uw * S * .55); to += im / max(im.max(), 1e-6) * much


def build(out=OUT):
    import skin_preview as SP
    from scipy.ndimage import gaussian_filter as G
    os.makedirs(out, exist_ok=True); u0, v0, uw, vh = AREA; U, V = np.meshgrid(u0 + (np.arange(PX) + .5) / PX * uw, v0 + (np.arange(PX) + .5) / PX * vh); U, V = U.astype("f4"), V.astype("f4"); fy = np.abs(V - MID); big = 3 * PX
    save = lambda name, ch: cv2.imwrite(os.path.join(out, name + ".png"), np.round(np.clip(np.dstack([ch[i] for i in ([2, 1, 0, 3][:len(ch)])]), 0, 1) * 255).astype("u1"), [cv2.IMWRITE_PNG_COMPRESSION, 9]); small = lambda a: cv2.resize(a, (PX, PX), interpolation=cv2.INTER_AREA)
    lip = SP.rgba(SP.RULES + "makeup.png")[..., 3] > .5; r, c = np.nonzero(lip); h_, w_ = lip.shape; lu, lv = .78 + (c + .5) / w_ * .15, MID + (r + .5) / h_ * .15; ok = lu > .86; lu, lv = lu[ok], lv[ok] - MID; at = dict(mouth=float(lu[lv > lv.max() - .0012].mean()), corner=float(lv.max())); pat = []
    for seed in SEEDS:        # eight ways a face folds: every line wavers, breaks and differs from the other side's
        rng = np.random.default_rng(seed + 77); pit = np.zeros((big, big), "f4")
        for side in (1, -1):
            for pts, width, deep in folds(at): stroke(rng, [(u + rng.normal(0, .0006), v) for u, v in pts], width, deep * rng.uniform(.7, 1.15), side, pit)
        pat.append(small(pit) / NUM["reach"])
    save("folds_a", pat[:4]); save("folds_b", pat[4:]); hs, ps = [], []
    for k, p in enumerate(PLACES):
        rng = np.random.default_rng(900 + k); pale, up, pit = (np.zeros((big, big), "f4") for _ in range(3)); run = []
        for q in SCARS[p] + [None]:
            if q: run.append(q); continue
            stroke(rng, run, .0011, 1., 1, pale, .0003); stroke(rng, run, .0012, .30, 1, up, .0003); stroke(rng, run, .0004, .35, 1, pit, .0003); run = []
        hs.append(small(up * NUM["scar"] - pit * NUM["fold"]) * .5 + .5019608); ps.append(small(pale))
    save("scar_height", hs); save("scar_pale", ps)
    T = SP.rgba(SP.RULES + "tile.png")[..., 0]; save("freckles", [SP.crop(T, U=(U * 4.5 + o) % 1, V=(V * 4.5 + o * 1.7) % 1, wrap=True, interp=cv2.INTER_LINEAR) for o in (.13, .38, .61, .87)])
    sun = np.exp(-((fy - .018) / .034) ** 2) * np.exp(-((U - .846) / .034) ** 2) + .35 * (1 - ease((U - .814) / .012)) * ease((.056 - fy) / .012); flush = np.exp(-((fy - .040) / .016) ** 2 - ((U - .868) / .018) ** 2) + .7 * np.exp(-(fy / .012) ** 2 - ((U - .876) / .013) ** 2); face = ease((U - .755) / .02) * ease((.100 - fy) / .035) * ease((.960 - U) / .02)
    save("where", [sun, flush, face]); rng = np.random.default_rng(5); px = TILE / .3 * .52 / 5120        # one pixel of the full sheet in tile pixels
    n = lambda s: (lambda a: a / a.std())(G(rng.normal(0, 1, (TILE, TILE)), s * px, mode="wrap")); low = n(38.); cush = (n(2.2) * .5 + n(5.5) * .5) * np.clip(1 + .4 * low, .3, 2); save("grain", [cush / (2 * NUM["cushion_reach"]) + .5019608, low / (2 * NUM["blotch_reach"]) + .5019608, np.exp(-n(7.) ** 2 * 9)])
    how = ["Sheets cover `area` (u0, v0, width, height) of MakeHuman's layout, pictures stored with u across and v down; grain repeats every numbers.tile of the layout. F = where.b. All sliders 0 to 1; tints multiply the colour as colour * mix(1, tint, amount), in sRGB values.",
           "height = (-fold * reach * age * folds[pattern] + sum over scars of slider * 2 * (scar_height - 128/255) + cushion * weathered * 2 * cushion_reach * (grain.r - 128/255)) * F; folds and scar sheets hold one pattern or place per channel; v above the middle is the right side; a left-side scar reads the sheet mirrored about v = " + str(MID),
           "normal: height's slope per pixel of the full sheet (1/9846 of the layout) * slope, taken off the base normal; roughness + fold_rough * age * reach * folds * F + weather_rough * weathered * F",
           "s = .55 + .45 * (mean face colour): fold tint and its strength follow s, so dark skin is not reddened: mix(1, tint * s + .2, age * reach * folds * fold_tint_much * F)",
           "scars: scar_tint by scar_pale * slider * scar_tint_much * F", "freckles: f = clamp((freckles[pattern % 4] - (freckle_from - freckle_gain * slider)) * freckle_edge) * where.r, off at 0: freckle_tint by f * freckle_tint_much * F",
           "ruddy: ruddy_tint by (.45 + .55 * grain.b) * where.g * slider * F; weathered: weather_tint by clamp(blotch * .5) * weather_tint_much * slider * F, blotch = (grain.g - 128/255) * 2 * blotch_reach", "the shared skin's pore strength * (1 + pores * weathered), shine * (1 + shine / 1.2 * weathered)"]
    json.dump(dict(comment="Skin layers for every humanoid race on the shared body, written by tools/makehuman/skin_layers.py build. In no game yet.", area=AREA, sliders=SLIDERS, patterns=len(SEEDS), scars=SCAR_NAMES, numbers=NUM, how=how), open(os.path.join(out, "layers.json"), "w"), indent=1)


def checked(layers):
    "the sliders, held between 0 and 1; a name nobody knows stops"
    bad = set(layers) - {*SLIDERS, "pattern", "scars"} | (set(layers.get("scars", {})) - set(SCAR_NAMES))
    if bad: raise ValueError(f"no such skin layer: {sorted(bad)}")
    return {**{k: float(np.clip(layers.get(k, 0), 0, 1)) for k in SLIDERS}, "pattern": int(layers.get("pattern", 0)) % len(SEEDS), "scars": {k: float(np.clip(v, 0, 1)) for k, v in layers.get("scars", {}).items() if v > 0}}


def apply(colour, normal, rough, area, layers, src=OUT):
    "colour, normal (-1..1, x across v, as the skin sheets hold them: [.., 2] along u, [.., 1] along v) as read by cv2, rough; floats; new arrays back"
    L = checked(layers); N = NUM
    if not any(L[k] for k in SLIDERS) and not L["scars"]: return colour, normal, rough
    H, W = rough.shape; (u0, v0, uw, vh) = area; U, V = np.meshgrid(u0 + (np.arange(W) + .5) / W * uw, v0 + (np.arange(H) + .5) / H * vh); U, V = U.astype("f4"), V.astype("f4"); au, av, aw, ah = AREA; inside = (U > au) & (U < au + aw) & (V > av) & (V < av + ah)
    sheets = {}; n0 = np.float32(128 / 255)
    def at(name, ch, flip=False, tile=False, flat=0.):
        if name not in sheets: im = cv2.imread(os.path.join(src, name + ".png"), -1); sheets[name] = im[..., [2, 1, 0, 3][:im.shape[2]]].astype("f4") / 255
        im = sheets[name][..., ch]; s = im.shape[0]; v = 2 * MID - V if flip else V
        if tile: return cv2.remap(im, ((U / N["tile"][0]) % 1 * s - .5).astype("f4"), ((v / N["tile"][1]) % 1 * s - .5).astype("f4"), cv2.INTER_CUBIC, borderMode=cv2.BORDER_WRAP)
        return np.where(inside, cv2.remap(im, (U - au) / aw * s - .5, (v - av) / ah * s - .5, cv2.INTER_CUBIC, borderMode=cv2.BORDER_REPLICATE), np.float32(flat))
    col, nor, rou = colour.copy(), normal.copy(), rough.copy(); F = np.clip(at("where", 2), 0, 1); p = L["pattern"]; lum = float(col[..., :3][F > .5].mean()); soft = .55 + .45 * lum; fold = np.clip(at("folds_a" if p < 4 else "folds_b", p % 4), 0, 1) * N["reach"] * L["age"]; h = -fold * N["fold"]
    mk = lambda a, t: col[..., :3].__imul__(1 + np.clip(a, 0, 1)[..., None] * (np.array(t[::-1], "f4") - 1)); mk(np.clip(fold, 0, 1) * N["fold_tint_much"] * F, [x * soft + .2 for x in N["fold_tint"]])
    for name, much in L["scars"].items():
        k = PLACES.index(name[:-2]); flip = name[-1] == "l"; h = h + much * 2 * (at("scar_height", k, flip, flat=n0) - n0); mk(at("scar_pale", k, flip) * much * N["scar_tint_much"] * F, N["scar_tint"])
    if L["freckles"]: mk(np.clip((at("freckles", p % 4) - (N["freckle_from"] - N["freckle_gain"] * L["freckles"])) * N["freckle_edge"], 0, 1) * at("where", 0) * N["freckle_tint_much"] * F, N["freckle_tint"])
    if L["ruddy"]: mk((.45 + .55 * at("grain", 2, tile=True)) * at("where", 1) * L["ruddy"] * F, N["ruddy_tint"])
    if L["weathered"]: h = h + N["cushion"] * L["weathered"] * 2 * N["cushion_reach"] * (at("grain", 0, tile=True) - n0); mk(np.clip((at("grain", 1, tile=True) - n0) * 2 * N["blotch_reach"] * .5, 0, 1) * N["weather_tint_much"] * L["weathered"] * F, N["weather_tint"])
    h = (h * F).astype("f4"); k = N["slope"] * (W / uw) / 9846; gx, gy = cv2.Sobel(h, cv2.CV_32F, 1, 0, ksize=3) / 8 * k, cv2.Sobel(h, cv2.CV_32F, 0, 1, ksize=3) / 8 * k; on = F > 0
    a, b = np.clip(nor[..., 2] - gx, -.85, .85), np.clip(nor[..., 1] - gy, -.85, .85); new = np.stack([np.sqrt(np.clip(1 - a * a - b * b, .05, 1)), b, a], -1); nor[..., :3] = np.where(on[..., None], new, nor[..., :3]); return col, nor, np.clip(rou + (np.clip(fold, 0, 1) * N["fold_rough"] + N["weather_rough"] * L["weathered"]) * F, 0, 1)


def stamp(src=OUT):
    "changes when the sheets or the way they are laid on change"
    import zlib
    return [zlib.crc32(open(f, "rb").read()) for f in [os.path.abspath(__file__)] + [os.path.join(src, x) for x in sorted(os.listdir(src))]]


def draw(home, sex, layers, part="skin"):
    "onto the sheets skin_preview.py wrote into a work folder"
    import skin_preview as SP
    f = lambda k: f"{home}/{part}_{sex}_{k}.png"; c, n, r = apply(cv2.imread(f("colour"), -1).astype("f4") / 65535, cv2.imread(f("normal"), -1).astype("f4") / 65535 * 2 - 1, cv2.imread(f("rough"), 0).astype("f4") / 255, SP.PARTS[part][0], layers)
    cv2.imwrite(f("colour"), np.round(np.clip(c, 0, 1) * 65535).astype("u2")); cv2.imwrite(f("normal"), np.round((np.clip(n, -1, 1) * .5 + .5) * 65535).astype("u2")); cv2.imwrite(f("rough"), np.round(r * 255).astype("u1"))


if __name__ == "__main__":
    if sys.argv[1:] != ["build"]: sys.exit(__doc__)
    sys.path.insert(0, HERE); build(); print({f: os.path.getsize(os.path.join(OUT, f)) for f in sorted(os.listdir(OUT))})
