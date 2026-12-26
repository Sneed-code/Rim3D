"""Tests for the MetaHuman head mesh welded on our body (tools/makehuman/mh_headtopo.py). The real head needs a MetaHuman
DNA file (not in Git), so these weld two made-up meshes of different density: a neck and head as rings of quads.

Run: python3 -m unittest discover -s tools/tests
"""
import sys
import unittest
from pathlib import Path

try:
    import numpy as np
except ImportError:  # the CI data job has plain Python
    np = None

TOOLS = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(TOOLS / "makehuman"))


def ring_mesh(heights, around, radius):
    """Quads between rings of points at the given heights (z up), `around` points a ring; texture u round, v up."""
    rings = len(heights)
    ang = np.linspace(0, 2 * np.pi, around, endpoint=False)
    V = np.array([[radius(h) * np.sin(a), -radius(h) * np.cos(a), h] for h in heights for a in ang])
    faces, uv = [], []
    for r in range(rings - 1):
        for k in range(around):
            a, b = r * around + k, r * around + (k + 1) % around
            faces.append([a, b, b + around, a + around])
            u0, u1 = k / around, (k + 1) / around
            uv += [(u0, r / rings), (u1, r / rings), (u1, (r + 1) / rings), (u0, (r + 1) / rings)]
    faces = np.array(faces)
    return V, faces, np.array(uv)


def neck_radius(h):
    # a neck (about 6) under a rounder head
    return 6.0 + 4.0 * np.clip((h - 136.0) / 8.0, 0.0, 1.0) * np.sin(np.clip((h - 136.0) / 30.0, 0, 1) * np.pi)


