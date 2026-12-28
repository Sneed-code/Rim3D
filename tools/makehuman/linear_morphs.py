"""Face morphs without a Blender build each (tools/makehuman/mh_creator.py, morphs marked "linear"; docs/design/
makehuman.md "Linear face morphs"; sneed 2026-12-14, MetaHuman's whole face rig: about 570 more face morphs, which as
Blender builds would add about an hour to every creator body build).

A face morph is one MakeHuman target file on the base mesh, and everything a creator build does with the base mesh's
face (the body proxy, eyes, brows, lashes, hair cards fitted to it) moves each of its points as a fixed weighted sum of
a few base mesh points. So one learns that sum from the face morphs the build already makes in Blender (each a single
target file whose delta is known: MetaHuman's ARKit shapes and the faceunits ARKit shapes), and lays any other target
on the build by it. Per exported mesh:

- "sum": each moved point's few base points and weights (found by how alike their moves are over every training build,
  then non-negative least squares). Exact for the body proxy (it is one base point per vertex).
- "follow": where the sum does not fit (procedural jewellery and tusks, placed anew by each build), each point follows
  the body point nearest it.
- "still": teeth, tongue (fitted by scale, not a sum) and tusks (rooted in the jaw); morphs that move the teeth are
  built in Blender as before.

LinearMap.fit checks itself on training builds it was not fitted on (every sixth): the body must come out within
HOLD_MM; otherwise it raises and mh_creator builds the linear morphs in Blender after all.
"""
import gzip
import os

import numpy as np

BASE_VERTS = 19158
# MakeHuman base units (decimetres, Y up, +Z forward) to the build's object space (MPFB: metres, Z up, -Y forward).
TO_BUILD = 0.1 * np.array([[1.0, 0.0, 0.0], [0.0, 0.0, -1.0], [0.0, 1.0, 0.0]])
MOVED = 1e-7          # a move below this (metres) is no move
KNOWN = 5e-5          # a build moves a point by more than this (metres): it tells where the point is
CANDIDATES = 8        # base points tried per exported point
SUM_FIT_MM = 1.0      # a mesh whose sum misses a training build by more than this follows the body instead
HOLD_MM = 0.5         # the body on builds left out of the fit: the most any point may miss by
STILL = ("teeth", "tongue", "tusk")
SUM_ROW = 1.0         # weight of the weights-sum-to-1 row, relative to the point's own move


def read_target(path, n=BASE_VERTS):
    """A MakeHuman .target file as a dense delta on the base mesh (n x 3, decimetres)."""
    d = np.zeros((n, 3))
    with (gzip.open(path, "rt", encoding="utf-8") if str(path).endswith(".gz") else open(path, encoding="utf-8")) as f:
        for line in f:
            if not line.strip() or line.startswith("#"):
                continue
            parts = line.split()
            d[int(parts[0])] = [float(x) for x in parts[1:4]]
    return d


def nnls(A, b, iters=60):
    """min |A x - b| with x >= 0 (Lawson and Hanson's active set; A is small)."""
    n = A.shape[1]
    x = np.zeros(n)
    passive = np.zeros(n, dtype=bool)
    for _ in range(iters):
        w = A.T @ (b - A @ x)
        if passive.all() or w[~passive].max(initial=-1.0) <= 1e-12:
            break
        passive[np.argmax(np.where(passive, -np.inf, w))] = True
        while True:
            z = np.zeros(n)
            z[passive] = np.linalg.lstsq(A[:, passive], b, rcond=None)[0]
            if (z[passive] > 0).all():
                x = z
                break
            bad = passive & (z <= 0)
            alpha = np.min(x[bad] / np.maximum(x[bad] - z[bad], 1e-18))
            x = x + alpha * (z - x)
            passive &= x > 1e-12
    return x


