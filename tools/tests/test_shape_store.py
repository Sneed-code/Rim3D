"""Tests for tools/makehuman/shape_store.py: which shapes of the body, clothes and stump steps are used again, and that
everything they were made from counts (docs/setup/shape-store.md)."""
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
import shape_store as store  # noqa: E402

try:
    import numpy as np
except ImportError:
    np = None

CODE = '''"""What it is."""
from other import used, unused
SIZE = 3
OTHER = {"a": 1}

def ran(x):
    """Says so."""
    return helper(x) * SIZE

def helper(x):
    return used(x)

def maybe(x):
    return x

def quiet(x):
    return 1

class Thing:
    def go(self):
        return maybe
    def stay(self):
        return 2
'''


class Code(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.dir)
        self.ran = {"a.py": ["<module>", "ran", "helper", "Thing", "Thing.go"]}
        self.old = self.key(CODE)

    def key(self, text, stops=None):
        Path(self.dir, "a.py").write_text(text)
        return store.code_keys(self.ran, stops or {}, self.dir)["a.py"]

    def same(self, a, b):
        self.assertIn(a, CODE)
        self.assertEqual(self.old, self.key(CODE.replace(a, b, 1)), b)

    def other(self, a, b):
        self.assertIn(a, CODE)
        self.assertNotEqual(self.old, self.key(CODE.replace(a, b, 1)), b)

    def test_what_never_ran_does_not_count(self):
        self.same("return 1", "return 7")
        self.same("    return x\n", "    return x + 1\n")       # named by running code, but it didn't run
        self.same("return 2", "return 5")
        self.same("def quiet", "def another():\n    pass\n\ndef quiet")
        self.same('"a": 1', '"a": 2')                            # a table nothing that ran asks for
        self.same("used, unused", "used, unused, more")
        self.same("Says so.", "Says it better.")
        self.same("def ran", "# a remark\ndef ran")

    def test_everything_that_ran_counts(self):
        self.other("helper(x) * SIZE", "helper(x) + SIZE")
        self.other("return used(x)", "return used(x + 1)")
        self.other("SIZE = 3", "SIZE = 4")
        self.other("return maybe", "return None")
        self.other("from other", "from another")
        self.other("def quiet", "print(SIZE)\n\ndef quiet")     # a line of the file itself
        self.other("def quiet", "def used(x):\n    return 0\n\ndef quiet")     # takes the place of something used
        self.other("def quiet", "def helper(x):\n    return 0\n\ndef quiet")
        self.other("    def stay", "    def __eq__(self, o):\n        return True\n    def stay")     # called without its name
        self.assertIsNone(self.key("def (:"))

    def test_names_put_together_while_running(self):
        text = CODE.replace("return helper(x) * SIZE", "return globals()['go_' + x]")
        old = self.key(text)
        self.assertEqual(old, self.key(text.replace("return 1", "return 7")))
        self.assertNotEqual(old, self.key(text.replace("def quiet", "def go_x():\n    pass\n\ndef quiet")))
        self.assertNotEqual(old, self.key(text.replace('"a": 1', '"a": 2')))

    def test_a_script_counts_up_to_where_it_stopped(self):
        text = "import sys\ntry:\n    a = f(1)\n    if a:\n        sys.exit(0)\n    b = f(2)\nexcept Exception:\n    pass\nc = 3\n"
        Path(self.dir, "a.py").write_text(text)
        self.ran = {"a.py": ["<module>"]}
        mark = store.stop_mark(os.path.join(self.dir, "a.py"), 5)
        old = self.key(text, {"a.py": mark})
        self.assertEqual(old, self.key(text.replace("f(2)", "g(2)"), {"a.py": mark}))
        self.assertEqual(old, self.key("# more\n" + text, {"a.py": mark}))
        self.assertNotEqual(old, self.key(text.replace("f(1)", "f(3)"), {"a.py": mark}))
        self.assertNotEqual(old, self.key(text.replace("    a =", "    z = 1\n    a ="), {"a.py": mark}))
        self.assertIsNone(self.key(text.replace("if a:", "if b:"), {"a.py": mark}))     # it may not stop there any more


