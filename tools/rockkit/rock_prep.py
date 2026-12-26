"""Cut the terrain rock kits into one game model per piece: art step `rock-kit-models`.

  blender -b --factory-startup -P tools/rockkit/rock_prep.py -- <Rim3D_Codex folder> [Name ...]

Runs tools/codex_prep.py on assets/rock_kit.json's "prep" instead of assets/codex_art.json's, so this step does not
make every Codex model again (and codex_prep.py stays unchanged, so the codex-models step does not rerun either).
"""
import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))

argv = sys.argv
sys.argv = [argv[0]]  # loading codex_prep.py runs its main(): with no arguments it only prints its usage line
spec = importlib.util.spec_from_file_location("rockkit_codex_prep", os.path.join(ROOT, "tools", "codex_prep.py"))
prep = importlib.util.module_from_spec(spec)
spec.loader.exec_module(prep)
prep.CONFIG = os.path.join(ROOT, "assets", "rock_kit.json")
sys.argv = argv
prep.main()
