"""Runs a step of the worker machines' pipeline (tools/worker_mechs: quick.py, paint.py, rig.py) on a machine of this folder:

    blender -b --factory-startup -P run.py -- quick.py <machine> <out.jpg> [views]
    blender -b --factory-startup -P run.py -- paint.py <machine> <out dir> <scans> [size]
    blender -b --factory-startup -P run.py -- rig.py <machine> <out dir>
"""
import os
import runpy
import sys
HERE = os.path.dirname(os.path.abspath(__file__))
STEPS = os.path.join(HERE, "..", "worker_mechs")
sys.path[:0] = [HERE, STEPS]
i = sys.argv.index("--") + 1
step = sys.argv.pop(i)
runpy.run_path(os.path.join(STEPS, step), run_name="__main__")
