"""SwimTrunks for tools/makehuman/mh_garments.py ("rule" in assets/makehuman_garments.json): see swimwear.py."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import swimwear  # noqa: E402


def build(points, tris, joints, arms=None, uv=None):
    return swimwear.build(points, tris, joints, arms, uv, "SwimTrunks")
