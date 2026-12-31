"""The game's own roots (ColonySim/RootShape.h) round any body, in the cloud. Built by itself on first use.
  python3 rootfx.py check <body.npz>...   v (n,3), f (m,3): wraps each, says how deep a root ever goes into the skin, and how long it took."""
import ctypes, os, subprocess, sys, tempfile, time
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); SIM = HERE + '/../../game/Plugins/ColonySim/Source/ColonySim'
_L = None


def lib():
    global _L
    if _L is None:
        so = os.path.join(tempfile.mkdtemp(), 'roots.so')
        subprocess.check_call(['g++', '-std=c++20', '-O2', '-shared', '-fPIC', '-I' + SIM + '/Public', HERE + '/api.cpp', SIM + '/Private/RootShape.cpp', '-o', so])
        _L = ctypes.CDLL(so); _L.roots_wrap.restype = ctypes.c_void_p
        for n in ('about', 'bursts', 'knots', 'mesh', 'get', 'tear', 'piece', 'piece_get', 'free'): getattr(_L, 'roots_' + n).argtypes = None
    return _L


F = lambda a: a.ctypes.data_as(ctypes.c_void_p)


def sample(v, f, bone=None, gap=.013, most=400000):
    """Points on every triangle no farther apart than `gap`: what the game takes from the drawn skin."""
    v = np.asarray(v, 'f8'); f = np.asarray(f)[:, :3]; a, b, c = v[f[:, 0]], v[f[:, 1]], v[f[:, 2]]
    longest = np.sqrt(np.maximum.reduce([((a - b) ** 2).sum(1), ((b - c) ** 2).sum(1), ((c - a) ** 2).sum(1)])); n = np.clip(np.ceil(longest / gap), 1, 400).astype(int); bone = np.zeros(len(v), 'i4') if bone is None else np.asarray(bone, 'i4'); on = np.unique(f); P, B = [v[on]], [bone[on]]
    for k in np.unique(n):
        if k == 1: continue
        m = n == k; i, j = np.meshgrid(np.arange(k + 1), np.arange(k + 1)); q = i + j <= k; u, w = (i[q] / k)[None, :, None], (j[q] / k)[None, :, None]
        P.append((a[m][:, None] * (1 - u - w) + b[m][:, None] * u + c[m][:, None] * w).reshape(-1, 3)); B.append(np.repeat(bone[f[m, 0]], q.sum()))
    P, B = np.concatenate(P), np.concatenate(B); _, i = np.unique(np.floor(P / gap).astype('i8') @ [1, 1 << 20, 1 << 40], return_index=True); return P[i].astype('f4'), B[i].astype('i4')


class Roots:
    def __init__(s, at, bone=None, seed=1, fine=1.):
        at = np.ascontiguousarray(at, 'f4'); bone = np.zeros(len(at), 'i4') if bone is None else np.ascontiguousarray(bone, 'i4'); s.h = ctypes.c_void_p(lib().roots_wrap(len(at), F(at), F(bone), ctypes.c_uint(seed), ctypes.c_float(fine)))
        a, b, c, d = ctypes.c_float(), ctypes.c_float(), ctypes.c_int(), ctypes.c_int(); lib().roots_about(s.h, *map(ctypes.byref, (a, b, c, d))); s.size, s.bound, s.count = a.value, b.value, c.value; s.bursts = np.zeros((d.value, 8), 'f4'); lib().roots_bursts(s.h, F(s.bursts))
    def knots(s): o = np.zeros((lib().roots_knots(s.h, None), 8), 'f4'); lib().roots_knots(s.h, F(o)); return o
    @staticmethod
    def moves(m): return np.zeros((0, 12), 'f4') if m is None else np.ascontiguousarray(m, 'f4').reshape(-1, 12)
    def mesh(s, age, wither=0., strain=0., moves=None):
        m = s.moves(moves); a, b = ctypes.c_int(), ctypes.c_int(); lib().roots_mesh(s.h, ctypes.c_float(age), ctypes.c_float(wither), ctypes.c_float(strain), len(m), F(m), ctypes.byref(a), ctypes.byref(b)); v, t = np.zeros((a.value, 10), 'f4'), np.zeros((b.value, 3), 'u4'); lib().roots_get(s.h, F(v), F(t)); return v, t
    def tear(s, age, strain=0., moves=None):
        m = s.moves(moves); out = []
        for i in range(lib().roots_tear(s.h, ctypes.c_float(age), ctypes.c_float(strain), len(m), F(m))):
            mid, l, a, b = np.zeros(3, 'f4'), ctypes.c_float(), ctypes.c_int(), ctypes.c_int(); lib().roots_piece(s.h, i, F(mid), ctypes.byref(l), ctypes.byref(a), ctypes.byref(b)); v, t = np.zeros((a.value, 10), 'f4'), np.zeros((b.value, 3), 'u4'); lib().roots_piece_get(s.h, i, F(v), F(t)); out.append((mid, l.value, v, t))
        return out


def depth(k, at):
    """How far each place's own thickness goes past the nearest skin."""
    from scipy.spatial import cKDTree
    return k[:, 3] - cKDTree(at).query(k[:, :3])[0]


if __name__ == '__main__' and sys.argv[1] == 'check':
    lib(); bad = 0
    for p in sys.argv[2:]:
        z = np.load(p); at, _ = sample(z['v'], z['f']); hi, lo = at.max(0), at.min(0)
        for seed in (1, 2, 3):
            t = time.time(); r = Roots(at, seed=seed); t = time.time() - t; k = r.knots(); d = depth(k, at); held = k[:, 5] > .5; v, tr = r.mesh(9.)
            deep = d.max(); bad += deep > .012 * max(1, r.size); print(f"{os.path.basename(p)[:-4]:14s} {'x'.join(f'{x:.2f}' for x in hi - lo)} m, size {r.size:.2f}, {r.count} strands, {len(tr)} faces, {t * 1000:.0f} ms, bound {r.bound:.2f} s, deepest {deep * 1000:.1f} mm, deeper than 5 mm {100 * (d > .005).mean():.2f}%, held {held.mean():.2f}, gap to skin median {np.median(-d[held]) * 1000:.0f} mm")
    sys.exit(bad > 0)
