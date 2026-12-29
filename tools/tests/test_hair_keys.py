"""Tests for tools/makehuman/hair_keys.py (which hair styles grow again) and, where Blender is installed, for
grow_hair_cached.py end to end on a small test body."""

import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "makehuman"))
sys.path.insert(0, str(ROOT / "tools"))
import hair_keys  # noqa: E402
import update  # noqa: E402


def undercoat(style):
    return None if style.get("no_under") else dict(style)


class Keys(unittest.TestCase):
    def key(self, **kw):
        args = dict(name="Bob", style={"count": 100}, geometry="g", code="c", hat={"gap": 1}, no_hats=False, still=set(),
                    seed=7, count_scale=1.0, mh_files={})
        args.update(kw)
        return hair_keys.style_key(**args)

    def test_every_input_changes_the_key(self):
        base = self.key()
        for change in (dict(style={"count": 101}), dict(geometry="g2"), dict(code="c2"), dict(hat={"gap": 2}),
                       dict(still={"Bob"}), dict(seed=8), dict(count_scale=0.5), dict(mh_files={"Bob.strands": "x"})):
            self.assertNotEqual(base, self.key(**change), change)
        self.assertEqual(base, self.key())

    def test_geometry_key_follows_the_body(self):
        try:
            import numpy as np
        except ImportError:
            self.skipTest("numpy not installed (Blender has its own)")
        v = np.zeros((4, 3))
        t = [[0, 1, 2]]
        a = hair_keys.geometry_key(v, t, [0, 0, 1], [0, 0, 0.9], {}, None, None)
        self.assertEqual(a, hair_keys.geometry_key(v + 1e-9, t, [0, 0, 1], [0, 0, 0.9], {}, None, None))  # read noise
        self.assertNotEqual(a, hair_keys.geometry_key(v + 1e-3, t, [0, 0, 1], [0, 0, 0.9], {}, None, None))
        self.assertNotEqual(a, hair_keys.geometry_key(v, t, [0, 0, 1], [0, 0, 0.9], {}, None, (np.zeros(3), 1.7)))

    def test_jobs_of(self):
        self.assertEqual(hair_keys.jobs_of("Bob", {}, {"gap": 1}, False, set(), undercoat), ["Bob", "BobHat", "BobUnder"])
        self.assertEqual(hair_keys.jobs_of("Bob", {"no_hat": True, "no_under": True}, {"gap": 1}, False, set(), undercoat), ["Bob"])
        self.assertEqual(hair_keys.jobs_of("Fade", {"metahuman": "x"}, None, False, {"Fade"}, undercoat), ["Fade"])
        self.assertEqual(hair_keys.jobs_of("Long", {"metahuman": "x"}, None, False, set(), undercoat), ["Long", "LongUnder"])

    def test_stale(self):
        with tempfile.TemporaryDirectory() as d:
            for f in ("A", "AHat", "B"):
                Path(d, f + ".abc").write_text("x")
            jobs = {"A": ["A", "AHat"], "B": ["B"], "C": ["C"]}
            now = {"A": "1", "B": "2", "C": "3"}
            manifest = {"A": {}, "AHat": {}, "B": {}, "C": {}}
            self.assertEqual(hair_keys.stale(["A", "B", "C"], now, {"A": "1", "B": "old", "C": "3"}, d, manifest, jobs), ["B", "C"])
            del manifest["AHat"]
            self.assertEqual(hair_keys.stale(["A"], now, {"A": "1"}, d, manifest, jobs), ["A"])  # entry missing

    def test_prune(self):
        with tempfile.TemporaryDirectory() as d:
            for f in ("A", "Old"):
                Path(d, f + ".abc").write_text("x")
            m = Path(d, "grooms.json")
            m.write_text(json.dumps({"styles": {"A": {"file": "A.abc"}, "Old": {"file": "Old.abc"}}}))
            self.assertEqual(hair_keys.prune(d, str(m), {"A"}), ["Old"])
            self.assertFalse(Path(d, "Old.abc").exists())
            self.assertEqual(list(json.loads(m.read_text())["styles"]), ["A"])

    def test_legacy_print_is_the_old_steps_fingerprint(self):
        old = dict(name="hair-grow", **hair_keys.LEGACY_STEP)
        blobs = update.git_blobs(sorted(set(old["inputs"])), ROOT)
        if blobs.get("tools/makehuman/grow_hair.py") == hair_keys.LEGACY_BLOBS["tools/makehuman/grow_hair.py"]:
            self.assertEqual(update.fingerprint(old, ROOT), hair_keys.legacy_fingerprint(lambda p: update.git_blobs(p, ROOT)))
        self.assertTrue(set(hair_keys.LEGACY_STEP["inputs"]) <= set(
            next(s for s in update.load_steps() if s["name"] == "hair-grow")["inputs"]))

    def test_adopt(self):
        with tempfile.TemporaryDirectory() as d:
            body = Path(d, "body.fbx")
            body.write_text("b")
            time.sleep(0.01)
            Path(d, "grooms.json").write_text("{}")
            stamps = Path(d, "stamps.json")
            stamps.write_text(json.dumps({"hair-grow": {"done": "fp"}}))
            self.assertTrue(hair_keys.may_adopt(d, str(stamps), "fp", [str(body)]))
            self.assertFalse(hair_keys.may_adopt(d, str(stamps), "other", [str(body)]))
            os.utime(body, (time.time() + 60, time.time() + 60))  # body made after the hair
            self.assertFalse(hair_keys.may_adopt(d, str(stamps), "fp", [str(body)]))
            # the body came back from the art cache with its first build's time: the stamps show the hair after it
            hair = {"done": "fp", "when": "2026-12-22 14:00"}
            body_stamp = {"done": "b", "when": "2026-12-22 13:40"}
            stamps.write_text(json.dumps({"hair-grow": hair, "creator-bodies": body_stamp, "metahuman-hair-export": body_stamp}))
            self.assertTrue(hair_keys.may_adopt(d, str(stamps), "fp", [str(body)]))
            stamps.write_text(json.dumps({"hair-grow": hair, "creator-bodies": dict(body_stamp, when="2026-12-22 14:05"),
                                          "metahuman-hair-export": body_stamp}))  # body built again after the hair
            self.assertFalse(hair_keys.may_adopt(d, str(stamps), "fp", [str(body)]))
            stamps.write_text(json.dumps({"hair-grow": hair, "creator-bodies": body_stamp}))  # a step never stamped
            self.assertFalse(hair_keys.may_adopt(d, str(stamps), "fp", [str(body)]))
            os.utime(body, (0, 0))
            Path(d, hair_keys.KEYS_FILE).write_text("{}")  # keys already here: nothing to adopt
            self.assertFalse(hair_keys.may_adopt(d, str(stamps), "fp", [str(body)]))

    def test_art_step_uses_the_cached_grower(self):
        step = next(s for s in update.load_steps() if s["name"] == "hair-grow")
        self.assertTrue(all("tools/makehuman/grow_hair_cached.py" in c["blender"] for c in step["run"]))
        for f in ("tools/makehuman/grow_hair_cached.py", "tools/makehuman/hair_keys.py", "tools/makehuman/grow_hair.py"):
            self.assertIn(f, step["inputs"])