@unittest.skipIf(np is None, "numpy not installed (Blender has its own)")
class Kept(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.dir)
        self.work = os.path.join(self.dir, "work")
        os.makedirs(self.work)
        self.input = os.path.join(self.dir, "orc.target")
        Path(self.input).write_text("1")
        self.settings = {"out": "x", "targets": {"orc": 1.0}, "builds": {"Massive": 1}, "pubic": os.path.join(self.work, "l.json")}
        self.points = {"Body": np.arange(3000, dtype=np.float32), "Hat": np.ones(30, dtype=np.float32)}

    def record(self):
        names = store.Names(self.work)
        ran = {"tools/makehuman/skin_micro.py": ["<module>"]}
        return {"cfg": {"targets": names.sha(self.settings["targets"]), "pubic": names.sha(self.settings["pubic"]), "tail": None},
                "whole": "", "files": {names.of(self.input): store.file_sha(self.input)},
                "there": {"isfile " + names.of(os.path.join(self.dir, "more.target")): False},
                "lists": {names.of(self.work + "2"): store.list_sha(self.work + "2")}, "ran": ran, "stops": {}, "images": {},
                "made": store.code_keys(ran, {}), "env": store.env_keys(ran, names)}

    def store(self):
        return store.Store("bodies", "Woman", sys.executable, folder=os.path.join(self.dir, "store"))

    def save(self, label="Orc", points=None, extra=None):
        dump = os.path.join(self.work, label + ".npz")
        np.savez(dump, **(points or self.points))
        Path(self.work, label + ".rec.json").write_text(json.dumps(self.record()))
        Path(self.work, label + ".read.json").write_text('["a"]')
        self.store().keep(label, self.work, dump, extra)

    def take(self, label="Orc", settings=None, work=None, extra=None):
        work = work or os.path.join(self.dir, "elsewhere")
        os.makedirs(work, exist_ok=True)
        dump = os.path.join(work, label + ".npz")
        if os.path.exists(dump):
            os.remove(dump)
        s = self.store()
        if not s.take(label, settings or dict(self.settings, pubic=os.path.join(work, "l.json")), work, dump, extra):
            self.assertFalse(os.path.exists(dump))
            self.why = s.why[label]
            return None
        with np.load(dump) as z:
            return {k: z[k] for k in z.files}

    def equal(self, got, points):
        self.assertIsNotNone(got, getattr(self, "why", ""))
        self.assertEqual(list(got), list(points))
        for k in points:
            self.assertEqual(got[k].tobytes(), points[k].tobytes())

    def test_used_again_while_nothing_changed(self):
        self.assertIsNone(self.take())
        self.save()
        self.equal(self.take(), self.points)
        # A setting the run never asked for: a race more in the list of builds.
        self.equal(self.take(settings=dict(self.settings, builds={"Massive": 2}, pubic=os.path.join(self.dir, "elsewhere", "l.json"))), self.points)

    def test_anything_it_was_made_from_counts(self):
        self.save()
        here = dict(self.settings, pubic=os.path.join(self.dir, "elsewhere", "l.json"))
        self.assertIsNone(self.take(settings=dict(here, targets={"orc": 0.9})))
        self.assertIsNone(self.take(settings=dict(here, tail=1)))       # it asked for a tail and there was none
        more = Path(self.dir, "more.target")
        more.write_text("")
        self.assertIsNone(self.take())                                  # a file it looked for is there now
        more.unlink()
        self.assertIsNotNone(self.take())
        os.makedirs(self.work + "2")
        self.assertIsNone(self.take())
        os.rmdir(self.work + "2")
        Path(self.input).write_text("2")
        self.assertIsNone(self.take())
        self.assertIn("orc.target", self.why)
        os.remove(self.input)
        self.assertIsNone(self.take())

    def test_another_blender_builds_again(self):
        self.save()
        old, store.VERSION = store.VERSION, 999
        try:
            self.assertIsNone(self.take())
        finally:
            store.VERSION = old

    def test_differences_are_kept_exactly(self):
        self.save("First")
        moved = {k: v.copy() for k, v in self.points.items()}
        moved["Body"][5:20] += 0.1
        moved["Body"][7] = -0.0
        self.save("Small", moved)
        far = {"Body": self.points["Body"] * 1.5, "Hat": np.ones(33, dtype=np.float32), "New": np.zeros(3, dtype=np.float32)}
        self.save("Big", far)
        self.equal(self.take("Small"), moved)
        self.equal(self.take("Big"), far)

    def test_a_damaged_or_missing_answer_is_built_again(self):
        for spoil in (lambda p: p.unlink(), lambda p: p.write_bytes(p.read_bytes()[:-4] + b"abcd"), lambda p: p.write_bytes(b"")):
            self.save()
            for p in Path(self.dir, "store", "points").rglob("*.npy"):
                spoil(p)
            self.assertIsNone(self.take())
            shutil.rmtree(os.path.join(self.dir, "store"))

    def test_the_second_file_comes_along(self):
        extra = os.path.join(self.work, "layout.json")
        Path(extra).write_text("hairs")
        self.save(extra=extra)
        again = os.path.join(self.dir, "elsewhere", "layout.json")
        self.equal(self.take(extra=again), self.points)
        self.assertEqual(Path(again).read_text(), "hairs")

    def test_old_answers_go_and_used_points_stay(self):
        self.save("Used")
        self.save("Unused", {"Body": self.points["Body"] * 2})
        now = time.time() + 2 * 86400
        old = time.time() - store.DAYS_KEPT * 86400
        for p in Path(self.dir, "store", "shapes", "bodies", "Woman", "Unused").glob("*.json"):
            os.utime(p, (old, old))
        before = len(list(Path(self.dir, "store", "points").rglob("*.npy")))
        self.store().tidy(now)
        self.assertEqual(before - 1, len(list(Path(self.dir, "store", "points").rglob("*.npy"))))
        self.equal(self.take("Used"), self.points)
        self.assertIsNone(self.take("Unused"))

    def test_off(self):
        old = os.environ.get("RIM3D_SHAPES")
        os.environ["RIM3D_SHAPES"] = "off"
        try:
            s = store.Store("bodies", "Woman", sys.executable)
            self.assertFalse(s.take("Orc", self.settings, self.work, "x"))
            s.keep("Orc", self.work, "x")
            s.tidy()
        finally:
            os.environ.pop("RIM3D_SHAPES")
            if old is not None:
                os.environ["RIM3D_SHAPES"] = old


