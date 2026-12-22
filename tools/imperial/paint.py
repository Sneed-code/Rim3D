"""Paints an imperial piece with the robots' painter (tools/robots/paint.py): blender -b --factory-startup -P paint.py -- <module> <out dir> <texture dir> [size]"""
import os
import sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
__file__ = os.path.join(HERE, "..", "robots", "paint.py")
exec(compile(open(__file__).read(), __file__, "exec"))
