"""Turn the terrain props (Poly Haven scans) into game models: art step `terrain-props-models`.

  blender -b --factory-startup -P tools/rockkit/props_prep.py -- <Rim3D_Codex folder> [Name ...]

Runs tools/codex_prep.py on assets/terrain_props_art.json's "prep" (same as rock_prep.py does for the rock kit).
"""
import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))

argv = sys.argv
sys.argv = [argv[0]]  # loading codex_prep.py runs its main(): with no arguments it only prints its usage line
spec = importlib.util.spec_from_file_location("props_codex_prep", os.path.join(ROOT, "tools", "codex_prep.py"))
prep = importlib.util.module_from_spec(spec)
spec.loader.exec_module(prep)
prep.CONFIG = os.path.join(ROOT, "assets", "terrain_props_art.json")
sys.argv = argv
prep.main()
