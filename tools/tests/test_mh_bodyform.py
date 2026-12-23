"""Tests for the MetaHuman body form (tools/makehuman/mh_bodyform.py). The real body types are the engine's DNA files (not
in Git), so these use a made-up skeleton and body.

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

JOINTS = {
    "root": (0, 0, 0), "pelvis": (0, 0, 95), "spine_01": (0, 0, 100), "spine_02": (0, 0, 110), "spine_03": (0, 0, 120),
    "neck_01": (0, 0, 145), "head": (0, 0, 155),
    "clavicle_l": (3, 0, 140), "upperarm_l": (18, 0, 140), "lowerarm_l": (30, 0, 118), "hand_l": (40, 0, 96),
    "clavicle_r": (-3, 0, 140), "upperarm_r": (-18, 0, 140), "lowerarm_r": (-30, 0, 118), "hand_r": (-40, 0, 96),
    "thigh_l": (9, 0, 90), "calf_l": (11, 0, 48), "foot_l": (12, 0, 8), "ball_l": (12, -12, 2),
    "thigh_r": (-9, 0, 90), "calf_r": (-11, 0, 48), "foot_r": (-12, 0, 8), "ball_r": (-12, -12, 2),
}
PARENT = {"pelvis": "root", "spine_01": "pelvis", "spine_02": "spine_01", "spine_03": "spine_02", "neck_01": "spine_03",
          "head": "neck_01", "thigh_l": "pelvis", "thigh_r": "pelvis"}
for _s in "lr":
    PARENT.update({f"clavicle_{_s}": "spine_03", f"upperarm_{_s}": f"clavicle_{_s}", f"lowerarm_{_s}": f"upperarm_{_s}",
                   f"hand_{_s}": f"lowerarm_{_s}", f"calf_{_s}": f"thigh_{_s}", f"foot_{_s}": f"calf_{_s}",
                   f"ball_{_s}": f"foot_{_s}"})


def made_up_body(rng, n=400):
    names = list(JOINTS)
    J = np.array([JOINTS[k] for k in names], float)
    parent = np.array([names.index(PARENT.get(k, "root")) for k in names], np.int32)
    # points near each bone's middle, all weight on that bone
    pts, idx = [], []
    for j, k in enumerate(names):
        if k in PARENT and names.index(PARENT[k]) != 0:
            p = names.index(PARENT[k])
            mid = (J[j] + J[p]) / 2
            pts.append(mid + rng.normal(scale=2.0, size=(n // len(names) + 1, 3)))
            idx += [p] * len(pts[-1])
    pos = np.concatenate(pts)
    skin_idx = np.zeros((len(pos), 8), np.int32)
    skin_idx[:, 0] = idx
    skin_w = np.zeros((len(pos), 8), np.float32)
    skin_w[:, 0] = 1.0
    return dict(pos=pos.astype(np.float32), tris=np.zeros((0, 3), np.int32), skin_idx=skin_idx, skin_w=skin_w,
                joints=np.array(names), joint_pos=J, parent=parent)


@unittest.skipIf(np is None, "needs numpy")
class BodyFormTest(unittest.TestCase):
    def test_bone_ends(self):
        import mh_bodyform as B
        self.assertEqual(B._next_of("upperarm_l"), "lowerarm_l")
        self.assertEqual(B._next_of("index_02_r"), "index_03_r")
        self.assertEqual(B._next_of("spine_03"), "neck_01")
        self.assertIsNone(B._next_of("head"))

    def test_turn(self):
        import mh_bodyform as B
        u, v = np.array([1.0, 2.0, 0.5]), np.array([-0.3, 0.2, 1.0])
        R = B._rot_between(u, v)
        self.assertTrue(np.allclose(R @ (u / np.linalg.norm(u)), v / np.linalg.norm(v)))
        self.assertTrue(np.allclose(R @ R.T, np.eye(3)))

    def test_same_skeleton_moves_nothing(self):
        """A body already on our skeleton (turned, scaled and moved as a whole) comes back exactly where it is."""
        import mh_bodyform as B
        body = made_up_body(np.random.default_rng(1))
        a = np.radians(20)
        R = np.array([[np.cos(a), -np.sin(a), 0], [np.sin(a), np.cos(a), 0], [0, 0, 1]])
        ours = {k: 1.1 * (R @ np.array(v, float)) + np.array([5.0, -3.0, 2.0]) for k, v in JOINTS.items()}
        P = B.retarget(body, ours, log=lambda *a: None)
        want = (1.1 * (R @ body["pos"].astype(float).T)).T + np.array([5.0, -3.0, 2.0])
        self.assertLess(np.abs(P - want).max(), 1e-6)

    def test_arm_follows_our_arm(self):
        """Our arm hangs lower: the body's forearm points come round with it and keep their distance from the bone."""
        import mh_bodyform as B
        body = made_up_body(np.random.default_rng(2))
        ours = {k: np.array(v, float) for k, v in JOINTS.items()}
        ours["hand_l"] = ours["lowerarm_l"] + np.array([3.0, 0.0, -23.0])  # bent further down, longer
        P = B.retarget(body, ours, log=lambda *a: None)
        names = [str(n) for n in body["joints"]]
        sel = body["skin_idx"][:, 0] == names.index("lowerarm_l")
        J = body["joint_pos"]
        a0, b0 = J[names.index("lowerarm_l")], J[names.index("hand_l")]
        a1, b1 = ours["lowerarm_l"], ours["hand_l"]

        def dist(X, a, b):
            d = (b - a) / np.linalg.norm(b - a)
            r = X - a
            return np.linalg.norm(r - np.outer(r @ d, d), axis=1), (r @ d) / np.linalg.norm(b - a)
        d0, t0 = dist(body["pos"][sel].astype(float), a0, b0)
        d1, t1 = dist(P[sel], a1, b1)
        self.assertLess(np.abs(d0 - d1).max(), 1e-6)   # same thickness
        self.assertLess(np.abs(t0 - t1).max(), 1e-6)   # same place along the (longer) bone

    def test_smooth_keeps_fixed(self):
        import mh_bodyform as B
        edges = np.array([[0, 1], [1, 2], [2, 3]])
        f = np.array([[0.0], [0.0], [4.0], [0.0]])
        out = B.smooth(f, edges, 4, 3, keep=np.array([True, False, False, False]))
        self.assertEqual(out[0, 0], 0.0)
        self.assertGreater(out[1, 0], 0.0)
        self.assertLess(out[2, 0], 4.0)


if __name__ == "__main__":
    unittest.main()
