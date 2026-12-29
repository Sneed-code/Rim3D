"""Muscles into the shape itself: the orcs' strokes (relief.py), laid on our body.   python3 muscle.py m|f amount   body_<sex>.npy -> form_<sex>.npy"""
import sys, os
SEX = sys.argv[1]; os.environ['SEX'] = SEX
from fit import *
import relief
P = np.load(f'{T}body_{SEX}.npy'); Z = relief.body(P.copy(), float(sys.argv[2])); d = np.linalg.norm(Z - P, axis=1); print('most mm', d.max() * 1000); np.save(f'{T}form_{SEX}.npy', Z)
