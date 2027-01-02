"""The painted skin as the game reads it (RaceMaterials.h), one of each for a sex and for every head and tone, as tools/races/orc/bake.py makes the orcs':
assets/mh_races/T_RaceImp<F|M>.png (how far to the dark, the blood and the pale colour; the shade in creases) and T_RaceImp<F|M>Relief.png (its own normal map,
green down); and T_RaceImpFiend<F|M>.png with its relief, for those on the fiendish side: scales at the temples and down the neck, and a man's cracked skin.
What the game puts on by itself stays off: pores, hair roots, beard, freckles, moles, brows, clothes.   SEX=f python3 bake.py"""
import sys, os, numpy as np
import person as PR, figure as FG, fiend as FD, hide as HD, lab as L
from scipy.spatial import cKDTree
from scipy.ndimage import distance_transform_edt
from PIL import Image
SEX = os.environ.get('SEX', 'm'); OUT = L.R + 'assets/mh_races/'; T = PR.T; lin = PR.lin
SKIN, DARK, PALE, BLOOD = (np.array(v) for v in ((.56, .38, .42), (.28, .17, .21), (.70, .51, .54), (1.22, .72, .74)))      # RaceArt.h, tools/races/skin.py


def model(r, g, b):
    S, D, P = map(lin, (SKIN, DARK, PALE)); c = S + (P - S) * (b * .85)[:, None]; c = c + (D - c) * (r * .90)[:, None]; return c * (1 + (BLOOD - 1) * g[:, None])


def one(n, fiend):
    look = dict(PR.LOOK[n], skin=tuple(SKIN), lip=tuple(SKIN * [1.02, .80, .82]), beard=0., freck=0., moles=0, roots=0, pores=0, blotch=.55); look.pop('fiend', None); PR.LOOK[n] = look
    bare = np.load(f'{T}bare_{n}.npy'); st = FG.Stand(n); P = st.body(bare); s = HD.sheet(2048); got = {}; real = FG.dressed; horns = [PR.Horn(n, j) for j in range(len(PR.HORNS[n]))] if fiend else []
    if not hasattr(s, 'texel'): im = np.full((s.size, s.size, 3), np.nan, 'f4'); im[s.have] = s.p; s.texel = float(np.nanmedian(np.linalg.norm(im[1000:1200, 1:] - im[1000:1200, :-1], axis=2)))
    for h in horns: h.seat(P); PR.raised(P, h)
    def catch(st, s, f, C, h, rough, skin):
        if fiend: C, h = FD.hide_(s, f, P, n, PR.landmarks(P, n), horns, C, h, np.array(SKIN, 'f4'), dict(scales=('temple', 'neck'), cracks=SEX == 'm'), 1.)
        C, h, rough, m = real(st, s, f, C, h, rough, skin, wear=False); C = C / (1 + (np.array([.01, -.12, -.13], 'f4') if SEX == 'm' else np.array([-.03, -.05, -.03], 'f4')) * (1 - s.on_head)[:, None])      # that step was for our own pictures, whose heads are coloured once more
        got.update(C=C, h=h); return C, h, rough, m
    FG.dressed = catch
    try: f = PR.skin(s, P, n, [], f'/tmp/tfbake_{n}', st)
    finally: FG.dressed = real
    C, h = lin(np.clip(got['C'], 0, 1)), got['h']; k = 26; a = np.linspace(0, 1, k); r, g, b = (x.ravel() for x in np.meshgrid(a, a, a, indexing='ij')); ok = r * b < .12; r, g, b = r[ok], g[ok], b[ok]
    d, i = cKDTree(np.sqrt(model(r, g, b))).query(np.sqrt(C), k=4, workers=-1); w = 1 / np.maximum(d, 1e-3) ** 2; w /= w.sum(1, keepdims=True); R, G, B = ((x[i] * w).sum(1) for x in (r, g, b))
    cav = np.clip((h - HD.blur(s, h, .0022)) / .00022, -1, 1); A = np.clip(.5 + (.16 * np.minimum(cav, 0) + .05 * np.maximum(cav, 0)) / 1.5, 0, 1)
    e = np.abs(np.sqrt(model(R, G, B)) - np.sqrt(C)).mean(1); print(SEX, 'fiend' if fiend else '', 'colour off by (0..1): mean', round(e.mean(), 4), '99 of 100 under', round(np.percentile(e, 99), 3), 'means', [round(float(x.mean()), 3) for x in (R, G, B, A)])
    name = OUT + f"T_RaceImp{'Fiend' if fiend else ''}{SEX.upper()}"; lv = np.array([63, 31, 63, 63.]); im = (np.round(np.clip(s.paint(np.stack([R, G, B, A], 1).astype('f4')), 0, 1) * lv) / lv * 255 + .5).astype('u1'); Image.fromarray(im, 'RGBA').save(name + '.png', compress_level=9)
    N = HD.normalmap(s, f, h); N[~s.have] = (.5, .5, 1); j = distance_transform_edt(~s.have, return_distances=False, return_indices=True); N = N[j[0], j[1]]; N[..., 2] = 1; Image.fromarray((np.round(N * 127) / 127 * 255 + .5).astype('u1'), 'RGB').save(name + 'Relief.png', compress_level=9)
    print([os.path.getsize(name + y + '.png') // 1024 for y in ('', 'Relief')], 'KB')


one(0 if SEX == 'm' else 4, False); one(8 if SEX == 'm' else 12, True)
