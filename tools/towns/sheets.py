#!/usr/bin/env python3
"""The shared texture sheets of the town kits (docs/design/faction-towns.md).

  python tools/towns/sheets.py <out folder> [<folder the scans are kept in> [<folder of the imperial emblem's pictures>]]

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

# Pixels: about 1,000 a metre on what one can walk up to (the art guide), so 2K for walls, roofs and ground, 1K for small things.
SMALL, BIG = 1024, 2048
BIG_ONES = {"TN_" + n for n in ("Thatch Reed Cane Mat Mud Clay Bark Log Wood Iron Zinc Box Ochre Rust White Grey Marble Concrete Paving Green Peel Slate Tar Tile Lead Rubble Brick Beam Silver Field Lime Silt Turf PaintRed PaintBlue PaintCream GlazeGreen GlazeBrown GlazeGold DyeRed DyeWhite DyeOchre DyeBlack".split())}
# Sheet: metres one covers, scan, colour it is graded to, how far, roughness (gain, plus), metal (gain, plus).
SHEETS = {
    "TN_Thatch": (2.0, "thatch_roof_angled", (0.27, 0.20, 0.11), 0.5, (1, 0), (0, 0)),
    "TN_Reed": (1.6, "reed_roof_04", None, 0, (1, 0), (0, 0)),
    "TN_Cane": (1.6, "bamboo_wall", None, 0, (1, 0), (0, 0)),
    "TN_Mat": (1.4, "bamboo_wall_02", None, 0, (1, 0), (0, 0)),
    "TN_Mud": (2.0, "clay_plaster", (0.50, 0.38, 0.26), 0.35, (1, 0), (0, 0)),
    "TN_Clay": (1.4, "clay_plaster", (0.36, 0.165, 0.092), 0.86, (0.9, 0), (0, 0)),  # fired: red, with clouds from the kiln
    "TN_Fired": (1.1, "clay_plaster", (0.150, 0.068, 0.046), 0.86, (0.8, 0), (0, 0)),  # the same clay from next to the fire
    "TN_Bark": (1.3, "palm_bark", None, 0, (1, 0), (0, 0)),
    "TN_Log": (1.2, "rough_wood", None, 0, (1, 0), (0, 0)),
    "TN_Wood": (2.0, "weathered_brown_planks", None, 0, (1, 0), (0, 0)),
    "TN_Cloth": (0.7, "hessian_230", None, 0, (1, 0), (0, 0)),
    "TN_Red": (0.9, "rough_linen", (0.19, 0.010, 0.014), 0.95, (1, 0), (0, 0)),
    "TN_Bone": (0.8, "clay_plaster", (0.66, 0.60, 0.46), 0.75, (0.8, 0), (0, 0)),
    "TN_Leaf": (0.6, "palm_bark", (0.055, 0.115, 0.022), 0.9, (0.6, 0), (0, 0)),
    "TN_Iron": (1.7, "rusty_metal_sheet", (0.17, 0.155, 0.14), 0.45, (1, 0), (0.8, 0)),
    "TN_Zinc": (1.9, "rusty_metal_02", (0.33, 0.335, 0.33), 0.55, (1, 0), (0.8, 0)),
    "TN_Box": (2.6, "container_side", (0.085, 0.13, 0.135), 0.9, (1, 0), (1, 0)),
    "TN_Ochre": (2.1, "rusty_metal_03", (0.30, 0.17, 0.05), 0.3, (1, 0), (0.6, 0)),
    "TN_Rust": (1.5, "rusty_metal_05", (0.115, 0.062, 0.04), 0.45, (1, 0), (0.7, 0)),
    "TN_Rubber": (0.8, "rusty_metal_02", (0.02, 0.019, 0.018), 0.92, (0.3, 0.6), (0, 0)),
    "TN_White": (2.2, "white_plaster_02", (0.74, 0.725, 0.685), 0.7, (0.35, 0.22), (0, 0.05)),
    "TN_Grey": (1.6, "metal_plate_02", (0.34, 0.345, 0.35), 0.6, (0.6, 0.2), (1, 0)),
    "TN_Dark": (1.4, "blue_metal_plate", (0.07, 0.075, 0.085), 0.85, (0.6, 0.15), (0.6, 0)),
    "TN_Gold": (1.2, "metal_plate_02", (0.72, 0.50, 0.20), 0.85, (0.5, 0.15), (0.4, 0.6)),
    "TN_Marble": (2.4, "marble_01", (0.66, 0.65, 0.62), 0.6, (0.8, 0.1), (0, 0)),
    "TN_Concrete": (2.4, "concrete_wall_008", (0.55, 0.54, 0.51), 0.4, (1, 0), (0, 0)),
    "TN_Paving": (2.4, "concrete_wall_008", (0.40, 0.40, 0.39), 0.5, (0.9, 0), (0, 0)),
    "TN_Glass": (2.4, "concrete_wall_008", (0.022, 0.030, 0.034), 0.94, (0.32, -0.06), (0, 0)),  # old dirt on a dark pane
    "TN_Stone": (1.1, "rock_04", None, 0, (1, 0), (0, 0)),
    "TN_Rope": (0.8, "hessian_230", (0.36, 0.25, 0.13), 0.7, (1, 0), (0, 0)),
    "TN_Linen": (0.7, "rough_linen", (0.40, 0.37, 0.31), 0.8, (1, 0), (0, 0)),
    "TN_Tarp": (1.0, "rough_linen", (0.075, 0.12, 0.13), 0.85, (0.75, 0), (0, 0)),
    "TN_Faded": (0.9, "rough_linen", (0.23, 0.062, 0.045), 0.9, (1, 0), (0, 0)),
    "TN_Hide": (0.9, "brown_leather", (0.30, 0.185, 0.10), 0.5, (1, 0), (0, 0)),
    "TN_Burnt": (1.1, "rusty_metal_04", (0.085, 0.055, 0.042), 0.5, (1, 0), (0.6, 0)),
    "TN_Green": (1.8, "green_metal_rust", None, 0, (1, 0), (1, 0)),
    "TN_Peel": (1.8, "wood_peeling_paint_weathered", None, 0, (1, 0), (0, 0)),
    "TN_Tread": (1.0, "metal_plate", None, 0, (1, 0), (0.8, 0)),
    # The Party Line's: boards painted with cable tar, tile out of a telephone exchange, cable lead, brass gone brown, wax.
    "TN_Tar": (2.0, "weathered_brown_planks", (0.040, 0.034, 0.030), 0.72, (0.62, 0.05), (0, 0)),
    "TN_Tile": (2.4, "white_plaster_02", (0.47, 0.45, 0.33), 0.8, (0.30, 0.10), (0, 0)),  # the joints are modelled
    "TN_Lead": (1.6, "rusty_metal_02", (0.20, 0.205, 0.215), 0.88, (0.55, 0.28), (0.5, 0)),
    "TN_Brass": (0.9, "rusty_metal_04", (0.23, 0.145, 0.055), 0.96, (0.50, 0.10), (0.3, 0.65)),
    "TN_Rubbed": (0.5, "metal_plate_02", (0.33, 0.215, 0.085), 0.92, (0.75, 0.14), (0.3, 0.68)),  # brass that hands and coats polish
    "TN_Wax": (0.6, "clay_plaster", (0.17, 0.030, 0.018), 0.90, (0.35, 0.12), (0, 0)),
    # The races' towns (races.py): dry-laid dark stone, sooted brick, ship's timber, grey boards, field stone, limewash, dried silt, turf, showmen's paint.
    "TN_Rubble": (2.2, "stacked_stone_wall", (0.115, 0.118, 0.128), 0.62, (0.9, 0), (0, 0)),
    "TN_Brick": (1.6, "castle_brick_02_red", (0.150, 0.066, 0.045), 0.35, (1, 0), (0, 0)),
    "TN_Beam": (2.0, "dark_wooden_planks", (0.125, 0.088, 0.058), 0.45, (1, 0), (0, 0)),
    "TN_Silver": (2.0, "weathered_planks", (0.30, 0.285, 0.255), 0.55, (1, 0), (0, 0)),
    "TN_Field": (2.4, "rustic_stone_wall", None, 0, (1, 0), (0, 0)),
    "TN_Lime": (2.2, "white_plaster_rough_01", (0.56, 0.52, 0.42), 0.55, (1, 0), (0, 0)),
    "TN_Silt": (2.0, "clay_block_wall", (0.40, 0.315, 0.215), 0.5, (1, 0), (0, 0)),
    "TN_Turf": (1.6, "grass_ground", (0.070, 0.096, 0.032), 0.7, (1, 0), (0, 0)),
    "TN_Coal": (0.8, "rock_04", (0.017, 0.017, 0.019), 0.94, (0.55, 0), (0, 0)),
    "TN_PaintRed": (1.8, "distressed_painted_planks", (0.36, 0.070, 0.045), 0.72, (1, 0), (0, 0)),
    "TN_PaintBlue": (1.8, "distressed_painted_planks", (0.085, 0.215, 0.245), 0.74, (1, 0), (0, 0)),
    "TN_PaintCream": (1.8, "distressed_painted_planks", (0.66, 0.53, 0.30), 0.66, (1, 0), (0, 0)),
    "TN_Navy": (0.9, "rough_linen", (0.030, 0.046, 0.085), 0.9, (1, 0), (0, 0)),
    # Earth paint rubbed into carved wood: TN_Log's own scan at its own size, so that the grain runs on under the paint's edge.
    "TN_DyeRed": (1.2, "rough_wood", (0.200, 0.036, 0.022), 0, (1, 0), (0, 0)),
    "TN_DyeWhite": (1.2, "rough_wood", (0.560, 0.510, 0.400), 0, (1, 0), (0, 0)),
    "TN_DyeOchre": (1.2, "rough_wood", (0.310, 0.150, 0.045), 0, (1, 0), (0, 0)),
    "TN_DyeBlack": (1.2, "rough_wood", (0.022, 0.020, 0.018), 0, (1, 0), (0, 0)),
    # The Pantiles' glazes (sky.py): thick, run and crazed, thin on the edges where the clay shows brown.
    "TN_GlazeGreen": (1.3, "clay_plaster", (0.030, 0.082, 0.048), 0.90, (0.30, 0.10), (0, 0)),
    "TN_GlazeBrown": (1.3, "clay_plaster", (0.050, 0.034, 0.022), 0.90, (0.30, 0.12), (0, 0)),
    "TN_GlazeGold": (1.1, "clay_plaster", (0.300, 0.165, 0.036), 0.88, (0.30, 0.10), (0, 0)),
    "TN_Slate": (2.0, "granite_tile_03", (0.13, 0.135, 0.14), 0.7, (0.8, 0), (0, 0)),
}


# Painted iron that has stood outside for years: rust from a second scan comes through in patches and runs down from them.
WORN = {"TN_Box": 0.42}
# Cloth, hide and bone that hang outside: rain marks, sweat and dust, and the sun has been at them.
SOILED = {"TN_Rope": 1.1, "TN_Clay": 0.35, "TN_Fired": 0.35, "TN_GlazeGreen": 0.7, "TN_GlazeBrown": 0.6, "TN_GlazeGold": 0.7, "TN_Red": 0.7, "TN_Faded": 1.0, "TN_Linen": 0.8, "TN_Tarp": 1.0, "TN_Cloth": 0.5, "TN_Hide": 0.8, "TN_Bone": 0.6, "TN_White": 0.22, "TN_Marble": 0.3, "TN_Glass": 0.5, "TN_Tile": 0.75, "TN_Lead": 0.6, "TN_Brass": 0.5, "TN_Rubbed": 1.0, "TN_Lime": 0.55, "TN_Silver": 0.3, "TN_Rubble": 0.3, "TN_Brick": 0.6, "TN_Navy": 0.9,
          "TN_PaintRed": 0.45, "TN_PaintBlue": 0.45, "TN_PaintCream": 0.5, "TN_Beam": 0.3}


def dyed(N, col, nor, arm, colour, seed):
    """Chalky earth paint on weathered wood: thick in the grain, thin where the brush ran dry, rubbed through on the high grain, gone in
    flakes, and faded by the sun. The wood's own bumps stay; the paint has an edge of its own where it has flaked."""
    luma = col.mean(axis=2)
    grain = (luma - luma.mean()) / (luma.std() + 1e-6)
    seat = seed % 7
    slow, spots, fine = T.tiling(N, 3 + seat % 2, 5), T.tiling(N, 22 + seat, 5), T.tiling(N, 90 + 3 * seat, 3)
    brush = T.tiling(N, 60, 3, 9.0)
    worn = 0.55 * slow + 0.45 * spots + 0.10 * (fine - 0.5) + 0.045 * np.clip(-grain, -2, 2)
    order = np.sort(worn.reshape(-1))
    there = 1 - np.clip((worn - order[int(0.80 * (order.size - 1))]) / 0.022, 0, 1)            # a fifth has flaked off
    thin = np.clip(0.93 - 0.22 * np.clip(-grain - 0.4, 0, 2) - 0.30 * np.clip(brush - 0.5, 0, 1) - 0.25 * np.clip(slow - 0.5, 0, 1), 0.35, 1)
    paint = np.array(colour, np.float32) ** (1 / 2.2) * (0.86 + 0.30 * brush + 0.10 * (fine - 0.5) + 0.055 * np.clip(grain, -2, 2))[..., None]
    paint = paint * (0.90 + 0.22 * slow[..., None])
    m = (there * thin)[..., None]
    high = there * (0.5 + 0.35 * brush + 0.15 * fine)
    gx, gy = (np.roll(high, -1, i) - np.roll(high, 1, i) for i in (1, 0))
    bump = np.dstack([-gx, gy, np.zeros_like(gx)]) * 0.42
    rim = np.clip(np.hypot(gx, gy) * 0.9, 0, 0.35)[..., None] * (1 - there[..., None])         # dirt sits against the paint's edge
    n = (nor * 2 - 1) + bump
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    arm = np.dstack([arm[..., 0], arm[..., 1] * (1 - m[..., 0]) + (0.80 + 0.12 * fine) * m[..., 0], arm[..., 2]])
    return ((col * (1 - m) + paint * m) * (1 - rim)).astype(np.float32), (n * 0.5 + 0.5).astype(np.float32), arm.astype(np.float32)


