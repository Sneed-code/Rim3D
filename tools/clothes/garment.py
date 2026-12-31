"""Everyday clothes for tools/makehuman/mh_garments.py ("rule" in assets/makehuman_garments.json): see shape.py and cuts.py."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import shape  # noqa: E402

NAMED = True        # one rule for all of them: it is told which


def build(points, tris, joints, arms, uv, name):
    return shape.build(points, tris, joints, arms, uv, name)