BODY_SCRIPT = """
import bpy
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.mesh.primitive_uv_sphere_add(radius=0.1, location=(0, 0, 1.65), segments=48, ring_count=32)
bpy.ops.mesh.primitive_cylinder_add(radius=0.05, depth=0.15, location=(0, 0, 1.5))
bpy.ops.mesh.primitive_cylinder_add(radius=0.17, depth=0.7, location=(0, 0, 1.1))
bpy.ops.object.select_all(action='SELECT')
bpy.context.view_layer.objects.active = bpy.context.selected_objects[0]
bpy.ops.object.join()
bpy.ops.wm.obj_export(filepath=r"{path}", forward_axis="Y", up_axis="Z", export_materials=False)
"""


@unittest.skipUnless(shutil.which("blender"), "needs Blender")
class CachedGrowEndToEnd(unittest.TestCase):
    """Two small styles on a test body: grown once, then only what changed."""

    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.tmp, True)
        script = self.tmp / "body.py"
        script.write_text(BODY_SCRIPT.format(path=self.tmp / "body.obj"))
        subprocess.run(["blender", "-b", "--factory-startup", "--python", str(script)], capture_output=True, check=True)
        cfg = json.loads((ROOT / "tools" / "makehuman" / "hair_styles.json").read_text())
        self.cfg = self.tmp / "cfg.json"
        self.cfg.write_text(json.dumps({"styles": {k: cfg["styles"][k] for k in ("Short", "Bob")}, "hat": cfg["hat"]}))
        (self.tmp / "joints.json").write_text(json.dumps({"head": [0, 0, 1.6], "neck": [0, 0, 1.47]}))
        (self.tmp / "nomh.json").write_text("{}")
        self.out = self.tmp / "out"

    def grow(self):
        r = subprocess.run(["blender", "-b", "-noaudio", "--python", str(ROOT / "tools/makehuman/grow_hair_cached.py"), "--",
                            str(self.tmp / "body.obj"), str(self.out), "--joints", str(self.tmp / "joints.json"),
                            "--config", str(self.cfg), "--metahuman", str(self.tmp / "nomh.json"), "--own", "", "--count-scale", "0.02"],
                           capture_output=True, text=True, cwd=ROOT)
        line = next((l for l in r.stdout.splitlines() if "styles to grow" in l), "")
        self.assertIn("[grow_hair_cached] done", r.stdout, r.stdout[-3000:] + r.stderr[-2000:])
        return line.rsplit(": ", 1)[-1]

    def times(self):
        return {p.name: p.stat().st_mtime_ns for p in self.out.glob("*.abc")}

    def test_only_what_changed_grows(self):
        self.assertEqual(self.grow(), "Short,Bob")
        before = self.times()
        self.assertEqual(self.grow(), "none")
        self.assertEqual(self.times(), before)
        cfg = json.loads(self.cfg.read_text())
        cfg["styles"]["Bob"]["count"] += 1000
        self.cfg.write_text(json.dumps(cfg))
        self.assertEqual(self.grow(), "Bob")
        after = self.times()
        self.assertEqual(after["Short.abc"], before["Short.abc"])
        self.assertNotEqual(after["Bob.abc"], before["Bob.abc"])
        (self.out / "ShortHat.abc").unlink()
        self.assertEqual(self.grow(), "Short")
        del cfg["styles"]["Short"]
        self.cfg.write_text(json.dumps(cfg))
        self.assertEqual(self.grow(), "none")
        self.assertFalse((self.out / "Short.abc").exists())
        self.assertEqual(sorted(json.loads((self.out / "grooms.json").read_text())["styles"]), ["Bob", "BobHat", "BobUnder"])


if __name__ == "__main__":
    unittest.main()
