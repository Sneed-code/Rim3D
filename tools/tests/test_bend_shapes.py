"""Garment bend shapes (tools/makehuman/mh_bend_shapes.py) without Blender: the pose features and morph weights, that
they match the game's copy in GarmentBends.h, and the outward-only fix on a flat patch of skin."""
import os
import re
import sys
import unittest

try:
    import numpy as np
except ImportError:
    np = None

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(HERE, "..", "makehuman"))
HEADER = os.path.join(REPO, "game", "Plugins", "ColonySim", "Source", "ColonySim", "Public", "ColonySim", "GarmentBends.h")
mbs = None
if np is not None:
    import mh_bend_shapes as mbs  # noqa: E402

# The CreatorFemale rig's rest joints (cm; as GarmentBendsTests.cpp).
REST = {
    "pelvis": (0.0, -2.17, 80.8), "neck_01": (0.0, 0.1, 131.5), "spine_03": (0.0, -1.09, 102.56),
    "thigh_l": (9.4, -1.64, 79.6), "thigh_r": (-9.4, -1.64, 79.6), "calf_l": (13.27, -4.69, 45.15),
    "calf_r": (-13.27, -4.69, 45.15), "foot_l": (16.16, -2.71, 6.68), "foot_r": (-16.16, -2.71, 6.68),
    "ball_l": (16.82, -13.33, 1.06), "upperarm_l": (15.37, -2.05, 123.13), "upperarm_r": (-15.37, -2.05, 123.13),
    "lowerarm_l": (30.8, -2.42, 106.3), "lowerarm_r": (-30.8, -2.42, 106.3), "hand_l": (41.54, -15.51, 94.53),
    "hand_r": (-41.54, -15.51, 94.53),
}


def rest():
    return {k: np.array(v, dtype=np.float64) for k, v in REST.items()}


def aim_arm(pos, frame, d):
    side, fwd, up = frame
    d = np.array(d) / np.linalg.norm(d)
    world = d[0] * side + d[1] * fwd + d[2] * up
    out = dict(pos)
    old = out["lowerarm_l"] - out["upperarm_l"]
    moved = out["upperarm_l"] + world * np.linalg.norm(old)
    out["hand_l"] = out["hand_l"] + moved - out["lowerarm_l"]
    out["lowerarm_l"] = moved
    return out


@unittest.skipIf(np is None, "needs numpy")
class BendWeights(unittest.TestCase):
    def test_rest_has_no_bends(self):
        f = mbs.features(rest(), rest())
        self.assertTrue(all(abs(w) < 1e-9 for w in mbs.bend_weights(f, f).values()))
        self.assertEqual(len(mbs.morph_names()), 26)

    def test_examples_are_exact(self):
        r = rest()
        frame = mbs.rest_frame(r)
        self.assertLess(frame[1][1], -0.9)  # forward is -y (the toes)
        rf = mbs.features(r, r)
        for name, d in mbs.ARM_EXAMPLES:
            w = mbs.bend_weights(mbs.features(aim_arm(r, frame, d), r), rf)
            self.assertAlmostEqual(w["Bend_%s_l" % name], 1.0, places=4)
            self.assertAlmostEqual(sum(w[n] for n in w if n.endswith("_r")), 0.0, places=6)

    def test_mirrored_axes_agree(self):
        r = rest()
        frame = mbs.rest_frame(r)
        posed = aim_arm(r, frame, (0.6, 0.4, -0.3))
        plain = mbs.bend_weights(mbs.features(posed, r), mbs.features(r, r))
        flip = np.array([1.0, -1.0, 1.0])
        mr = {k: v * flip for k, v in r.items()}
        mp = {k: v * flip for k, v in posed.items()}
        mirrored = mbs.bend_weights(mbs.features(mp, mr), mbs.features(mr, mr))
        for k in plain:
            self.assertAlmostEqual(plain[k], mirrored[k], places=5)

    def test_header_matches(self):
        text = open(HEADER, encoding="utf-8").read()
        found = {m.group(1): tuple(float(x) for x in m.groups()[1:])
                 for m in re.finditer(r'\{"(\w+)",\s*([-\d.]+)f,\s*([-\d.]+)f,\s*([-\d.]+)f\}', text)}
        for name, d in mbs.ARM_EXAMPLES + mbs.LEG_EXAMPLES:
            self.assertIn(name, found)
            np.testing.assert_allclose(found[name], d)
        self.assertEqual(len(found), len(mbs.ARM_EXAMPLES) + len(mbs.LEG_EXAMPLES))
        self.assertIn("kElbowBend = %.1ff" % mbs.ELBOW_BEND, text)
        self.assertIn("kKneeBend = %.1ff" % mbs.KNEE_BEND, text)
        self.assertIn("kShepardPower = %.1ff" % mbs.SHEPARD_POWER, text)


if __name__ == "__main__":
    unittest.main()
