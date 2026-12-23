"""Paints the lamp kit: blender -b --factory-startup -P tools/lamps/paint_kit.py -- <out> <scans> [4096]"""
import os
import runpy
import sys

here = os.path.dirname(os.path.abspath(__file__))
robots = os.path.join(here, "..", "robots")
sys.path[:0] = [here, robots]
sys.argv.insert(sys.argv.index("--") + 1, "heads")
runpy.run_path(os.path.join(robots, "paint.py"), run_name="__main__")
