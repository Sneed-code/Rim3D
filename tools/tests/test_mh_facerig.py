"""Tests for MetaHuman's whole face rig on our head (tools/makehuman/mh_facerig.py: assets/mh_facerig,
assets/face_mocap/mh_rig.json and mh_rig_clips.json, the creator.json morphs) and for the face morphs laid on without a
Blender build each (tools/makehuman/linear_morphs.py, mh_creator.make_linear). The bake itself needs a MetaHuman DNA file
(not in Git), so these check its output and the pieces that need none.

Run: python3 -m unittest discover -s tools/tests
"""
import base64
import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

try:
    import numpy as np
except ImportError:  # the CI data job has plain Python: only the checks that need no numpy run there
    np = None

TOOLS = Path(__file__).resolve().parent.parent
REPO = TOOLS.parent
sys.path.insert(0, str(TOOLS / "makehuman"))
sys.path.insert(0, str(TOOLS))

from face_mocap import ARKIT  # noqa: E402

RIG = REPO / "assets" / "mh_facerig"
RIG_JSON = REPO / "assets" / "face_mocap" / "mh_rig.json"
RIG_CLIPS = REPO / "assets" / "face_mocap" / "mh_rig_clips.json"
MH_CLIPS = REPO / "assets" / "face_mocap" / "mh_clips.json"
PREFIX_FILE = {"Face_MR_": "raw_", "Face_MC_": "psd_", "Face_MI_": "mid_", "Face_MX_": "cross_"}


def rig_morphs(rig):
    """Every morph the game drives from mh_rig.json, with its target file stem (as mh_facerig.py names them)."""
    out = {}
    for c in rig["controls"]:
        if c["shape"]:
            out["Face_MR_" + c["name"]] = "raw_" + c["name"]
        if c.get("between"):
            out["Face_MI_" + c["name"]] = "mid_" + c["name"]
    for p in rig["psd"]:
        out[f"Face_MC_{p['n']}"] = f"psd_{p['n']}"
    for c in rig["cross"]:
        out["Face_MX_" + c["name"]] = "cross_" + c["name"]
    return out


class FaceRigFilesTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with open(RIG_JSON, encoding="utf-8") as f:
            cls.rig = json.load(f)

    def test_every_morph_has_its_target_and_nothing_else(self):
        want = set(rig_morphs(self.rig).values())
        have = {p.name[:-len(".target")] for p in RIG.glob("*.target")}
        self.assertEqual(have, want)

    def test_indices(self):
        n = len(self.rig["controls"])
        self.assertGreater(n, 100)
        for curve, pairs in self.rig["arkit"].items():
            self.assertIn(curve, ARKIT)
            for k, v in pairs:
                self.assertTrue(0 <= k < n, curve)
                self.assertTrue(-1.5 <= v <= 1.5, curve)
        self.assertIn("jawOpen", self.rig["arkit"])
        for p in self.rig["psd"]:
            self.assertGreaterEqual(len(p["in"]), 2, p)
            for k, w in p["in"]:
                self.assertTrue(0 <= k < n, p)
                self.assertGreater(w, 0.0, p)
        for c in self.rig["cross"]:
            self.assertTrue(0 <= c["a"] < c["b"] < n, c)
            self.assertEqual(c["name"], self.rig["controls"][c["a"]]["name"] + "_" + self.rig["controls"][c["b"]]["name"])

    def test_names_unique_without_case(self):
        # FName is case-blind: two morphs differing only in case would be one in the game.
        names = list(rig_morphs(self.rig))
        self.assertEqual(len({n.lower() for n in names}), len(names))
        self.assertIn("Face_MR_jawOpen", names)  # the game's probe (FPawnFaceMocapLibrary::HasMetaHumanRig)

    def test_creator_morphs(self):
        spec = json.loads((TOOLS / "makehuman" / "creator.json").read_text(encoding="utf-8"))
        want = rig_morphs(self.rig)
        for base in spec["bases"]:
            have = {k: v for k, v in base["morphs"].items() if k.startswith(tuple(PREFIX_FILE))}
            self.assertEqual(set(have), set(want), base["name"])
            built = 0
            for name, change in have.items():
                self.assertEqual(change["targets"], {"{mhrig}/" + want[name]: 1.0}, name)
                self.assertTrue(set(change) <= {"targets", "linear"}, name)
                built += not change.get("linear")
            # Only the morphs that move the teeth or tongue are built in Blender.
            self.assertLess(built, 30, base["name"])
            self.assertFalse(have["Face_MR_jawOpen"].get("linear"))
            self.assertTrue(have["Face_MR_mouthLipsPressL"].get("linear"))

    def test_rig_clips_match_mh_clips(self):
        rig_clips = json.loads(RIG_CLIPS.read_text(encoding="utf-8"))
        mh = {c["name"]: c for c in json.loads(MH_CLIPS.read_text(encoding="utf-8"))["clips"]}
        n = len(self.rig["controls"])
        self.assertEqual(rig_clips["controls"], n)
        self.assertEqual(len(rig_clips["clips"]), len(mh))
        for clip in rig_clips["clips"]:
            self.assertIn(clip["name"], mh)
            self.assertEqual(clip["frames"], mh[clip["name"]]["frames"])
            self.assertEqual(len(base64.b64decode(clip["data"])), clip["frames"] * n, clip["name"])