@unittest.skipIf(np is None, "needs numpy")
class MhHeadTopoTests(unittest.TestCase):
    def test_closest_on_triangles(self):
        import mh_headtopo as H
        rng = np.random.default_rng(3)
        tri = rng.normal(size=(200, 3, 3))
        p = rng.normal(size=(200, 3)) * 2
        q, bary = H.closest_on_triangles(tri[:, 0], tri[:, 1], tri[:, 2], p)
        self.assertTrue(np.allclose((bary[:, :, None] * tri).sum(1), q))
        self.assertTrue((bary >= -1e-9).all())
        # no sampled point on each triangle is nearer
        w = rng.dirichlet([1, 1, 1], size=400)
        for i in range(0, 200, 17):
            pts = w @ tri[i]
            self.assertLessEqual(np.linalg.norm(q[i] - p[i]), np.linalg.norm(pts - p[i], axis=1).min() + 1e-9)

    def test_weld(self):
        import mh_headtopo as H
        # Our body: a coarse neck and head, z up, in centimetres.
        bh = np.arange(110.0, 166.0, 1.5)
        V, F, uv = ring_mesh(bh, 24, neck_radius)
        n = len(V)
        shift = np.zeros((n, 3))
        shift[:, 0] = 0.5
        body = dict(V=V, face_start=np.arange(len(F)) * 4, face_total=np.full(len(F), 4), loop_vert=F.reshape(-1),
                    loop_uv=uv, W=np.ones((n, 1), np.float32), keys={"Test": shift, "MetaHumanHead": np.zeros((n, 3))},
                    landmarks=np.array([[3.0, -8.0, 150.0], [-3.0, -8.0, 150.0], [0.0, -9.0, 143.0], [0.0, -8.5, 141.0]]))
        # The "MetaHuman": a finer head in its own axes (y up, z forward), from below its cut upwards.
        hh = np.arange(124.0, 166.0, 0.5)
        P, G, _uv = ring_mesh(hh, 64, neck_radius)
        to_mh = lambda X: np.stack([X[:, 0], X[:, 2], -X[:, 1]], 1)  # noqa: E731 - z up, -y forward -> y up, z forward
        head = dict(pos=to_mh(P), polys_start=np.arange(len(G)) * 4, polys_index=G.reshape(-1),
                    landmarks=to_mh(body["landmarks"]), eye_radius=1.2, native={})
        out, rep = H.swap_arrays(body, head, log=lambda *a: None)
        self.assertAlmostEqual(rep["scale"], 1.0, places=4)
        # One welded mesh: every edge has two faces but the body's bottom ring and the head's top ring.
        edges = {}
        for f in range(len(out["face_start"])):
            vs = out["loop_vert"][out["face_start"][f]:out["face_start"][f] + out["face_total"][f]]
            for i in range(len(vs)):
                a, b = int(vs[i]), int(vs[(i + 1) % len(vs)])
                edges[(min(a, b), max(a, b))] = edges.get((min(a, b), max(a, b)), 0) + 1
        open_edges = [e for e, c in edges.items() if c == 1]
        self.assertEqual(len(open_edges), 24 + 64)
        self.assertFalse([e for e, c in edges.items() if c > 2])
        # The head points carry our morph; the weights too.
        heads = rep["head_index"][rep["head_index"] >= 0]
        self.assertTrue(np.allclose(out["keys"]["Test"][heads], shift[0], atol=1e-6))
        self.assertTrue(np.allclose(out["W"], 1.0, atol=1e-5))
        # Nothing stretched across the texture's seam.
        uvs = out["loop_uv"]
        for f in range(len(out["face_start"])):
            u = uvs[out["face_start"][f]:out["face_start"][f] + out["face_total"][f], 0]
            self.assertLess(np.ptp(u), 0.3)
        # Every new point stays on our neck and head: near the round profile, less what our flat 24-sided faces cut off it.
        X = out["V"]
        r = np.hypot(X[:, 0], X[:, 1])
        self.assertLess(np.abs(r - neck_radius(X[:, 2])).max(), 0.16)

    def test_keeps_the_person(self):
        """The MetaHuman's own, other head shape and a landmark that is off never show: the new head has our shape."""
        import mh_headtopo as H
        bh = np.arange(110.0, 166.0, 1.5)
        V, F, uv = ring_mesh(bh, 24, neck_radius)
        n = len(V)
        # The other person: a head up to 1.5 cm wider, growing in above the neck.
        wider = lambda X: X * [1, 1, 0] * (0.15 * H.smoothstep((X[:, 2] - 142.0) / 8.0))[:, None]  # noqa: E731
        eyes = np.array([[3.0, -8.0, 150.0], [-3.0, -8.0, 150.0], [0.0, -9.0, 143.0], [0.0, -8.5, 141.0]])
        body = dict(V=V, face_start=np.arange(len(F)) * 4, face_total=np.full(len(F), 4), loop_vert=F.reshape(-1),
                    loop_uv=uv, W=np.ones((n, 1), np.float32), keys={"MetaHumanHead": wider(V)}, landmarks=eyes)
        P, G, _uv = ring_mesh(np.arange(124.0, 166.0, 0.5), 64, neck_radius)
        to_mh = lambda X: np.stack([X[:, 0], X[:, 2], -X[:, 1]], 1)  # noqa: E731
        # its landmarks say 7 mm further back than ours do, as the real ones did
        head = dict(pos=to_mh(P + wider(P)), polys_start=np.arange(len(G)) * 4, polys_index=G.reshape(-1),
                    landmarks=to_mh(eyes + [0.0, 0.7, 0.0]), eye_radius=1.2, native={})
        out, rep = H.swap_arrays(body, head, log=lambda *a: None)
        X = out["V"][rep["head_index"][rep["head_index"] >= 0]]
        X = X[X[:, 2] < 163.0]
        off = np.abs(np.hypot(X[:, 0], X[:, 1]) - neck_radius(X[:, 2]))
        self.assertLess(np.percentile(off, 95), 0.2)
        self.assertLess(off.max(), 0.4)


if __name__ == "__main__":
    unittest.main()
