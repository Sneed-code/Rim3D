"""Blender on Windows reads and writes pictures only by their whole path; one from the working folder isn't found, or lands on C:\\ (PC, 2026-12-29)."""
import json
import os
import unittest

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")


def faults(steps, read):
    out = []
    for step in steps:
        for run in step["run"]:
            args = run.get("blender")
            if not args:
                continue
            script = next(a for a in args if a.endswith(".py"))
            given = args[args.index("--") + 1:] if "--" in args else []
            text = read(script)
            pictures = "images.load" in text or "filepath_raw" in text
            if pictures and any("/" in a and not a.startswith(("{", "-")) for a in given) and not any(w in text for w in ("abspath", "getcwd", ".resolve()")):
                out.append((step["name"], script))
    return out


class BlenderPaths(unittest.TestCase):
    def test_steps_make_their_paths_whole(self):
        with open(os.path.join(ROOT, "tools", "art_steps.json"), encoding="utf-8") as f:
            steps = json.load(f)
        steps = steps["steps"] if isinstance(steps, dict) else steps

        def read(path):
            with open(os.path.join(ROOT, path), encoding="utf-8") as f:
                return f.read()
        self.assertEqual(faults(steps, read), [], "a picture's path must go through os.path.abspath")

    def test_it_sees_the_fault(self):
        step = [{"name": "kin", "run": [{"blender": ["-b", "-P", "a.py", "--", "assets/raw/kin"]}]}]
        self.assertEqual(len(faults(step, lambda p: "bpy.data.images.load(path)")), 1)
        self.assertEqual(faults(step, lambda p: "os.path.abspath(raw); bpy.data.images.load(path)"), [])


if __name__ == "__main__":
    unittest.main()