def make(out, name):
    N = BIG if name in BIG_ONES else SMALL
    metres, source, colour, how, rough, metal = SHEETS[name]
    col, nor, arm = (S.scan(source, part, N) for part in ("Diffuse", "nor_gl", "arm"))
    if colour is not None and how:
        # The scan's own light and dark stays on the new colour, so that it is worn where the scan is.
        luma = col.mean(axis=2, keepdims=True)
        own = np.array(colour, np.float32) ** (1 / 2.2) * np.clip(luma / float(luma.mean()), 0.35, 1.5)
        col = col * (1 - how) + own * how
    if name.startswith("TN_Dye"):
        col, nor, arm = dyed(N, col, nor, arm, colour, sum(map(ord, name)))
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
    if name in SOILED:
        how = SOILED[name]
        cloud, spots, runs = T.tiling(N, 4, 6)[..., None], T.tiling(N, 16, 5)[..., None], T.tiling(N, 26, 4, 7.0)[..., None]
        col = col * (1 + how * (0.75 * (cloud - 0.5) + 0.35 * (runs - 0.5)))
        m = how * 0.42 * np.clip((spots * 0.6 + cloud * 0.4 - 0.42) * 2.2, 0, 1)
        col = col * (1 - m) + col.mean(axis=2, keepdims=True) * np.array((1.0, 0.82, 0.58), np.float32) * 0.72 * m
    arm = np.dstack([arm[..., 0], np.clip(arm[..., 1] * rough[0] + rough[1], 0.05, 1), np.clip(arm[..., 2] * metal[0] + metal[1], 0, 1)])
    S.save(out, name, col, nor, arm)