@unittest.skipIf(np is None, "needs numpy")
class FaceRigTargetTests(unittest.TestCase):
    def test_targets_are_sane(self):
        import linear_morphs
        for path in sorted(RIG.glob("*.target"))[::7]:
            d = linear_morphs.read_target(path)
            move = np.linalg.norm(d, axis=1).max()
            self.assertGreater(move, 0.0, path.name)
            self.assertLess(move, 0.5, path.name)  # decimetres: nothing moves 5 cm


@unittest.skipIf(np is None, "needs numpy")
class LinearMorphTests(unittest.TestCase):
    """A made-up build: a body that is base points 0..n-1 one to one (like the anatomy proxy), a part fitted by
    barycentric weights on three base points (like the eyebrows), teeth that are fitted otherwise, and procedural
    jewellery that jumps about; the map is learnt from training builds and laid on a target it never saw."""

    def make(self, rng, n=400):
        import linear_morphs as lm
        self.lm = lm
        T = lm.TO_BUILD
        self.n = n
        # Each part point sits on three neighbouring base points, as a fitted part does on the face.
        start = rng.integers(0, n - 3, size=60)
        self.part_refs = np.stack([start, start + 1, start + 2], axis=1)
        w = rng.random((60, 3)) + 0.1
        self.part_w = w / w.sum(axis=1, keepdims=True)
        self.rest = {"Human.test_body": rng.normal(size=(n, 3)), "Human.brows": rng.normal(size=(60, 3)),
                     "Human.teeth_base": rng.normal(size=(30, 3)), "Jewel_Nose": rng.normal(size=(8, 3))}

        def build(delta):
            d = delta[:n] @ T.T
            return {"Human.test_body": self.rest["Human.test_body"] + d,
                    "Human.brows": self.rest["Human.brows"] + np.einsum("vr,vrc->vc", self.part_w, d[self.part_refs]),
                    "Human.teeth_base": self.rest["Human.teeth_base"] + rng.normal(size=(30, 3)) * 1e-3,
                    "Jewel_Nose": self.rest["Jewel_Nose"] + rng.normal(size=(8, 3)) * 1e-2}
        self.build = build

    def target(self, rng, n):
        # A smooth-ish face target: a few bumps, so like real targets nearby points move alike but not the same.
        d = np.zeros((self.lm.BASE_VERTS, 3))
        for _ in range(4):
            c = rng.integers(0, n)
            span = np.exp(-((np.arange(n) - c) / 15.0) ** 2)
            d[:n] += span[:, None] * rng.normal(size=3) * 0.05
        return d

    def test_learnt_map_lays_new_targets_on(self):
        rng = np.random.default_rng(7)
        self.make(rng)
        with tempfile.TemporaryDirectory() as tmp:
            def save(name, meshes):
                path = os.path.join(tmp, name + ".npz")
                np.savez(path, **{k: v.astype(np.float32).reshape(-1) for k, v in meshes.items()})
                return path
            plain = save("_base", self.rest)
            training = []
            for i in range(60):
                d = self.target(rng, self.n)
                training.append((save(f"t{i}", self.build(d)), d))
            lmap = self.lm.LinearMap(log=lambda *a: None).fit(plain, training)
            self.assertEqual(lmap.models["Human.test_body"][0], "sum")
            self.assertEqual(lmap.models["Human.brows"][0], "sum")
            self.assertEqual(lmap.models["Human.teeth_base"][0], "still")
            self.assertEqual(lmap.models["Jewel_Nose"][0], "follow")
            fresh = self.target(rng, self.n)
            want = self.build(fresh)
            got = np.load(lmap.apply(fresh, os.path.join(tmp, "new.npz")))
            for mesh in ("Human.test_body", "Human.brows"):
                miss = np.abs(got[mesh].reshape(-1, 3) - want[mesh]).max()
                self.assertLess(miss, 1e-4, mesh)
            self.assertTrue(np.allclose(got["Human.teeth_base"].reshape(-1, 3), self.rest["Human.teeth_base"], atol=1e-6))

    def test_too_few_builds_refused(self):
        rng = np.random.default_rng(1)
        self.make(rng)
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "_base.npz")
            np.savez(path, **{k: v.astype(np.float32).reshape(-1) for k, v in self.rest.items()})
            with self.assertRaises(ValueError):
                self.lm.LinearMap(log=lambda *a: None).fit(path, [])

    def test_nnls(self):
        import linear_morphs as lm
        rng = np.random.default_rng(3)
        for _ in range(20):
            A = rng.normal(size=(40, 6))
            x = np.abs(rng.normal(size=6)) * (rng.random(6) > 0.4)
            got = lm.nnls(A, A @ x)
            self.assertTrue((got >= 0).all())
            self.assertLess(np.abs(A @ got - A @ x).max(), 1e-8)


