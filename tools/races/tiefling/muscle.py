"""Muscles into the shape itself: shoulders' bulk (the orcs' relief.py) and the strokes read off our pictures (strokes.py).   python3 muscle.py m|f   body_<sex>.npy -> form_<sex>.npy"""
import sys, os
SEX = sys.argv[1]; os.environ['SEX'] = SEX
from fit import *
import relief, strokes, figure as FG
unit = lambda v: v / (np.linalg.norm(v, axis=-1, keepdims=True) + 1e-12)
P = np.load(f'{T}body_{SEX}.npy'); relief.FRONT, relief.BACK, relief.ARMS = [], [], []; relief.BULK = [(a, r, h * (.8 if SEX == 'm' else .35)) for a, r, h in relief.BULK]; Z = relief.body(P.copy(), 1.); st = FG.Stand(0 if SEX == 'm' else 4)
q, A = L.pose(Z, st.turns(Z)); q = q[:S]; n = Q.normals(q); ns = unit(L.H.smooth(n, 3)); m = strokes.height(st, q, n, 11); Z[:S] += np.einsum('vji,vj->vi', A[:S], ns * m[:, None])
np.save(f'{T}whole_{SEX}.npy', Z)      # THE GAME'S SHAPE: the body as it is. What follows is only for our own dressed pictures and never leaves this folder
if SEX == 'f':      # cloth over the breasts: one round form, the bowl round the tip carried on over it
    for sg in (1, -1):
        k = np.nonzero((Z[:S, 0] * sg > .02) & (abs(Z[:S, 0]) < .16) & (Z[:S, 2] > .15) & (Z[:S, 2] < .45))[0]; c = Z[k[np.argmin(Z[k, 1])]].copy(); d = Z[:S] - c; r = np.hypot(d[:, 0], d[:, 2]); fr = (d[:, 1] < .05) & (r < .05); g = np.nonzero(fr & (r > .022))[0]
        B = lambda i: np.c_[np.ones(len(i)), d[i, 0], d[i, 2], d[i, 0] ** 2, d[i, 2] ** 2, d[i, 0] * d[i, 2]]; w = np.linalg.lstsq(B(g), d[g, 1], rcond=None)[0]; i = np.nonzero(fr & (r < .034))[0]; mv = (B(i) @ w - d[i, 1]) * np.clip((.034 - r[i]) / .010, 0, 1); Z[i, 1] += mv; print('tip mm', mv.min() * 1000, mv.max() * 1000)
print('most mm', np.linalg.norm(Z - P, axis=1).max() * 1000); np.save(f'{T}form_{SEX}.npy', Z)