def found(out, name="TN_Found"):
    """What nobody made (docs/design/party-line.md): dark metal laid down in lines a millimetre or two apart, like the inside of
    a shell. No scan: no such thing has been photographed."""
    N = BIG
    field = 0.62 * T.tiling(N, 3, 4) + 0.38 * T.tiling(N, 2, 3, 3.0)
    slow, fine = T.tiling(N, 5, 5), T.tiling(N, 60, 3)
    line = field * 95 + 0.35 * fine
    step = line - np.floor(line)
    height = (1 - step) ** 1.6 * (0.5 + 0.8 * slow) + 0.12 * fine
    gx, gy = (np.roll(height, -1, i) - np.roll(height, 1, i) for i in (1, 0))
    n = np.dstack([-gx * 1.1, gy * 1.1, np.ones_like(gx)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    hue = (0.5 + 0.5 * np.sin(field * 26 + slow * 5))[..., None]
    col = np.array((0.060, 0.066, 0.052), np.float32) * hue + np.array((0.082, 0.064, 0.074), np.float32) * (1 - hue)
    col = (col * (0.62 + 0.75 * slow[..., None]) * (0.55 + 0.6 * (1 - step[..., None]) ** 0.7)) ** (1 / 2.2)
    rub = np.clip((T.tiling(N, 9, 5) - 0.52) * 4, 0, 1)
    arm = np.dstack([1 - 0.35 * step ** 6, np.clip(0.17 + 0.16 * slow + 0.20 * rub + 0.12 * step, 0.05, 1), np.full_like(step, 0.92)])
    S.save(out, name, col.astype(np.float32), (n * 0.5 + 0.5).astype(np.float32), arm.astype(np.float32))


if __name__ == "__main__":
    dest = Path(sys.argv[1])
    dest.mkdir(parents=True, exist_ok=True)
    T.RAW = Path(sys.argv[2]) if len(sys.argv) > 2 else dest / "scans"
    T.RAW.mkdir(parents=True, exist_ok=True)
    for sheet in SHEETS:
        if not (dest / f"T_{sheet}_ORM.png").exists():
            make(dest, sheet)
            print(sheet, flush=True)
    if not (dest / "T_TN_Found_ORM.png").exists():
        found(dest)
    # The Concord's emblem in gold, on its disc and woven: painted by tools/imperial/emblem.py, only copied here.
    if len(sys.argv) > 3:
        for ours, theirs in (("Emblem", "IS_Emblem"), ("Medal", "IS_Medal"), ("EmblemCloth", "IS_EmblemCloth")):
            for part, kind in (("BaseColor", "col"), ("Normal", "nor"), ("ORM", "orm")):
                Image.open(Path(sys.argv[3]) / f"{theirs}_{kind}.jpg").convert("RGB").save(dest / f"T_TN_{ours}_{part}.png")
