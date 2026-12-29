"""Muscles into the shape itself: shoulders' bulk (the orcs' relief.py) and the strokes read off our pictures (strokes.py).   python3 muscle.py m|f   body_<sex>.npy -> form_<sex>.npy"""
import sys, os
SEX = sys.argv[1]; os.environ['SEX'] = SEX
from fit import *
import relief, strokes, figure as FG
unit = lambda v: v / (np.linalg.norm(v, axis=-1, keepdims=True) + 1e-12)
P = np.load(f'{T}body_{SEX}.npy'); relief.FRONT, relief.BACK, relief.ARMS = [], [], []; relief.BULK = [(a, r, h * (.8 if SEX == 'm' else .35)) for a, r, h in relief.BULK]; Z = relief.body(P.copy(), 1.); st = FG.Stand(0 if SEX == 'm' else 4)
q, A = L.pose(Z, st.turns(Z)); q = q[:S]; n = Q.normals(q); ns = unit(L.H.smooth(n, 3)); m = strokes.height(st, q, n, 11); Z[:S] += np.einsum('vji,vj->vi', A[:S], ns * m[:, None])
if SEX == 'f':      # cloth over the breasts: one round form
    for sg in (1, -1): k = np.nonzero((Z[:S, 0] * sg > .02) & (abs(Z[:S, 0]) < .16) & (Z[:S, 2] > .15) & (Z[:S, 2] < .45))[0]; c = Z[k[np.argmin(Z[k, 1])]]; w = np.exp(-(np.linalg.norm(Z[:S] - c, axis=1) / .036) ** 4); s = L.H.smooth(Z[:S], 24); Z[:S] += (s - Z[:S] + [0, -.005, 0]) * w[:, None]; w = np.exp(-(np.linalg.norm(Z[:S] - c, axis=1) / .024) ** 4); s = L.H.smooth(Z[:S], 220); Z[:S] += (s - Z[:S]) * w[:, None]
print('most mm', np.linalg.norm(Z - P, axis=1).max() * 1000); np.save(f'{T}form_{SEX}.npy', Z)