@unittest.skipIf(np is None, "needs numpy")
class CreatorLinearTests(unittest.TestCase):
    def test_falls_back_to_blender_builds(self):
        import mh_creator
        ran = []
        old = mh_creator.run_many
        mh_creator.run_many = lambda items: ran.extend(items)
        try:
            base = {"morphs": {"Face_MR_x": {"targets": {"{mhrig}/raw_mouthLipsPressL": 1.0}, "linear": True}}}
            with tempfile.TemporaryDirectory() as tmp:
                linear = [({"dump_vertices": os.path.join(tmp, "Face_MR_x.npz")}, tmp, "Face_MR_x")]
                mh_creator.make_linear(base, linear, {}, os.path.join(tmp, "missing.npz"))
        finally:
            mh_creator.run_many = old
        self.assertEqual([label for _cfg, _work, label in ran], ["Face_MR_x"])

    def test_single_target(self):
        import mh_creator
        self.assertIsNotNone(mh_creator.single_target({"targets": {"{mhrig}/raw_jawOpen": 1.0}}))
        self.assertIsNotNone(mh_creator.single_target({"targets": {"{mhfaces}/jawOpen": 1.0}}))
        self.assertIsNone(mh_creator.single_target({"targets": {"{mhfaces}/jawOpen": 1.0, "{mhfaces}/jawLeft": 1.0}}))
        self.assertIsNone(mh_creator.single_target({"targets": {"{mhfaces}/jawOpen": 1.0}, "macro": {}}))


if __name__ == "__main__":
    unittest.main()
