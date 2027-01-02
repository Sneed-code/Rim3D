"""Measure the solid shapes of the towns' things (TW_*, TP_*) from their finished GLBs into data/defs/Solids/Solids.json:
python3 tools/towns/solids.py <kit folder> [out.json [names]]

A thing is cut into level slices, and each slice's solid is the convex hull of the model inside it, so a post on a wide foot
stays a post on a wide foot. Def frame: metres, x east, y north."""
import json
import os
import sys

import bpy  # first: it brings bmesh with it
import bmesh
import numpy as np
from scipy.spatial import ConvexHull

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
# Where each thing is cut, in metres over the ground.
CUTS = {
    # the towns in the air
    "TW_CoilTower": (0.9, 4.0, 8.9, 9.65), "TW_WeatherMast": (0.35, 3.5, 7.0, 8.0, 10.4), "TW_FireBowl": (0.2, 1.65), "TW_WeatherScreen": (1.12,), "TW_Windsock": (1.1, 4.4), "TP_RaisedBed": (),
    "TW_WatchTower": (3.0, 4.2, 5.4), "TW_WatchScrap": (3.0, 4.2, 5.4), "TW_WatchConcord": (1.0, 3.5, 5.0),
    "TW_Totem_A": (0.4, 1.9), "TW_Totem_B": (0.4, 1.9), "TW_LogBench": (), "TW_DryingRack": (), "TW_Jars": (0.35,), "TW_Baskets": (0.35,),
    "TW_WoodPile": (0.5,), "TW_TrophyPole": (0.4, 1.7), "TW_ScrapHeap": (0.4,), "TW_BurnBarrel": (), "TW_OilDrums": (0.95,), "TW_TyreStack": (),
    "TW_Wreck": (0.45, 0.95), "TW_Monument": (0.25, 0.55, 1.35, 2.2), "TW_LampPylon": (0.4, 2.2), "TW_BannerMast": (0.4, 2.0), "TW_StonePlanter": (0.55,),
    "TW_SupplyCrate": (), "TW_SkinFrame": (), "TW_SmokeRack": (1.75,), "TW_ToolRack": (0.4,), "TW_Pen": (1.05,), "TW_CrateStack": (0.6,), "TW_Workbench": (0.95,),
    "TW_Technical": (0.45, 1.05, 1.75), "TW_ScrapSeats": (0.45,), "TW_LightMast": (0.45, 2.5, 5.3),
    "TW_BedClan": (0.4,), "TW_BedPirate": (0.5,), "TW_BedConcord": (0.45,), "TW_TableClan": (0.68,), "TW_TablePirate": (0.66,), "TW_TableConcord": (0.68,),
    "TW_SeatClan": (), "TW_SeatPirate": (), "TW_SeatConcord": (0.46,), "TW_SpoolTable": (0.62,), "TW_DrumGrill": (), "TW_Hoist": (0.3, 1.5, 2.3), "TW_TarpStall": (0.9, 1.7),
    "TW_LinePole": (0.2, 5.1), "TW_CableDrum": (), "TW_HornTower": (0.15, 4.0, 5.1), "TW_LineBooth": (2.3,), "TW_Switchboard": (0.8,), "TW_BackChair": (0.47,),
    "TW_LineDoor": (0.2, 0.46, 3.0, 5.4),
    # the races' towns
    "TW_Headframe": (0.5, 2.2, 4.4), "TW_OreTub": (0.45,), "TW_DockCrane": (0.35, 1.6, 2.4, 3.6), "TW_Bollard": (), "TW_BottleKiln": (1.2, 3.0, 4.6), "TW_CoalHeap": (0.5,),
    "TW_ShipMast": (0.4, 1.2, 2.4, 4.0), "TW_RopeReel": (0.4,), "TW_HighSeat": (0.6, 2.6), "TW_NoticeBoard": (0.7,), "TW_Milestone": (0.4,), "TW_PostStand": (0.7,),
    "TW_Wagon": (0.9, 1.4), "TW_SwingBoat": (0.4, 1.6), "TW_AuctionStand": (0.8, 1.7), "TW_SluiceGate": (0.6, 1.4), "TW_SunSlab": (0.3,),
    # between the storeys
    **{f"TW_Stair{s}{w}": (0.5, 1.0, 1.5, 2.0, 2.5) for s in ("", "Steep") for w in ("Log", "Wood", "Iron", "White")},
    # what the trades need
    "TP_Well": (0.8, 1.8), "TP_WaterTower": (4.3,), "TP_WindPump": (1.0, 3.5, 5.6), "TP_Stall_A": (0.9, 1.6), "TP_Stall_B": (0.95, 1.3), "TP_Stall_C": (0.9, 1.6), "TP_Stall_D": (0.9, 1.3), "TP_Trough": (),
    "TP_HayRick": (0.9, 2.0), "TP_Coop": (0.75,), "TP_Hive": (0.5,), "TP_Cart": (0.65,), "TP_HitchRail": (0.9,), "TP_Anvil": (0.5,), "TP_Grindstone": (0.4,), "TP_Lumber": (),
    "TP_SawHorse": (0.6,), "TP_Vats": (0.6,), "TP_Kiln": (0.8, 1.8), "TP_Oven": (0.8, 1.5), "TP_PotterWheel": (0.72,), "TP_WashTub": (0.3,), "TP_Barrels": (0.6,), "TP_Sacks": (0.45,),
    "TP_Millstone": (0.65, 1.1), "TP_Butt": (0.6,), "TP_DrillPost": (0.1, 1.2), "TP_Grave_A": (0.25,), "TP_Grave_B": (0.25,), "TP_Grave_C": (0.45,), "TP_SolarRack": (0.5,),
    # what town life needs (tools/townlife/props.py)
    "TP_WashLine": (), "TP_WashLineShirts": (), "TP_LampPost": (0.4, 2.1), "TP_Loom": (0.35, 1.2), "TP_HandMill": (0.62, 0.7), "TP_ShearBench": (0.42,), "TP_DoughTable": (0.6,), "TP_ScaleTable": (0.75, 0.89),
    "TP_SoupStand": (), "TP_BarCounter": (0.98,), "TP_BegMat": (), "TP_Brazier": (0.1, 0.45), "TP_Steps": (0.17, 0.33), "TP_Bench": (0.47,), "TP_Chest": (),
}
# One can walk through these: over their first slices only what lies between each pair of x counts, a solid for each.
SIDES = {"TW_LineDoor": (2, ((-9.0, -1.0), (0.95, 9.0))), "TP_WashLine": (0, ((-9.0, -1.2), (1.2, 9.0))), "TP_WashLineShirts": (0, ((-9.0, -1.2), (1.2, 9.0)))}


