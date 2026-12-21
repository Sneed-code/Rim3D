"""Measures the scanned cliff meshes for the natural cliff rules (docs/design/natural-cliffs.md) and writes their part of
data/defs/Rules/CliffScans.json: size, how far the front face reaches out (a grid over width and height), and the ledges
plants can root on.

  blender -b --python tools/cliffkit/measure_scans.py -- MEGASCANS_DIR OUT.json

The mesh frame is the kit's: +X along the wall, front towards -Y, +Z up; x centred, z from the lowest point, y = 0 at the
face's mean plane.
"""
import glob
import json
import math
import os
import re
import sys

import bpy
import mathutils
import numpy as np
from mathutils.bvhtree import BVHTree

NX, NZ = 12, 8
# id: (name in the game, yaw to turn the best side to the front in degrees, part of the bottom left out)
SCANS = {
    "rivav": "Cliff_GraniteFace", "venrdcgga": "Cliff_CoastCrag", "xibsff1": "Cliff_MossSlab", "vktffapaw": "Cliff_WallLong",
    "vkyjaataw": "Cliff_WallShort", "vivvecldw": "Cliff_Outcrop", "xfpkee1": "Cliff_LedgeMossy",
    "ubhubhyda": "Cliff_BedsWide", "ubjuddqda": "Cliff_BedsTall", "uchoab3fa": "Cliff_BedsLong", "uchwaffda": "Cliff_BedsShort",
    "vd4iecjva": "Cliff_Blocks", "ulejebpfa": "Cliff_BlockTall", "yicqdew": "Cliff_BasaltLedge",
    "tbpwp": "Talus_BoulderBig", "tbiv1": "Talus_BoulderSharp", "tblxE": "Talus_BoulderLichen", "ukopeijs": "Talus_BoulderDark",
    "wfstcdnaw": "Talus_BoulderMossy", "wfstchwaw": "Talus_BoulderRound", "plFhY": "Talus_Stack",
}
# Which rock each belongs to (one rock per map) and how it is used.
ROCKS = {
    "granite": ["Cliff_GraniteFace", "Cliff_CoastCrag", "Cliff_MossSlab", "Cliff_WallLong", "Cliff_WallShort", "Cliff_Outcrop", "Cliff_LedgeMossy"],
    "sandstone": ["Cliff_BedsWide", "Cliff_BedsTall", "Cliff_BedsLong", "Cliff_BedsShort", "Cliff_Blocks", "Cliff_BlockTall"],
    "basalt": ["Cliff_BasaltLedge", "Cliff_CoastCrag", "Cliff_BedsWide", "Cliff_BedsShort", "Cliff_WallLong", "Cliff_BedsTall"],
}


def measure(scan, path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=path)
    ob = max((o for o in bpy.data.objects if o.type == "MESH"), key=lambda o: len(o.data.polygons))
    ob.data.transform(ob.matrix_world)
    co = np.empty(len(ob.data.vertices) * 3, "f")
    ob.data.vertices.foreach_get("co", co)
    co = co.reshape(-1, 3)
    lo, hi = co.min(0), co.max(0)
    shift = np.array([(lo[0] + hi[0]) / 2, 0, lo[2]])
    tree = BVHTree.FromPolygons([mathutils.Vector(c) for c in co], [tuple(p.vertices) for p in ob.data.polygons])
    size = hi - lo
    front = np.full((NZ, NX), np.nan)
    sub = 6
    for zi in range(NZ):
        for xi in range(NX):
            hits = []
            for a in range(sub):
                for b in range(sub):
                    x = lo[0] + size[0] * (xi + (a + 0.5) / sub) / NX
                    z = lo[2] + size[2] * (zi + (b + 0.5) / sub) / NZ
                    hit = tree.ray_cast(mathutils.Vector((x, lo[1] - 1, z)), mathutils.Vector((0, 1, 0)))
                    if hit[0] is not None:
                        hits.append(hit[0].y)
            if hits:
                front[zi, xi] = min(hits)
    # The face's mean plane: the middle of the wall, not its thin rims.
    mid = front[1:-1, 2:-2]
    shift[1] = float(np.nanmedian(mid))
    # Ledges: upward faces with air over them, picked apart from each other.
    ledges = []
    step = 0.35
    n = [max(3, int(size[k] / step)) for k in (0, 1)]
    for i in range(n[0]):
        for j in range(n[1]):
            x = lo[0] + size[0] * (i + 0.5) / n[0]
            y = lo[1] + size[1] * (j + 0.5) / n[1]
            z = hi[2] + 1
            for _ in range(4):
                hit = tree.ray_cast(mathutils.Vector((x, y, z)), mathutils.Vector((0, 0, -1)))
                if hit[0] is None:
                    break
                p, nrm = hit[0], hit[1]
                if nrm.z > 0.78 and lo[2] + 0.12 * size[2] < p.z and y < shift[1] + 1.5:
                    ledges.append((nrm.z, p.x, p.y, p.z))
                z = p.z - 0.4
    ledges.sort(reverse=True)
    keep = []
    apart = max(0.6, size[0] / 14)
    for _, x, y, z in ledges:
        if all(math.dist((x, y, z), k) > apart for k in keep):
            keep.append((x, y, z))
        if len(keep) == 18:
            break
    r = lambda v: round(float(v), 2)
    # 99 where the scan has nothing.
    return {"scan": scan, "sizeM": [r(s) for s in size], "backM": r(hi[1] - shift[1]), "originM": [r(s) for s in shift],
            "front": [99 if np.isnan(v) else r(v - shift[1]) for v in front.ravel()],
            "ledges": [r(v) for x, y, z in keep for v in (x - shift[0], y - shift[1], z - shift[2])]}


def main():
    root, out = sys.argv[sys.argv.index("--") + 1:][:2]
    result = {}
    for scan, name in SCANS.items():
        found = glob.glob(os.path.join(root, "*", "*", f"*_{scan}_*.fbx"))
        if not found:
            sys.exit(f"no FBX for {scan} under {root}")
        result[name] = measure(scan, found[0])
        print(name, result[name]["sizeM"], "back", result[name]["backM"], "ledges", len(result[name]["ledges"]), "front",
              min(result[name]["front"]))
    # The numbers set by hand stay; only the measured part is replaced.
    defs = json.load(open(out)) if os.path.exists(out) else [{"defName": "CliffScans"}]
    defs[0]["frontGrid"] = [NX, NZ]
    defs[0]["rocks"] = ROCKS
    defs[0]["scans"] = result
    with open(out, "w") as f:
        text = json.dumps(defs, indent=1)
        # Number lists on one line.
        text = re.sub(r"\[\s+([-\d.,\s]+?)\s+\]", lambda m: "[" + re.sub(r"\s+", " ", m[1]) + "]", text)
        f.write(text + "\n")


main()
