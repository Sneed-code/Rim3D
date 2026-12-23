#!/usr/bin/env python3
"""The shared texture sheets of the town kits (docs/design/faction-towns.md).

  python tools/towns/sheets.py <out folder> [<folder the scans are kept in>]

Writes T_TN_<Sheet>_{BaseColor,Normal,ORM}.png, every one tiling, laid in metres by kit.py. All are Poly Haven scans (CC0),
some as they are, some graded to a paint, a metal or a cloth, with their own grime left in. Always the same pictures.
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "site_pieces"))
import atlas as T  # noqa: E402
import structure_sheets as S  # noqa: E402

N = 1024
# Sheet: metres one covers, scan, colour it is graded to, how far, roughness (gain, plus), metal (gain, plus).
SHEETS = {
    "TN_Thatch": (2.0, "thatch_roof_angled", (0.27, 0.20, 0.11), 0.5, (1, 0), (0, 0)),
    "TN_Reed": (1.6, "reed_roof_04", None, 0, (1, 0), (0, 0)),
    "TN_Cane": (1.6, "bamboo_wall", None, 0, (1, 0), (0, 0)),
    "TN_Mat": (1.4, "bamboo_wall_02", None, 0, (1, 0), (0, 0)),
    "TN_Mud": (2.0, "clay_plaster", (0.50, 0.38, 0.26), 0.35, (1, 0), (0, 0)),
    "TN_Clay": (1.4, "patterned_clay_wall", (0.52, 0.30, 0.18), 0.4, (0.9, 0), (0, 0)),
    "TN_Bark": (1.3, "palm_bark", None, 0, (1, 0), (0, 0)),
    "TN_Log": (1.2, "rough_wood", None, 0, (1, 0), (0, 0)),
    "TN_Wood": (2.0, "weathered_brown_planks", None, 0, (1, 0), (0, 0)),
    "TN_Cloth": (0.7, "hessian_230", None, 0, (1, 0), (0, 0)),
    "TN_Red": (0.9, "rough_linen", (0.19, 0.010, 0.014), 0.95, (1, 0), (0, 0)),
    "TN_Bone": (0.8, "clay_plaster", (0.66, 0.60, 0.46), 0.75, (0.8, 0), (0, 0)),
    "TN_Leaf": (0.6, "palm_bark", (0.055, 0.115, 0.022), 0.9, (0.6, 0), (0, 0)),
    "TN_Iron": (2.0, "rusty_corrugated_iron", (0.13, 0.082, 0.058), 0.7, (1, 0), (1, 0)),
    "TN_Zinc": (2.0, "corrugated_iron_03", None, 0, (1, 0), (1, 0)),
    "TN_Box": (2.6, "container_side", (0.085, 0.13, 0.135), 0.9, (1, 0), (1, 0)),
    "TN_Ochre": (2.6, "container_side", (0.30, 0.165, 0.045), 0.88, (1, 0), (1, 0)),
    "TN_Rust": (1.4, "rusty_painted_metal", (0.125, 0.08, 0.058), 0.7, (1, 0), (1, 0)),
    "TN_Rubber": (0.8, "rusty_metal_02", (0.02, 0.019, 0.018), 0.92, (0.3, 0.6), (0, 0)),
    "TN_White": (2.2, "white_plaster_02", (0.74, 0.725, 0.685), 0.7, (0.35, 0.22), (0, 0.05)),
    "TN_Grey": (1.6, "metal_plate_02", (0.34, 0.345, 0.35), 0.6, (0.6, 0.2), (1, 0)),
    "TN_Dark": (1.4, "blue_metal_plate", (0.07, 0.075, 0.085), 0.85, (0.6, 0.15), (0.6, 0)),
    "TN_Gold": (1.2, "metal_plate_02", (0.72, 0.50, 0.20), 0.85, (0.5, 0.15), (0.4, 0.6)),
    "TN_Marble": (2.4, "marble_01", (0.66, 0.65, 0.62), 0.6, (0.8, 0.1), (0, 0)),
    "TN_Concrete": (2.4, "concrete_wall_008", (0.55, 0.54, 0.51), 0.4, (1, 0), (0, 0)),
    "TN_Paving": (2.4, "concrete_wall_008", (0.40, 0.40, 0.39), 0.5, (0.9, 0), (0, 0)),
}


# Painted iron that has stood outside for years: rust from a second scan comes through in patches and runs down from them.
WORN = {"TN_Box": 0.55, "TN_Ochre": 0.62, "TN_Zinc": 0.35, "TN_White": 0.0}


def make(out, name):
    metres, source, colour, how, rough, metal = SHEETS[name]
    col, nor, arm = (S.scan(source, part, N) for part in ("Diffuse", "nor_gl", "arm"))
    if colour is not None:
        # The scan's own light and dark stays on the new colour, so that it is worn where the scan is.
        luma = col.mean(axis=2, keepdims=True)
        own = np.array(colour, np.float32) ** (1 / 2.2) * np.clip(luma / float(luma.mean()), 0.35, 1.5)
        col = col * (1 - how) + own * how
    if WORN.get(name):
        rust, rn, ra = (S.scan("rusty_metal_02", part, N) for part in ("Diffuse", "nor_gl", "arm"))
        grey = rust.mean(axis=2, keepdims=True)
        rust = 0.35 * rust * 0.45 + 0.65 * np.array((0.155, 0.068, 0.034), np.float32) ** (1 / 2.2) * np.clip(grey / float(grey.mean()), 0.4, 1.5)
        patch = 0.6 * T.tiling(N, 7, 5) + 0.4 * T.tiling(N, 34, 4)
        runs = 0.55 * T.tiling(N, 40, 3, 9.0) + 0.45 * patch
        m = np.clip(T.step(patch, 1 - 0.75 * WORN[name], 1.08 - 0.75 * WORN[name]) + 0.45 * T.step(runs, 1 - 0.8 * WORN[name], 1.2 - 0.8 * WORN[name]), 0, 1)[..., None]
        dirt = T.tiling(N, 5, 6)[..., None]
        col = col * (0.72 + 0.45 * dirt)
        col, nor, arm = col * (1 - m) + rust * m, nor * (1 - m) + rn * m, arm * (1 - m) + ra * m
    arm = np.dstack([arm[..., 0], np.clip(arm[..., 1] * rough[0] + rough[1], 0.05, 1), np.clip(arm[..., 2] * metal[0] + metal[1], 0, 1)])
    S.save(out, name, col, nor, arm)


if __name__ == "__main__":
    dest = Path(sys.argv[1])
    dest.mkdir(parents=True, exist_ok=True)
    T.RAW = Path(sys.argv[2]) if len(sys.argv) > 2 else dest / "scans"
    T.RAW.mkdir(parents=True, exist_ok=True)
    for sheet in SHEETS:
        if not (dest / f"T_{sheet}_ORM.png").exists():
            make(dest, sheet)
            print(sheet, flush=True)