SCRIPT = '''import json, os, sys
import numpy as np
cfg = json.load(open(sys.argv[sys.argv.index("--") + 1]))
def body():
    size = float(open(cfg["target"]).read())
    if os.path.exists(cfg["target"] + ".more"):
        size += 1
    return np.full(3, size, dtype=np.float32)
def later():
    return 1
if cfg.get("dump_vertices"):
    np.savez(cfg["dump_vertices"], Body=body())
    sys.exit(0)
print(cfg["races"], later())
'''
BLENDER = shutil.which(os.environ.get("BLENDER") or "blender")


@unittest.skipUnless(BLENDER and np, "Blender not installed")
class Traced(unittest.TestCase):
    """A real run in Blender: what it read is what counts."""

    def test_a_run_is_used_again_until_what_it_read_changes(self):
        made = tempfile.mkdtemp(dir=ROOT / "tools" / "tests", prefix="_shape_")
        self.addCleanup(shutil.rmtree, made, True)
        script, target = Path(made, "script.py"), Path(made, "a.target")
        script.write_text(SCRIPT)
        target.write_text("2")
        runs = []

        def run(cfg, work, label):
            runs.append(label)
            path = os.path.join(work, label + ".json")
            Path(path).write_text(json.dumps(cfg))
            subprocess.run([BLENDER, "-b", "-noaudio", "--python", str(ROOT / "tools" / "makehuman" / "fit_trace.py"), "--", path, str(script),
                            os.path.join(work, label + ".read.json")], check=True, capture_output=True)

        def build(**more):
            work = tempfile.mkdtemp(dir=made)
            cfg = dict({"out": os.path.join(work, "o", "o.fbx"), "target": str(target), "races": 1}, dump_vertices=os.path.join(work, "S.npz"), **more)
            runs.clear()
            s = store.Store("test", "B", BLENDER, folder=os.path.join(made, "store"))
            store.build(s, [(cfg, work, "S")], run, lambda items, run: [run(*i) for i in items])
            with np.load(cfg["dump_vertices"]) as z:
                return len(runs), float(z["Body"][0])
        self.assertEqual(build(), (1, 2.0))
        self.assertEqual(build(), (0, 2.0))
        cfg_more = {"wrinkles": 5}
        self.assertEqual(build(**cfg_more), (0, 2.0))       # never asked for
        script.write_text(SCRIPT.replace("return 1", "return 2").replace('print(cfg["races"]', 'print("x", cfg["races"]'))
        self.assertEqual(build(), (0, 2.0))                 # comes after the answer
        target.write_text("3")
        self.assertEqual(build(), (1, 3.0))
        Path(str(target) + ".more").write_text("")
        self.assertEqual(build(), (1, 4.0))
        script.write_text(SCRIPT.replace("size += 1", "size += 2"))
        self.assertEqual(build(), (1, 5.0))


if __name__ == "__main__":
    unittest.main()
