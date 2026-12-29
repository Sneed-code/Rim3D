"""The people's skin as the game draws it (SkinRulesCommandlet.cpp's rules, number for number), worked out on one fine sheet of the head for previews without Unreal
(face_preview.py). First written for the tieflings (branch 3cfxse). The sheets it reads: skin_rules.py, scalp_sheet.py, makeup_sheet.py, each with /tmp/skinrules.

    python3 tools/makehuman/skin_preview.py <work folder> f|m [base=<skin picture on MakeHuman's layout>]
writes skin_<f|m>_{colour,rough,normal,micro}.png for the head and trunk_... for neck, shoulders and chest (PARTS: which piece of the layout, v down). Without a base the skin is one even colour under the rules."""
import os, sys, numpy as np, cv2
HERE = os.path.dirname(os.path.abspath(__file__)); RULES = '/tmp/skinrules/'; PARTS = {'skin': ((.70, .2566, .30, .52), 2954, 5120), 'trunk': ((.18, .02, .40, .24), 3072, 1843)}
lin = lambda c: np.where(c <= .04045, c / 12.92, ((c + .055) / 1.055) ** 2.4); srgb = lambda c: np.where(c <= .0031308, c * 12.92, 1.055 * np.clip(c, 0, None) ** (1 / 2.4) - .055)
sat = lambda x: np.clip(x, 0, 1); smooth = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(sat((x - a) / (b - a))); f3 = lambda *v: np.array(v, 'f4')
def rgba(p):
    im = cv2.imread(p, cv2.IMREAD_UNCHANGED); return np.dstack([im[..., 2::-1], im[..., 3] if im.shape[2] == 4 else np.full(im.shape[:2], 255, 'u1')]).astype('f4') / 255
def crop(im, area=(0, 0, 1, 1), interp=cv2.INTER_CUBIC, wrap=False, U=None, V=None):
    h, w = im.shape[:2]; return cv2.remap(im, ((U - area[0]) / area[2] * w - .5).astype('f4'), ((V - area[1]) / area[3] * h - .5).astype('f4'), interp, borderMode=cv2.BORDER_WRAP if wrap else cv2.BORDER_REPLICATE)
