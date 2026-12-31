#!/usr/bin/env python3
"""Swimming pools: downloads the CC0 photo scans their surfaces are made from (docs/design/pools.md "Models").

    python3 tools/pools/fetch_scans.py <source folder>

The same folders as tools/robotics/fetch_scans.py, whose functions it uses; files already there are kept.
"""
import os
import sys
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "robotics"))
import fetch_scans as robotics  # noqa: E402

PH = "concrete_floor_worn_001 concrete_floor_worn_02 concrete_wall_006 dirty_concrete rust_coarse_01 leafy_grass sparse_grass weathered_planks worn_mossy_plasterwall brown_mud_leaves_01 concrete_pavement".split()
ACG = """Travertine009 Travertine013 Metal009 Metal032 Metal029 Plastic010 Rubber004 Scratches003 Tiles093 Porcelain001
SurfaceImperfections001 SurfaceImperfections003 SurfaceImperfections013""".split()
MODELS = "grass_medium_01 fern_02 island_tree_01 island_tree_02 calathea_orbifolia_01 shrub_02".split()     # the previews' garden

if __name__ == "__main__":
    out = sys.argv[1]
    jobs = [(robotics.poly, n) for n in PH] + [(robotics.ambient, n) for n in ACG] + [(robotics.model, n) for n in MODELS]
    with ThreadPoolExecutor(6) as ex:
        for (fn, name), done in [(j, ex.submit(j[0], out, j[1])) for j in jobs]:
            if done.exception():
                print("failed:", fn.__name__, name, done.exception())
    robotics.save(f"{out}/hdr/{robotics.SKY}.hdr", robotics.files(robotics.SKY)["hdri"]["2k"]["hdr"]["url"])