def load(kit, name):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=os.path.join(kit, name, name + ".glb"))
    bm = bmesh.new()
    for o in bpy.data.objects:
        if o.type == "MESH":
            me = o.data.copy()
            me.transform(o.matrix_world)
            bm.from_mesh(me)
    return bm


def hull(q, most=14):
    v = q[ConvexHull(q).vertices]
    keep = [int(np.argmax(v[:, 2]))]  # the few corners that hold the most room, picked furthest from each other
    d = np.linalg.norm(v - v[keep[0]], axis=1)
    while len(keep) < min(most, len(v)):
        keep.append(int(np.argmax(d)))
        d = np.minimum(d, np.linalg.norm(v - v[keep[-1]], axis=1))
    out = v[keep].round(2)
    ConvexHull(out)  # still a solid
    return [float(a) for a in out.reshape(-1)]


if __name__ == "__main__":
    kit = sys.argv[1]
    path = sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, "data/defs/Solids/Solids.json")
    lines = open(os.path.join(ROOT, "data/defs/Solids/Solids.json"), encoding="utf-8").read().split("\n")
    want = sys.argv[3:]
    for name, cuts in CUTS.items():
        if want and name not in want:
            continue
        bm = load(kit, name)
        for z in cuts:
            bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=(0, 0, z), plane_no=(0, 0, 1))
        P = np.array([v.co[:] for v in bm.verts]) * (1, -1, 1)  # Blender's -y is the game's north
        edges = [-1.0, *cuts, 99.0]
        low, sides = SIDES.get(name, (99, ()))
        hulls = []
        for i, (a, b) in enumerate(zip(edges, edges[1:])):
            for x0, x1 in (sides if i >= low else ((-99.0, 99.0),)):
                q = P[(P[:, 2] >= a - 1e-4) & (P[:, 2] <= b + 1e-4) & (P[:, 0] >= x0) & (P[:, 0] <= x1)]
                if len(q) >= 4 and np.ptp(q[:, 2]) > 0.04:
                    hulls.append(hull(q))
        lines = [ln for ln in lines if f'"defName":"{name}"' not in ln]
        at = next(i for i, ln in enumerate(lines) if '"defName":"' in ln and ln.split('"')[3] > name)
        lines.insert(at, "  " + json.dumps(dict(defName=name, source="mesh", hulls=hulls), separators=(",", ":")) + ",")
        print(name, len(hulls), [[round(f(h[i::3]), 2) for i in range(3) for f in (min, max)] for h in hulls], flush=True)
    text = "\n".join(lines)
    json.loads(text)
    open(path, "w", encoding="utf-8").write(text)
