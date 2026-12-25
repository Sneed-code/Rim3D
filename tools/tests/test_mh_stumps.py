"""The stump ends for the game's cuts (tools/makehuman/mh_stumps.py), the numpy part without Blender: a straight limb
folded at its joint, as the game folds it, gets a wound over the flat face and a collar on the skin."""
import math
import os
import sys
import types
import unittest

try:
    import numpy as np
except ImportError:  # the CI runner's Python may have no numpy
    np = None

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "makehuman"))
st = None
if np is not None:
    sys.modules.setdefault("bpy", types.ModuleType("bpy"))
    sys.modules.setdefault("mathutils", types.ModuleType("mathutils"))
    import mh_stumps as st  # noqa: E402


class _Bone:
    def __init__(self, name, head, tail, parent=None):
        self.name, self.head_local, self.tail_local, self.parent = name, head, tail, parent
        self.children_recursive = []
        self.use_deform = True


class _Rig:
    """An upper bone along -z from 0 to -0.3 m and the cut bone below it (from -0.3 to -0.6), a hand under that."""

    def __init__(self):
        up = _Bone("upper", (0, 0, 0), (0, 0, -0.3))
        cut = _Bone("cut", (0, 0, -0.3), (0, 0, -0.6), up)
        hand = _Bone("hand", (0, 0, -0.6), (0, 0, -0.7), cut)
        cut.children_recursive = [hand]
        up.children_recursive = [cut, hand]
        self.data = types.SimpleNamespace(bones={b.name: b for b in (up, cut, hand)})
        self.matrix_world = np.eye(4)


class _CylinderTree:
    """find_nearest on the folded limb: a tube of radius r below the joint (z < -0.3) closed by the flat face at it."""

    def __init__(self, r):
        self.r = r

    def find_nearest(self, p, _far):
        p = np.asarray(p, dtype=float)
        rho = math.hypot(p[0], p[1])
        d = np.array([p[0], p[1], 0.0]) / max(rho, 1e-9)
        if p[2] > -0.3 and rho < self.r:  # nearer the face
            return np.array([p[0], p[1], -0.3]), np.array([0.0, 0.0, -1.0]), 0, abs(p[2] + 0.3)
        z = min(p[2], -0.3)
        return d * self.r + np.array([0.0, 0.0, z]), d, 0, abs(rho - self.r)


def _limb(r, rings=24, cols=32):
    """Skin points of a tube of radius r from z=0 down to z=-0.6, weighted: the upper bone above -0.25, the cut bone
    below -0.35, blended between."""
    pts, w = [], []
    for i in range(rings + 1):
        z = -0.6 * i / rings
        t = min(1.0, max(0.0, (-0.25 - z) / 0.1))
        for j in range(cols):
            a = 2.0 * math.pi * j / cols
            pts.append((r * math.cos(a), r * math.sin(a), z))
            w.append((1.0 - t, t, 0.0))
    return np.array(pts), np.array(w)


@unittest.skipIf(np is None, "needs numpy")
class Stumps(unittest.TestCase):
    def setUp(self):
        # (other tests put their own stand-in in the shared fake module: ours only while these run)
        self.mathutils = sys.modules["mathutils"]
        self.saved = getattr(self.mathutils, "Vector", None)
        self.mathutils.Vector = lambda v: np.asarray(v, dtype=float)

    def tearDown(self):
        self.mathutils.Vector = self.saved

    def _make(self, r):
        rig = _Rig()
        pts, w = _limb(r)
        cut = st._Cut(rig, pts, ["upper", "cut", "hand"], w, "cut")
        return cut, st._stump(cut, "condyle", _CylinderTree(r), 9100)

    def test_folding_flattens_the_cut_bone_at_the_joint(self):
        cut, _ = self._make(0.04)
        f = cut.local(cut.folded)
        below = cut.w_cut > 0.999
        self.assertTrue(np.allclose(f[below, 2], 0.0, atol=1e-9))  # all of the lost bone's skin on the plane
        self.assertEqual(cut.parent, "upper")
        self.assertEqual(cut.gone, {"cut", "hand"})

    def test_wound_covers_the_face_and_collar_hugs_the_skin(self):
        r = 0.04
        cut, (verts, faces, slots, tissue, plane, edge) = self._make(r)
        np.testing.assert_allclose(edge, r + st.EDGE_OUT, atol=0.003)
        wound = sorted({v for fc, s in zip(faces, slots) if s == 0 for v in fc})
        collar = sorted({v for fc, s in zip(faces, slots) if s == 1 for v in fc})
        self.assertTrue((verts[wound, 2] > 0.0).all())  # the wound stands over the face
        back = [v for v in collar if verts[v, 2] < -0.003]
        rho = np.hypot(verts[back, 0], verts[back, 1])
        np.testing.assert_allclose(rho, r + st.LIFT, atol=0.0015)  # the collar a hair off the tube
        self.assertTrue((tissue[:, 1] >= 0.0).all() and (tissue[:, 1] <= 1.0).all())
        np.testing.assert_allclose(plane, verts[:, :2] * 100.0)

    def test_same_topology_for_any_build(self):
        _, a = self._make(0.03)
        _, b = self._make(0.06)
        self.assertEqual(len(a[0]), len(b[0]))
        self.assertEqual(a[1], b[1])
        self.assertEqual(a[2], b[2])

    def _with_flesh(self, r, share):
        """The limb with a wall of flesh beside it on +x, reaching 0.12 m past the joint, `share` of it on the lost bone."""
        rig = _Rig()
        pts, w = _limb(r)
        z = np.repeat(np.linspace(-0.3, -0.42, 13), 9)
        y = np.tile(np.linspace(-0.4 * r, 0.4 * r, 9), 13)
        wall = np.stack([np.full(len(z), 0.9 * r), y, z], axis=1)
        pts = np.concatenate([pts, wall])
        w = np.concatenate([w, np.tile([1.0 - share, share, 0.0], (len(wall), 1))])
        cut = st._Cut(rig, pts, ["upper", "cut", "hand"], w, "cut")
        return st._stump(cut, "condyle", _CylinderTree(r), 9100)[0]

    def test_the_bodys_own_flesh_does_not_push_the_wound_out(self):
        # (a big build's belly or breast beside the joint made the stump a log up to 14 cm long)
        _, plain = self._make(0.06)
        self.assertLess(self._with_flesh(0.06, 0.1)[0, 2], plain[0][0, 2] + 0.005)

    def test_the_wound_leans_to_skin_of_the_limb(self):
        v = self._with_flesh(0.06, 0.5)
        rim = v[1 + (st.NW - 1) * st.NT:1 + st.NW * st.NT]
        high = int(rim[:, 2].argmax())
        low = rim[(high + st.NT // 2) % st.NT, 2]
        self.assertGreater(rim[high, 2], low + 0.03)  # high on the flesh's side, low on the other
        self.assertLess(low, 0.02)

    def test_neck_has_spine_cord_and_windpipe(self):
        ends = st._joint_end("neck", 0.05, 0.05)
        parts = [e[4] for e in ends]
        self.assertEqual(parts, [st.PART_MARROW, st.PART_CARTILAGE, st.PART_HOLE])
        self.assertGreater(ends[2][0], 0.0)   # the windpipe at the front
        self.assertLess(ends[1][0], ends[0][0])  # the cord behind the vertebra


if __name__ == "__main__":
    unittest.main()