def go(work, sex, look, base=None, deepk=1., strong=1., part='skin'):
    n = 'fm'.index(sex) + 3; AREA, W, H = PARTS[part]
    """deepk: how dark-skinned the rules take a race to be (its colour is paint-dark, its skin is not); strong: how uneven"""
    U, V = np.meshgrid(AREA[0] + (np.arange(W) + .5) / W * AREA[2], AREA[1] + (np.arange(H) + .5) / H * AREA[3]); U, V = U.astype('f4'), V.astype('f4')
    at = lambda im, **k: crop(im, U=k.pop('u', U), V=k.pop('v', V), **k); Tile = rgba(RULES + 'tile.png'); tile = lambda ch, k, o, swap=False: at(Tile[..., ch], u=(U * k + o[0]) % 1, v=(V * k + o[1]) % 1, wrap=True, interp=cv2.INTER_LINEAR)
    seed = (n * .37 + .19) % 1; spot = np.array([seed, seed * 1.7]); Skin = lin(f3(*look['skin'])); Base = lin(at(rgba(base)[..., :3])) if base else np.ones((H, W, 3), 'f4') * Skin; R = np.full((H, W), .50, 'f4'); N = np.dstack([np.zeros((H, W, 2), 'f4'), np.ones((H, W), 'f4')]); body = np.dstack([at(rgba(RULES + 'body.png')[..., i]) for i in range(4)])
    X = lambda a: np.asarray(a)[..., None]; lum = lambda c: c @ f3(.3, .59, .11); Base = Base + (X(lum(Base)) - Base) * look.get('mute', .20); deep = float(sat((.60 - lum(Skin)) / .52)) * deepk; men = look.get('men', True); mk = lambda c, a, t: c * (1 + X(a) * (t - 1)); flush = (body[..., 0] - .2) / .8
    Vm = np.where(V < .5166, 1.0332 - V, V); lipm = at(rgba(RULES + 'makeup.png')[..., 3], u=U, v=Vm, area=(.78, .5166, .15, .15), interp=cv2.INTER_LINEAR) * ((U > .78) & (U < .93) & (Vm < .665)) if os.path.exists(RULES + 'makeup.png') else np.zeros_like(U)
    if not base: Base = Base + (lin(f3(*look['lip'])) - Base) * X(lipm * .85)
    big = tile(3, 5, spot) * 2 - 1; little = tile(3, 14, spot * 2.3) * 2 - 1; slow = tile(3, 1.3, spot * 4.1) * 2 - 1; mott = (big * .6 + little * .4) * (1 - .35 * deep); c = Base * (1 - X(mott) * strong * f3(.09, .38, .34) * .45); c = c * (1 + X(slow) * strong * f3(.03, 0, -.07))
    fx, fy = U, abs(V - .5166); face = (U > .76) & (fy < .12); brow = (1 - smooth(.800, .822, fx)) * (1 - smooth(.050, .095, fy)) * face; jaw = smooth(.885, .915, fx) * (1 - smooth(.05, .10, fy)) * face; el = lambda x, y, a, b: sat(1 - ((fx - x) / a) ** 2 - ((fy - y) / b) ** 2) * face
    thin = el(.8470, .0300, .0075, .0170); wing = el(.8830, .0135, .0085, .0085); br = 1 + .6 * big + .4 * little; pale = 1 - .55 * deep
    c = mk(c, brow * br * pale * strong, f3(1.012, 1.005, .930)); c = mk(c, jaw * br * pale * (1 - lipm) * strong, f3(.965, .985, .985)); c = mk(c, thin * br * pale * strong, f3(.95, .915, .95)); lid = el(.8325, .0427, .0125, .0220); c = mk(c, sat(lid * 1.6) * br * pale * strong, f3(.93, .82, .82)); c = mk(c, wing * br * pale * strong * look.get('flush', .5), f3(1., .80, .78)); moist = np.maximum(el(.8530, .0520, .0110, .0210), .8 * el(.8640, 0, .0220, .0050)) * (1 - lipm)
    grain = tile(3, 37, spot * 3.3) * 2 - 1; d1 = tile(0, 19, spot * 1.9); pore = sat((d1 - .62 + .45 * body[..., 2]) * 2.6) * (.3 + .7 * body[..., 2]); c = c * (1 + X(grain) * (1 - .4 * deep) * f3(.045, .085, .080)); c = mk(c, pore * (.55 - .15 * deep), f3(.74, .52, .46))
    re = rgba(HERE + '/../../assets/people_skin/relief.png'); inside = (Vm - .5166 < .2587) & (U > .7005) & (U < .9587); g = lambda ch: at(re[..., ch], u=U, v=Vm, area=(.70, .5166, .26, .26)) * inside + .5 * ~inside; fr, fg, fb = g(0), g(1), g(2)
    much = (.75 + .35 * look.get('age', .3)) * (1 - .45 * thin) * (1 + .3 * body[..., 2]) * (1 - .35 * deep); much = much + (1.25 - much) * lipm; much = much * inside * (.60 if men else .42); bx = (fr * 2 - 1) * much; by = (fg * 2 - 1) * np.where(V < .5166, -1, 1) * much; ridge = sat((fb - .40) * 5); R = R + ((.46 + (.17 - .46) * ridge * .8) - R) * lipm * .55; c = mk(c, sat((.5 - fb) * 2.4) * much * (.50 - .15 * deep), f3(.70, .50, .45))
    red = f3(1., .62, .60) * (1 - deep) + f3(.70, .54, .50) * deep; c = c * (1 + X(np.clip(flush * look.get('flush', .5) * (1 + .5 * mott * 1.4), -.25, 1.1)) * (red - 1)); c = mk(c, body[..., 1] * look.get('veins', .7) * (1 - .6 * deep), f3(.60, .84, 1.02))
    mole = tile(1, 2.3, spot * 7.7); c = mk(c, sat((mole - .70) * 5) * .8, f3(.42, .27, .20))
    if look.get('stubble', 0) and os.path.exists(RULES + 'scalp.png'): ro = at(rgba(RULES + 'scalp.png')[..., 2], u=U, v=Vm, area=(.60, .5166, .40, .40), interp=cv2.INTER_LINEAR); sp = tile(0, 31, (0, 0)); a = X(sat(ro * look['stubble'] * (.55 + .75 * sat(sp * 1.6 - .2)))); hc = lin(f3(*look['hair'])); c = c + (((c * f3(.60, .66, .74)) * .82 + hc * .18) - c) * a
    temple = smooth(.055, .100, fy) * (1 - smooth(.90, .93, fx)) * face; rough = R + .09 * temple + .04 - .40 * .16 * body[..., 2] * (1 - lipm) - little * .06 + slow * .05 + pore * .12 - moist * .15 * (.8 + .4 * little) + (.5 - fb) * .35 * inside; nx, ny = N[..., 0] + bx, N[..., 1] + by; nz = np.sqrt(np.clip(1 - np.minimum(nx ** 2 + ny ** 2, .8), .05, 1))
    out = lambda k, a: cv2.imwrite(f'{work}/{part}_{sex}_{k}.png', a)
    out('colour', (sat(srgb(c))[..., ::-1] * 65535).astype('u2')); out('rough', (sat(rough) * 255).astype('u1')); out('normal', ((np.dstack([nz, ny, nx]) * .5 + .5) * 65535).astype('u2')) ; micro = (.62 + .45 * body[..., 2]) * (1 - .45 * thin) * (1 - .55 * lipm); cv2.imwrite(f'{work}/{part}_{sex}_micro.png', (sat(micro) * 255).astype('u1')); print(sex, 'skin sheet, rough', np.percentile(rough, [2, 50, 98]).round(2))
LOOK = {'f': dict(skin=(.80, .635, .565), lip=(.70, .42, .38), men=False, mute=0., age=.25), 'm': dict(skin=(.735, .57, .49), lip=(.61, .385, .345), men=True, mute=0., age=.4, stubble=.55, hair=(.12, .08, .055))}
if __name__ == '__main__':
    for part in PARTS: go(sys.argv[1], sys.argv[2], LOOK[sys.argv[2]], next((a[5:] for a in sys.argv if a.startswith('base=')), None), part=part)