class LinearMap:
    def __init__(self, log=print):
        self.log = log
        self.plain = {}
        self.models = {}

    @staticmethod
    def body_name(names):
        human = [n for n in names if n.startswith("Human.") and "body" in n]
        return human[0] if human else None

    def fit(self, plain_npz, builds):
        """plain_npz: the base build's vertices (dump_vertices). builds: [(npz path, base delta n x 3 decimetres)]."""
        plain = np.load(plain_npz)
        self.plain = {k: plain[k].reshape(-1, 3).astype(np.float64) for k in plain.files}
        K = len(builds)
        if K < 20:
            raise ValueError(f"only {K} training builds")
        base = np.stack([d @ TO_BUILD.T for _p, d in builds])                       # K x n x 3
        self.base_moved = np.where(np.abs(base).max(axis=(0, 2)) > MOVED)[0]
        sig_base = base[:, self.base_moved, :].transpose(1, 0, 2)                  # nb x K x 3
        loaded = [np.load(p) for p, _d in builds]
        body = self.body_name(self.plain)
        if body is None:
            raise ValueError("no body mesh in the build")
        hold = np.zeros(K, dtype=bool)
        hold[::6] = True
        self.report = {}
        order = [body] + [m for m in self.plain if m != body]
        for mesh in order:
            rest = self.plain[mesh]
            if any(mesh not in d.files or d[mesh].size != rest.size for d in loaded):
                continue
            moves = np.stack([d[mesh].reshape(-1, 3) - rest for d in loaded])      # K x v x 3
            moved = np.where(np.abs(moves).max(axis=(0, 2)) > MOVED)[0]
            if len(moved) == 0:
                continue
            if any(s in mesh.lower() for s in STILL):
                self.models[mesh] = ("still",)
                continue
            sig = moves[:, moved, :].transpose(1, 0, 2)                             # v x K x 3
            if mesh == body:
                # Checked on builds left out first, then fitted on all.
                # (Only points the fitted builds move: a point only a left-out build moves has nothing to learn from;
                # every face point is moved by several of the builds the real fit uses.)
                known = (np.linalg.norm(sig[:, ~hold], axis=2) > KNOWN).sum(axis=1) >= 3
                refs, w = self._sum(sig[known][:, ~hold], sig_base[:, ~hold])
                pred = np.einsum("vr,vrkc->vkc", w, sig_base[refs][:, :, hold])
                miss = np.linalg.norm(pred - sig[known][:, hold], axis=2).max() * 1000.0
                self.report["hold_mm"] = float(miss)
                self.report["hold_each"] = np.linalg.norm(pred - sig[known][:, hold], axis=2).max(axis=0) * 1000.0
                if miss > HOLD_MM:
                    raise ValueError(f"the body misses builds left out of the fit by {miss:.2f} mm")
            refs, w = self._sum(sig, sig_base)
            fit = np.linalg.norm(np.einsum("vr,vrkc->vkc", w, sig_base[refs]) - sig, axis=2).max() * 1000.0
            if fit <= SUM_FIT_MM:
                self.models[mesh] = ("sum", moved, self.base_moved[refs], w)
            else:
                # The body point nearest each point (rest positions, same object space for every mesh of the build).
                from_body = self.models.get(body)
                if from_body is None or from_body[0] != "sum":
                    raise ValueError("the body has no sum")
                brest = self.plain[body]
                bmoved = from_body[1]
                nearest = np.empty(len(rest), dtype=np.int64)
                for s in range(0, len(rest), 4096):
                    d2 = ((rest[s:s + 4096, None, :] - brest[None, bmoved, :]) ** 2).sum(axis=2)
                    nearest[s:s + 4096] = d2.argmin(axis=1)
                self.models[mesh] = ("follow", nearest)
            self.report[mesh] = (self.models[mesh][0], round(float(fit), 3))
        self.log("linear morphs:", f"body misses left-out builds by {self.report['hold_mm']:.3f} mm;",
                 ", ".join(f"{m} {v[0]}" for m, v in self.report.items() if m != "hold_mm"))
        return self

    @staticmethod
    def _sum(sig, sig_base):
        """Each point's CANDIDATES most alike base points (cosine of their moves over the builds) and weights."""
        v = len(sig)
        a = sig.reshape(v, -1)
        b = sig_base.reshape(len(sig_base), -1)
        an = a / (np.linalg.norm(a, axis=1, keepdims=True) + 1e-18)
        bn = b / (np.linalg.norm(b, axis=1, keepdims=True) + 1e-18)
        r = min(CANDIDATES, len(b))
        refs = np.zeros((v, r), dtype=np.int64)
        for s in range(0, v, 1024):
            sim = an[s:s + 1024] @ bn.T
            refs[s:s + 1024] = np.argpartition(-sim, r - 1, axis=1)[:, :r]
        # The weights of a fitted point sum to 1 (MakeHuman's proxies and clothes place a point by barycentric weights on
        # base points): a strong extra row, so of base points that moved alike in the builds the one that moved as much
        # is taken, not a nearby one scaled to fit.
        w = np.zeros((v, r))
        for i in range(v):
            A = b[refs[i]].T
            lam = SUM_ROW * np.linalg.norm(a[i])
            w[i] = nnls(np.vstack([A, np.full((1, r), lam)]), np.append(a[i], lam))
        return refs, w

    def apply(self, delta, path):
        """Writes the build of the plain character plus one base mesh delta (n x 3 decimetres) as dump_vertices would."""
        d = delta @ TO_BUILD.T
        body = self.body_name(self.plain)
        out = {}
        moved_body = None
        if body in self.models:
            _k, moved, refs, w = self.models[body]
            moved_body = np.zeros_like(self.plain[body])
            moved_body[moved] = np.einsum("vr,vrc->vc", w, d[refs])
        for mesh, rest in self.plain.items():
            model = self.models.get(mesh)
            pos = rest.copy()
            if model is None or model[0] == "still":
                pass
            elif mesh == body:
                pos += moved_body
            elif model[0] == "sum":
                _k, moved, refs, w = model
                pos[moved] += np.einsum("vr,vrc->vc", w, d[refs])
            elif model[0] == "follow" and moved_body is not None:
                pos += moved_body[self.models[body][1]][model[1]]
            out[mesh] = pos.astype(np.float32).reshape(-1)
        os.makedirs(os.path.dirname(path) or ".", exist_ok=True)
        np.savez(path, **out)
        return path
