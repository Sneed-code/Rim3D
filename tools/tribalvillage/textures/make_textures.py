#!/usr/bin/env python3
"""Procedural tiling PBR texture generator for Rim3D's Tropical Clan Village (Pass 2).

Pure Python 3 + NumPy + Pillow. Generates 8 seamlessly tiling PBR materials:
  - TV_Thatch       (2.0 x 2.0 m, 1024 px/m at 2048): irregular ragged palm-leaf/grass thatch panels, V up slope
  - TV_Bamboo       (0.4 x 0.4 m, 5120 px/m at 2048): single round bamboo culm wrapping U, 1 node every 40 cm along V
  - TV_BambooSlat   (2.0 x 2.0 m, 1024 px/m at 2048): split-bamboo wall panels with horizontal rattan lashings
  - TV_Mud          (2.0 x 2.0 m, 1024 px/m at 2048): hand-smeared wattle-and-daub plaster, straw, fine cracks, wattle patches
  - TV_CarvedWood   (2.0 x 2.0 m, 1024 px/m at 2048): 6-band V-gouge carved hardwood trim sheet with recess pigments
  - TV_Timber       (2.0 x 2.0 m, 1024 px/m at 2048): plain weathered split/adzed tropical hardwood planks & logs
  - TV_WovenMat     (1.0 x 1.0 m, 2048 px/m at 2048): fine pandanus 2/2 diamond-twill woven mat with subtle dye
  - TV_WovenMatOpen (1.0 x 1.0 m, 2048 px/m at 2048): coarse split-rattan paired basketweave wall screen

Outputs per material:
  <Mat>_BaseColor.png  (8-bit sRGB)
  <Mat>_Normal.png     (8-bit linear OpenGL tangent-space, +Y up)
  <Mat>_ORM.png        (8-bit linear: R=AO, G=Roughness, B=Metallic)
  <Mat>_Height.png     (16-bit linear greyscale)
  <Mat>_Mask.png       (8-bit RGBA linear: R=Tint, G=Grime, B=EdgeWear, A=Wet)
Plus:
  tile_sizes.json      (material name -> real-world tile size in metres)

Usage:
  python make_textures.py --out DIR --size 2048 [--seed 42] [--materials ALL] [--workers 4]
"""

from __future__ import annotations

import argparse
import concurrent.futures
import json
import math
import os
import time
from typing import Dict, List, Tuple

import numpy as np
from PIL import Image


# Real-world tile dimensions in metres (width_m, height_m)
MATERIAL_TILE_METRES: Dict[str, Tuple[float, float]] = {
    "TV_Thatch": (2.0, 2.0),
    "TV_Bamboo": (0.4, 0.4),
    "TV_BambooSlat": (2.0, 2.0),
    "TV_Mud": (2.0, 2.0),
    "TV_CarvedWood": (2.0, 2.0),
    "TV_Timber": (2.0, 2.0),
    "TV_WovenMat": (1.0, 1.0),
    "TV_WovenMatOpen": (1.0, 1.0),
}

ALL_MATERIALS: List[str] = list(MATERIAL_TILE_METRES.keys())


# ---------------------------------------------------------------------------
# Periodic noise, math & PBR map helpers (100% wrap-around seamless)
# ---------------------------------------------------------------------------

def smoothstep(edge0: float, edge1: float, x: np.ndarray) -> np.ndarray:
    t = np.clip((x - edge0) / (edge1 - edge0 + 1e-8), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def quintic(t: np.ndarray) -> np.ndarray:
    return t * t * t * (t * (t * 6.0 - 15.0) + 10.0)


def lerp(a: np.ndarray | float, b: np.ndarray | float, t: np.ndarray | float) -> np.ndarray:
    return a + (b - a) * t


def linear_to_srgb(lin: np.ndarray) -> np.ndarray:
    c = np.clip(lin, 0.0, 1.0)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1.0 / 2.4) - 0.055)


def make_uv(size: int) -> Tuple[np.ndarray, np.ndarray]:
    """Return (u, v) grids in [0, 1), u left->right (+X), v bottom->top (+Y)."""
    lin = np.arange(size, dtype=np.float32) / float(size)
    u = np.broadcast_to(lin[None, :], (size, size)).copy()
    v_col = (size - 1 - np.arange(size, dtype=np.float32)) / float(size)
    v = np.broadcast_to(v_col[:, None], (size, size)).copy()
    return u, v


def periodic_value_noise(
    u: np.ndarray,
    v: np.ndarray,
    freq_u: int,
    freq_v: int,
    rng: np.random.Generator,
) -> np.ndarray:
    """Exact wrap-around periodic value noise with quintic interpolation."""
    fu = max(1, int(freq_u))
    fv = max(1, int(freq_v))
    grid = rng.random((fv, fu), dtype=np.float32)

    su = np.mod(u, 1.0) * fu
    sv = np.mod(v, 1.0) * fv
    iu0 = np.floor(su).astype(np.int32) % fu
    iv0 = np.floor(sv).astype(np.int32) % fv
    iu1 = (iu0 + 1) % fu
    iv1 = (iv0 + 1) % fv

    tu = quintic(su - np.floor(su))
    tv = quintic(sv - np.floor(sv))

    c00 = grid[iv0, iu0]
    c10 = grid[iv0, iu1]
    c01 = grid[iv1, iu0]
    c11 = grid[iv1, iu1]

    x0 = c00 + (c10 - c00) * tu
    x1 = c01 + (c11 - c01) * tu
    return (x0 + (x1 - x0) * tv).astype(np.float32)


def periodic_fbm(
    u: np.ndarray,
    v: np.ndarray,
    base_fu: int,
    base_fv: int,
    octaves: int,
    rng: np.random.Generator,
    persistence: float = 0.5,
    lacunarity: int = 2,
) -> np.ndarray:
    """Multi-octave periodic fractal Brownian motion in [0, 1]."""
    total = np.zeros_like(u, dtype=np.float32)
    amp = 1.0
    norm = 0.0
    fu, fv = int(base_fu), int(base_fv)
    size = u.shape[0]
    for _ in range(octaves):
        if fu > size // 2 and fv > size // 2:
            break
        n = periodic_value_noise(u, v, min(fu, size // 2), min(fv, size // 2), rng)
        total += n * amp
        norm += amp
        amp *= persistence
        fu *= lacunarity
        fv *= lacunarity
    return total / max(norm, 1e-6)


def periodic_voronoi(
    u: np.ndarray,
    v: np.ndarray,
    nx: int,
    ny: int,
    rng: np.random.Generator,
    jitter: float = 0.85,
) -> Tuple[np.ndarray, np.ndarray, np.ndarray]:
    """Periodic 2D Voronoi returning (f1, edge_dist = f2 - f1, cell_hash)."""
    pts_x = (
        np.arange(nx, dtype=np.float32)[None, :]
        + 0.5
        + (rng.random((ny, nx), dtype=np.float32) - 0.5) * jitter
    )
    pts_y = (
        np.arange(ny, dtype=np.float32)[:, None]
        + 0.5
        + (rng.random((ny, nx), dtype=np.float32) - 0.5) * jitter
    )
    cell_val = rng.random((ny, nx), dtype=np.float32)

    su = np.mod(u, 1.0) * nx
    sv = np.mod(v, 1.0) * ny
    iu = np.floor(su).astype(np.int32) % nx
    iv = np.floor(sv).astype(np.int32) % ny

    f1 = np.full_like(u, 1e6, dtype=np.float32)
    f2 = np.full_like(u, 1e6, dtype=np.float32)
    cid = np.zeros_like(u, dtype=np.float32)

    for dy in (-1, 0, 1):
        ny_i = (iv + dy) % ny
        wrap_y = ((iv + dy) - ny_i).astype(np.float32)
        for dx in (-1, 0, 1):
            nx_i = (iu + dx) % nx
            wrap_x = ((iu + dx) - nx_i).astype(np.float32)
            px = pts_x[ny_i, nx_i] + wrap_x
            py = pts_y[ny_i, nx_i] + wrap_y
            dist = np.sqrt((su - px) ** 2 + (sv - py) ** 2)

            closer1 = dist < f1
            closer2 = (~closer1) & (dist < f2)
            f2 = np.where(closer1, f1, np.where(closer2, dist, f2))
            f1 = np.where(closer1, dist, f1)
            cid = np.where(closer1, cell_val[ny_i, nx_i], cid)

    edge = np.clip(f2 - f1, 0.0, 1.5)
    return f1, edge, cid


def periodic_gaussian_blur(img: np.ndarray, sigma_px: float) -> np.ndarray:
    """Exact wrap-around Gaussian blur via real 2D FFT."""
    if sigma_px <= 0.1:
        return img.copy()
    h, w = img.shape
    fy = np.fft.fftfreq(h).astype(np.float32)
    fx = np.fft.rfftfreq(w).astype(np.float32)
    kernel = np.exp(-2.0 * (math.pi ** 2) * (sigma_px ** 2) * (fy[:, None] ** 2 + fx[None, :] ** 2))
    spec = np.fft.rfft2(img.astype(np.float32))
    return np.fft.irfft2(spec * kernel, s=(h, w)).astype(np.float32)


def height_to_normal(height: np.ndarray, strength: float, tile_size_m: float = 2.0) -> np.ndarray:
    """Convert periodic height [0, 1] to OpenGL tangent-space normal (+Y up), returned in [0, 1] RGB."""
    size = height.shape[0]
    scale = strength * (size / 512.0) * (2.0 / max(tile_size_m, 0.25))

    h_l = np.roll(height, 1, axis=1)
    h_r = np.roll(height, -1, axis=1)
    h_u = np.roll(height, 1, axis=0)   # row - 1 = +Y in OpenGL
    h_d = np.roll(height, -1, axis=0)  # row + 1 = -Y in OpenGL
    h_ul = np.roll(h_u, 1, axis=1)
    h_ur = np.roll(h_u, -1, axis=1)
    h_dl = np.roll(h_d, 1, axis=1)
    h_dr = np.roll(h_d, -1, axis=1)

    dx = ((3.0 * h_ur + 10.0 * h_r + 3.0 * h_dr) - (3.0 * h_ul + 10.0 * h_l + 3.0 * h_dl)) / 32.0
    dy_row = ((3.0 * h_dl + 10.0 * h_d + 3.0 * h_dr) - (3.0 * h_ul + 10.0 * h_u + 3.0 * h_ur)) / 32.0

    nx = -dx * scale
    ny = dy_row * scale
    nz = np.ones_like(height, dtype=np.float32)
    inv_len = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz + 1e-8)
    nx *= inv_len
    ny *= inv_len
    nz *= inv_len

    out = np.empty((size, size, 3), dtype=np.float32)
    out[..., 0] = nx * 0.5 + 0.5
    out[..., 1] = ny * 0.5 + 0.5
    out[..., 2] = nz * 0.5 + 0.5
    return np.clip(out, 0.0, 1.0)


def height_to_ao(height: np.ndarray, strength: float = 1.8) -> np.ndarray:
    """Multi-scale periodic cavity ambient occlusion from height in [0, 1]."""
    size = height.shape[0]
    s1 = max(1.5, size * 0.004)
    s2 = max(4.0, size * 0.014)
    s3 = max(10.0, size * 0.036)
    b1 = periodic_gaussian_blur(height, s1)
    b2 = periodic_gaussian_blur(height, s2)
    b3 = periodic_gaussian_blur(height, s3)
    occ = (
        0.45 * np.maximum(0.0, b1 - height)
        + 0.35 * np.maximum(0.0, b2 - height)
        + 0.20 * np.maximum(0.0, b3 - height)
    )
    ao = 1.0 - np.clip(occ * strength * 4.5, 0.0, 0.85)
    return np.clip(ao, 0.12, 1.0).astype(np.float32)


def height_edge_wear(height: np.ndarray, gain: float = 4.0) -> np.ndarray:
    """Convexity/curvature mask highlighting exposed edges & raised relief ridges."""
    size = height.shape[0]
    blur = periodic_gaussian_blur(height, max(1.5, size * 0.008))
    return np.clip((height - blur) * gain + 0.15, 0.0, 1.0).astype(np.float32)


def save_material(
    out_dir: str,
    name: str,
    base_color_lin: np.ndarray,
    normal_rgb: np.ndarray,
    ao: np.ndarray,
    roughness: np.ndarray,
    metallic: np.ndarray,
    height: np.ndarray,
    mask_rgba: np.ndarray,
) -> None:
    os.makedirs(out_dir, exist_ok=True)

    bc_srgb = np.round(linear_to_srgb(base_color_lin) * 255.0).astype(np.uint8)
    Image.fromarray(bc_srgb).save(os.path.join(out_dir, f"{name}_BaseColor.png"))

    n_u8 = np.round(np.clip(normal_rgb, 0.0, 1.0) * 255.0).astype(np.uint8)
    Image.fromarray(n_u8).save(os.path.join(out_dir, f"{name}_Normal.png"))

    orm = np.stack([ao, roughness, metallic], axis=-1)
    orm_u8 = np.round(np.clip(orm, 0.0, 1.0) * 255.0).astype(np.uint8)
    Image.fromarray(orm_u8).save(os.path.join(out_dir, f"{name}_ORM.png"))

    h16 = np.round(np.clip(height, 0.0, 1.0) * 65535.0).astype(np.uint16)
    Image.fromarray(h16).save(os.path.join(out_dir, f"{name}_Height.png"))

    m_u8 = np.round(np.clip(mask_rgba, 0.0, 1.0) * 255.0).astype(np.uint8)
    Image.fromarray(m_u8).save(os.path.join(out_dir, f"{name}_Mask.png"))


# ---------------------------------------------------------------------------
# 1. TV_Thatch — Irregular ragged attap palm-leaf & grass thatch (2.0 x 2.0 m)
# ---------------------------------------------------------------------------

def gen_thatch(size: int, seed: int) -> Tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
    rng = np.random.default_rng(seed ^ 0x11A7C401)
    u, v = make_uv(size)

    # Non-uniform overlapping thatch courses + staggered overlapping attap panels
    # Evaluate 2 overlapping shingle strata (front panel + tucked under-layer) with irregular frayed fringes
    courses = 6
    panels_u = 5

    # Strongly varied vertical course positions (wavy bundles + uneven bundle lengths)
    course_warp_low = (periodic_fbm(u, v, 3, 3, 3, rng) - 0.5) * 0.85
    course_warp_mid = (periodic_fbm(u, v, 11, 5, 3, rng) - 0.5) * 0.55
    course_warp_fray = (periodic_fbm(u, v, 56, 6, 3, rng) - 0.5) * 0.42

    # Base periodic course coordinate with uneven vertical stretching
    v_stretched = v + 0.045 * np.sin(v * 2.0 * math.pi) - 0.025 * np.cos(v * 4.0 * math.pi)
    v_course_space = v_stretched * courses + course_warp_low + course_warp_mid

    # Panel index along U staggered by half a panel per course so attap mats step naturally
    raw_ci = np.floor(v_course_space).astype(np.int32) % courses
    panel_stagger = (raw_ci.astype(np.float32) * 0.43) % 1.0
    pu_space = np.mod(u + panel_stagger + (periodic_fbm(u, v, 5, 4, 2, rng) - 0.5) * 0.06, 1.0) * panels_u
    panel_idx = np.floor(pu_space).astype(np.int32) % panels_u
    panel_u = pu_space - np.floor(pu_space)

    # Per-(course, panel) overhang droop and hue/age hash
    p_droop_tbl = rng.uniform(-0.24, 0.28, (courses, panels_u)).astype(np.float32)
    p_age_tbl = rng.random((courses, panels_u)).astype(np.float32)
    p_shift_tbl = rng.random((courses, panels_u)).astype(np.float32)

    panel_droop = p_droop_tbl[raw_ci, panel_idx]
    panel_age = p_age_tbl[raw_ci, panel_idx]
    panel_shift = p_shift_tbl[raw_ci, panel_idx]

    # Smooth horizontal transition between neighbouring panels so bundles overlap softly, not hard rectangles
    panel_edge_soft = smoothstep(0.0, 0.14, panel_u) * smoothstep(0.0, 0.14, 1.0 - panel_u)
    ragged_v = v_course_space + panel_droop * panel_edge_soft + course_warp_fray
    course_idx = np.floor(ragged_v).astype(np.int32) % courses
    course_t = ragged_v - np.floor(ragged_v)  # 0 at frayed lower butt tip -> 1 tucked under upper layer
    course_hash = rng.random(courses).astype(np.float32)[course_idx]

    # Multi-layer splayed individual palm leaflets & dried grass strands (periodic integer skews)
    sway = (periodic_fbm(u, v, 5, 5, 3, rng) - 0.5) * 0.042
    u0 = np.mod(u + sway + panel_shift * 0.25 + course_hash * 0.31, 1.0)
    u_l1 = np.mod(u0 + v * (1.0 / 6.0), 1.0)
    u_r1 = np.mod(u0 - v * (1.0 / 6.0), 1.0)
    u_l2 = np.mod(u0 + v * (2.0 / 6.0), 1.0)
    u_r2 = np.mod(u0 - v * (2.0 / 6.0), 1.0)

    bundle_clumps = periodic_fbm(u0, v, 24, 5, 3, rng)
    strands_c = periodic_fbm(u0, v, 150, 9, 3, rng)
    strands_l1 = periodic_fbm(u_l1, v, 170, 11, 2, rng)
    strands_r1 = periodic_fbm(u_r1, v, 170, 11, 2, rng)
    strands_fine = periodic_fbm(u_l2, v, 240, 16, 2, rng) * 0.5 + periodic_fbm(u_r2, v, 240, 16, 2, rng) * 0.5

    # Crisp fibrous midribs & frayed loose leaf strands
    blade_ridge = np.maximum(
        np.power(np.clip(strands_c * 1.12, 0.0, 1.0), 1.45),
        0.92 * np.maximum(
            np.power(np.clip(strands_l1 * 1.08, 0.0, 1.0), 1.55),
            np.power(np.clip(strands_r1 * 1.08, 0.0, 1.0), 1.55),
        ),
    )
    blade_ridge = np.clip(blade_ridge * 0.78 + strands_fine * 0.28, 0.0, 1.0)

    # Frayed comb-like lower edge: strands extend unevenly below the course line
    strand_fringe = (blade_ridge - 0.45) * 0.36 + (bundle_clumps - 0.5) * 0.22
    frayed_t = course_t + strand_fringe
    fringe_alpha = smoothstep(-0.04, 0.16, frayed_t)
    tucked_slope = lerp(0.84, 0.24, np.power(np.clip(course_t, 0.0, 1.0), 0.75))

    # Secondary under-layer peeking through gaps between frayed leaf ends
    under_strands = periodic_fbm(np.mod(u + 0.37, 1.0), np.mod(v + 0.19, 1.0), 140, 12, 3, rng)
    under_h = 0.20 + under_strands * 0.26

    top_h = tucked_slope * 0.44 + bundle_clumps * 0.20 + blade_ridge * 0.36
    height = lerp(under_h, top_h, fringe_alpha)
    height = np.clip(height, 0.0, 1.0).astype(np.float32)

    # Irregular undercut shadows, rain streaks, sun-bleached silver patches & green-black moss
    undercut = smoothstep(0.62, 1.0, course_t) * lerp(0.55, 1.0, bundle_clumps)
    bleach_patch = smoothstep(0.42, 0.80, periodic_fbm(u, v, 4, 4, 4, rng))
    rain_streak = periodic_fbm(u, v, 10, 3, 4, rng)
    moss_blob = periodic_fbm(u, v, 7, 7, 4, rng)
    moss_mask = np.clip(
        (undercut * 0.75 + (1.0 - fringe_alpha) * 0.45 + smoothstep(0.58, 0.85, rain_streak) * 0.35)
        * smoothstep(0.46, 0.74, moss_blob),
        0.0,
        1.0,
    )

    # Grounded tropical palm-thatch albedo (linear): silver-grey sun-bleached tops, golden-tan strands,
    # russet dried fronds, weathered dark brown shade lines, green-black humid moss
    col_silver_bleach = np.array([0.36, 0.34, 0.28], dtype=np.float32)
    col_straw_gold = np.array([0.24, 0.165, 0.075], dtype=np.float32)
    col_russet = np.array([0.165, 0.092, 0.042], dtype=np.float32)
    col_weathered_brown = np.array([0.098, 0.068, 0.038], dtype=np.float32)
    col_dark_trough = np.array([0.022, 0.017, 0.010], dtype=np.float32)
    col_moss_dark = np.array([0.024, 0.048, 0.014], dtype=np.float32)

    strand_tone = np.clip(
        blade_ridge * 0.56 + (1.0 - course_t) * 0.22 + (panel_age - 0.5) * 0.26 + (strands_fine - 0.5) * 0.20,
        0.0,
        1.0,
    )
    russet_mix = smoothstep(0.45, 0.80, periodic_fbm(u0, v, 48, 12, 2, rng)) * (1.0 - bleach_patch * 0.6)
    base = lerp(col_weathered_brown[None, None, :], col_straw_gold[None, None, :], smoothstep(0.16, 0.66, strand_tone)[..., None])
    base = lerp(base, col_russet[None, None, :], (russet_mix * 0.45)[..., None])
    # Sun-bleached silver-grey on proud upper strands & exposed weathered patches
    silver_amt = smoothstep(0.50, 0.86, strand_tone) * (0.40 + 0.60 * bleach_patch) * (1.0 - undercut * 0.72)
    base = lerp(base, col_silver_bleach[None, None, :], np.clip(silver_amt, 0.0, 0.88)[..., None])

    stain = smoothstep(0.36, 0.76, rain_streak) * 0.50
    shadow_f = lerp(1.0, 0.24, undercut) * lerp(0.40, 1.0, fringe_alpha) * (1.0 - stain * 0.46)
    base = lerp(col_dark_trough[None, None, :], base, shadow_f[..., None])
    base = lerp(base, col_moss_dark[None, None, :], np.clip(moss_mask * 0.90, 0.0, 0.92)[..., None])

    normal = height_to_normal(height, strength=5.4, tile_size_m=2.0)
    ao = np.clip(height_to_ao(height, strength=2.5) * lerp(1.0, 0.34, undercut) * lerp(0.55, 1.0, fringe_alpha), 0.10, 1.0)
    roughness = np.clip(0.84 + (1.0 - blade_ridge) * 0.10 + moss_mask * 0.06, 0.76, 0.98).astype(np.float32)
    metallic = np.zeros_like(height, dtype=np.float32)

    tint_m = np.clip((1.0 - undercut * 0.72) * (1.0 - moss_mask * 0.85) * 0.85, 0.0, 1.0)
    grime_m = np.clip(undercut * 0.75 + moss_mask * 0.78 + stain * 0.52, 0.0, 1.0)
    wear_m = np.clip(silver_amt * 0.85 + smoothstep(0.62, 0.92, blade_ridge) * 0.35, 0.0, 1.0)
    wet_m = np.clip(0.32 + moss_mask * 0.35, 0.0, 1.0)
    mask = np.stack([tint_m, grime_m, wear_m, wet_m], axis=-1).astype(np.float32)

    return base, normal, ao, roughness, metallic, height, mask


# ---------------------------------------------------------------------------
# 2. TV_Bamboo — Single round culm wrapping U, 1 node per 0.4 m V (0.4 x 0.4 m)
# ---------------------------------------------------------------------------

def gen_bamboo(size: int, seed: int) -> Tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
    rng = np.random.default_rng(seed ^ 0x22BA0002)
    u, v = make_uv(size)

    # Single culm circumference across U [0,1) -> wraps smoothly with ZERO inter-culm gap!
    # 1 nodal ring at v = 0.50 (40 cm internode when tile_size = 0.4 m).
    node_wave = (periodic_fbm(u, v, 4, 2, 2, rng) - 0.5) * 0.014
    vp = np.mod(v + node_wave, 1.0)
    d_node = np.abs(vp - 0.5)

    # Realistic bamboo nodal diaphragm: slight internode swell + double ridge + crisp sheath scar groove
    ridge_hi = np.exp(-((vp - 0.532) / 0.016) ** 2)
    ridge_lo = np.exp(-((vp - 0.472) / 0.018) ** 2)
    node_groove = np.exp(-((vp - 0.502) / 0.0085) ** 2)
    collar_band = np.exp(-((vp - 0.432) / 0.032) ** 2)
    node_swell = np.exp(-(d_node / 0.095) ** 2) * 0.14
    # Subtle concave internode waist halfway between nodes
    internode_bow = 0.04 * np.cos((vp - 0.5) * 2.0 * math.pi)

    # Fine vertical vascular striations wrapping seamlessly around U
    fibres_fine = periodic_fbm(u, v, 140, 6, 3, rng)
    fibres_coarse = periodic_fbm(u, v, 36, 4, 3, rng)
    mottle = periodic_fbm(u, v, 5, 5, 4, rng)
    speckle = smoothstep(0.68, 0.90, periodic_fbm(u, v, 24, 24, 3, rng))

    # Subtle short localized surface check (never a full-length seam line)
    check_u = np.abs(np.mod(u - 0.32 + 0.5, 1.0) - 0.5)
    check_v = np.exp(-((vp - 0.24) / 0.11) ** 2)
    hairline = (1.0 - smoothstep(0.0, 0.005, check_u)) * check_v * smoothstep(0.52, 0.78, mottle) * 0.45

    height = np.clip(
        0.48
        + internode_bow
        + node_swell
        + ridge_hi * 0.22
        + ridge_lo * 0.18
        - node_groove * 0.16
        + (fibres_fine - 0.5) * 0.048
        + (fibres_coarse - 0.5) * 0.036
        - hairline * 0.08,
        0.0,
        1.0,
    ).astype(np.float32)

    # Natural cured tropical bamboo rind: olive-sage green to warm golden-honey & sun-dried straw
    col_olive = np.array([0.165, 0.205, 0.072], dtype=np.float32)
    col_honey = np.array([0.295, 0.220, 0.088], dtype=np.float32)
    col_straw = np.array([0.335, 0.265, 0.135], dtype=np.float32)
    col_node_dark = np.array([0.085, 0.060, 0.028], dtype=np.float32)
    col_silica = np.array([0.42, 0.39, 0.29], dtype=np.float32)
    col_mildew = np.array([0.052, 0.048, 0.028], dtype=np.float32)

    skin_var = np.clip(mottle * 0.65 + fibres_coarse * 0.35, 0.0, 1.0)
    base = lerp(col_olive[None, None, :], col_honey[None, None, :], smoothstep(0.22, 0.65, skin_var)[..., None])
    base = lerp(base, col_straw[None, None, :], smoothstep(0.62, 0.92, skin_var)[..., None])
    base *= lerp(0.84, 1.14, fibres_fine)[..., None]

    # Soft powdery silica wax collar directly beneath the node + warm dark brown node ring groove
    silica_amt = collar_band * (0.28 + 0.38 * mottle) * lerp(0.6, 1.0, periodic_fbm(u, v, 18, 6, 2, rng))
    base = lerp(base, col_silica[None, None, :], np.clip(silica_amt, 0.0, 0.58)[..., None])
    base = lerp(
        base,
        col_node_dark[None, None, :],
        np.clip(node_groove * 0.72 + ridge_hi * 0.28 + ridge_lo * 0.20 + hairline * 0.55, 0.0, 0.85)[..., None],
    )
    # Humid tropical mildew spots concentrated near node collar
    mildew_amt = speckle * (0.28 + 0.55 * np.exp(-(d_node / 0.16) ** 2))
    base = lerp(base, col_mildew[None, None, :], np.clip(mildew_amt, 0.0, 0.65)[..., None])

    # Keep normal scale balanced for 0.4 m tile size
    normal = height_to_normal(height, strength=1.5, tile_size_m=0.4)
    ao = np.clip(height_to_ao(height, strength=2.0) * (1.0 - node_groove * 0.55) * (1.0 - hairline * 0.45), 0.14, 1.0)
    roughness = np.clip(
        0.30 + mottle * 0.14 + (ridge_hi + ridge_lo) * 0.36 + collar_band * 0.32 + mildew_amt * 0.30,
        0.24,
        0.92,
    ).astype(np.float32)
    metallic = np.zeros_like(height, dtype=np.float32)

    tint_m = np.clip((1.0 - node_groove * 0.85) * (1.0 - silica_amt * 0.65) * 0.88, 0.0, 1.0)
    grime_m = np.clip(node_groove * 0.82 + mildew_amt * 0.72 + collar_band * 0.25 + hairline * 0.75, 0.0, 1.0)
    wear_m = np.clip((ridge_hi + ridge_lo) * 0.82 + fibres_coarse * 0.18, 0.0, 1.0)
    wet_m = np.clip(0.84 * (1.0 - node_groove * 0.35) * (1.0 - collar_band * 0.35), 0.25, 0.90)
    mask = np.stack([tint_m, grime_m, wear_m, wet_m], axis=-1).astype(np.float32)

    return base, normal, ao, roughness, metallic, height, mask


# ---------------------------------------------------------------------------
# 3. TV_BambooSlat — Split-bamboo wall panel with horizontal rattan lashings
# ---------------------------------------------------------------------------

def gen_bamboo_slat(size: int, seed: int) -> Tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
    rng = np.random.default_rng(seed ^ 0x3351A703)
    u, v = make_uv(size)

    # 24 vertical flattened split-bamboo slats across 2.0 m (~8.3 cm each)
    slats = 24
    u_jitter = u + (periodic_fbm(u, v, 24, 4, 2, rng) - 0.5) * 0.0045
    slat_pos = np.mod(u_jitter, 1.0) * slats
    slat_idx = np.floor(slat_pos).astype(np.int32) % slats
    slat_u = slat_pos - np.floor(slat_pos)

    slat_tone = rng.random(slats).astype(np.float32)[slat_idx]
    slat_inner = (rng.random(slats) < 0.30).astype(np.float32)[slat_idx]
    slat_h_off = (rng.random(slats).astype(np.float32) - 0.5)[slat_idx] * 0.08
    slat_node_v = rng.random(slats).astype(np.float32)[slat_idx]

    dx = (slat_u - 0.5) * 2.0
    slat_arch = np.sqrt(np.clip(1.0 - dx * dx * 0.68, 0.0, 1.0)) * 0.36 + 0.24
    slat_mask = smoothstep(0.0, 0.11, 1.0 - np.abs(dx))

    node_phase = np.mod(v * 5.0 + slat_node_v, 1.0)
    node_scar = np.exp(-((node_phase - 0.5) / 0.020) ** 2)

    fibres = periodic_fbm(u, v, 192, 10, 3, rng)
    splits = smoothstep(0.84, 0.95, periodic_fbm(u, v, 96, 4, 2, rng)) * 0.16

    slat_height = np.clip((slat_arch + slat_h_off + node_scar * 0.075 + (fibres - 0.5) * 0.04 - splits) * slat_mask, 0.0, 1.0)

    # 4 slender horizontal twin-strip smoked-rattan binding bands with tight diagonal cross-lashings
    rails = 4
    rail_v = np.mod(v * rails + 0.12, 1.0)
    d_rail = np.abs(rail_v - 0.5)
    d_strip = np.minimum(np.abs(rail_v - 0.472), np.abs(rail_v - 0.528))
    rail_band = smoothstep(0.026, 0.014, d_strip)
    rail_arch = np.sqrt(np.clip(1.0 - (d_strip / 0.026) ** 2, 0.0, 1.0))
    rail_shadow = smoothstep(0.095, 0.042, d_rail) * (1.0 - rail_band)

    lash_u = np.mod(slat_pos * 0.5, 1.0)
    lash_wrap = smoothstep(0.16, 0.07, np.abs(lash_u - 0.5)) * smoothstep(0.075, 0.048, d_rail)
    lash_braid = 0.5 + 0.5 * np.sin((u * slats * 6.0 + v * rails * 16.0) * math.pi * 2.0)

    rail_height = np.clip(0.62 + rail_arch * 0.24 + lash_wrap * (0.08 + lash_braid * 0.05), 0.0, 1.0)
    band_blend = np.maximum(rail_band, lash_wrap * 0.96)
    height = np.where(band_blend > 0.05, lerp(slat_height, rail_height, band_blend), slat_height).astype(np.float32)

    col_rind_a = np.array([0.26, 0.19, 0.082], dtype=np.float32)
    col_rind_b = np.array([0.16, 0.14, 0.062], dtype=np.float32)
    col_pith = np.array([0.36, 0.28, 0.15], dtype=np.float32)
    col_rattan = np.array([0.095, 0.058, 0.028], dtype=np.float32)
    col_rattan_hi = np.array([0.16, 0.105, 0.052], dtype=np.float32)
    col_gap = np.array([0.018, 0.014, 0.008], dtype=np.float32)

    weather = periodic_fbm(u, v, 8, 8, 4, rng)
    slat_col = lerp(col_rind_b[None, None, :], col_rind_a[None, None, :], slat_tone[..., None])
    slat_col = lerp(slat_col, col_pith[None, None, :], (slat_inner * 0.78)[..., None])
    slat_col *= lerp(0.76, 1.15, fibres)[..., None] * lerp(0.72, 1.10, weather)[..., None]
    slat_col *= lerp(1.0, 0.62, node_scar)[..., None] * lerp(1.0, 0.48, splits * 4.0)[..., None]
    slat_col *= lerp(1.0, 0.52, rail_shadow)[..., None]
    slat_col = lerp(col_gap[None, None, :], slat_col, slat_mask[..., None])

    rail_col = lerp(col_rattan[None, None, :], col_rattan_hi[None, None, :], np.clip(rail_arch * 0.7 + lash_braid * 0.3, 0.0, 1.0)[..., None])
    base = lerp(slat_col, rail_col, band_blend[..., None])

    normal = height_to_normal(height, strength=4.6, tile_size_m=2.0)
    ao = np.clip(height_to_ao(height, strength=2.2) * lerp(0.18, 1.0, np.maximum(slat_mask, band_blend)) * lerp(1.0, 0.58, rail_shadow), 0.10, 1.0)
    roughness = np.clip(lerp(0.45, 0.76, slat_inner) + (1.0 - weather) * 0.14 + band_blend * 0.24 + (1.0 - slat_mask) * 0.35, 0.36, 0.95).astype(np.float32)
    metallic = np.zeros_like(height, dtype=np.float32)

    tint_m = np.clip(slat_mask * (1.0 - band_blend * 0.88) * 0.85, 0.0, 1.0)
    grime_m = np.clip((1.0 - slat_mask) * 0.92 + (1.0 - weather) * 0.52 + rail_shadow * 0.65 + lash_wrap * 0.40, 0.0, 1.0)
    wear_m = np.clip(height_edge_wear(height, 4.0) + band_blend * 0.35, 0.0, 1.0)
    wet_m = np.clip(lerp(0.62, 0.38, slat_inner) * slat_mask, 0.0, 1.0)
    mask = np.stack([tint_m, grime_m, wear_m, wet_m], axis=-1).astype(np.float32)

    return base, normal, ao, roughness, metallic, height, mask


# ---------------------------------------------------------------------------
# 4. TV_Mud — Hand-pressed wattle-and-daub plaster with fine cracks, rain runs
#             & spalled patches showing woven twig wattle underneath (2.0x2.0m)
# ---------------------------------------------------------------------------

def gen_mud(size: int, seed: int) -> Tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
    rng = np.random.default_rng(seed ^ 0x4400D004)
    u, v = make_uv(size)

    # Broad non-repeating hand-daubed lumps + sweeping palm/finger smears
    broad = periodic_fbm(u, v, 3, 3, 4, rng) * 0.55 + periodic_fbm(u, v, 5, 5, 3, rng) * 0.45
    w_u = (periodic_fbm(u, v, 4, 5, 3, rng) - 0.5) * 0.22
    w_v = (periodic_fbm(u, v, 5, 4, 3, rng) - 0.5) * 0.22
    smears_a = periodic_fbm(u + w_u, v + w_v, 7, 26, 3, rng)
    smears_b = periodic_fbm(u - w_v * 0.75, v + w_u * 0.75, 24, 7, 3, rng)
    smear_blend = smoothstep(0.30, 0.70, periodic_fbm(u, v, 3, 4, 2, rng))
    smears = lerp(smears_a, smears_b, smear_blend)
    finger_grooves = np.sin((u + w_u * 1.6) * 28.0 * math.pi + (v + w_v * 1.6) * 16.0 * math.pi) * 0.5 + 0.5
    finger_mask = smoothstep(0.42, 0.78, smears)

    grit = periodic_fbm(u, v, 72, 72, 4, rng)
    pebbles = smoothstep(0.84, 0.96, periodic_fbm(u, v, 46, 46, 2, rng))

    # Fewer, finer, shallower shrinkage cracks (broken up across irregular non-repeating zones)
    cu = u + (periodic_fbm(u, v, 6, 6, 3, rng) - 0.5) * 0.12
    cv = v + (periodic_fbm(u, v, 6, 6, 3, rng) - 0.5) * 0.12
    _, edge_fine1, _ = periodic_voronoi(cu, cv, 10, 10, rng, jitter=0.92)
    _, edge_fine2, _ = periodic_voronoi(cu + 0.37, cv + 0.23, 17, 17, rng, jitter=0.90)
    dry_zone = smoothstep(0.38, 0.72, periodic_fbm(u, v, 3, 4, 3, rng) * 0.55 + periodic_fbm(u, v, 5, 3, 2, rng) * 0.45)
    crack_a = (1.0 - smoothstep(0.0, 0.022, edge_fine1)) * dry_zone
    crack_b = (1.0 - smoothstep(0.0, 0.015, edge_fine2)) * smoothstep(0.45, 0.80, dry_zone) * 0.55
    cracks = np.clip(np.maximum(crack_a, crack_b), 0.0, 1.0)

    # Irregular eroded plaster patch revealing mud-caked woven wattle twigs + faint wattle ghosting
    # Kept organic, mud-dusted and low-contrast so 2x2 tiling never reads as repeating dark spots
    wattle_warp_u = u + (periodic_fbm(u, v, 5, 5, 3, rng) - 0.5) * 0.18
    wattle_warp_v = v + (periodic_fbm(u, v, 5, 5, 3, rng) - 0.5) * 0.18
    erode_field = (
        periodic_fbm(wattle_warp_u, wattle_warp_v, 2, 2, 4, rng) * 0.62
        + periodic_fbm(u, v, 6, 5, 3, rng) * 0.38
    )
    wattle_open = smoothstep(0.67, 0.77, erode_field)
    wattle_ghost = smoothstep(0.54, 0.70, erode_field) * (1.0 - wattle_open)
    plaster_rim = smoothstep(0.63, 0.71, erode_field) * (1.0 - wattle_open)

    # Underlying woven twig / split-bamboo wattle lattice (mud-caked, shallow shadow)
    stakes = 11
    twigs_v = 26
    su_w = np.mod(u + (periodic_fbm(u, v, 6, 6, 2, rng) - 0.5) * 0.014, 1.0) * stakes
    sv_w = np.mod(v + (periodic_fbm(u, v, 6, 6, 2, rng) - 0.5) * 0.012, 1.0) * twigs_v
    iu_w = np.floor(su_w).astype(np.int32) % stakes
    iv_w = np.floor(sv_w).astype(np.int32) % twigs_v
    fu_w = su_w - np.floor(su_w)
    fv_w = sv_w - np.floor(sv_w)

    stake_d = np.abs(fu_w - 0.5) / 0.30
    stake_cyl = np.sqrt(np.clip(1.0 - stake_d * stake_d, 0.0, 1.0))
    stake_m = smoothstep(1.05, 0.72, stake_d)

    twig_d = np.abs(fv_w - 0.5) / 0.42
    twig_cyl = np.sqrt(np.clip(1.0 - twig_d * twig_d, 0.0, 1.0))
    twig_m = smoothstep(1.05, 0.72, twig_d)
    twig_over = ((iu_w + iv_w) % 2) == 0
    twig_arch = 0.5 + 0.5 * np.sin(fu_w * math.pi) * np.where(twig_over, 1.0, -0.45)

    wattle_h = np.maximum(stake_cyl * stake_m * 0.24, (0.24 + twig_arch * 0.12 + twig_cyl * 0.12) * twig_m)
    wattle_h = np.clip(0.24 + wattle_h, 0.20, 0.58)
    wattle_solid = np.maximum(stake_m, twig_m)

    # Embedded chopped straw binder stalks (visible across mud face)
    straw_mask = np.zeros((size, size), dtype=np.float32)
    straw_indent = np.zeros((size, size), dtype=np.float32)
    n_straws = 540
    sx = rng.random(n_straws) * size
    sy = rng.random(n_straws) * size
    s_ang = rng.random(n_straws) * math.pi * 2.0
    s_len = rng.uniform(0.014, 0.038, n_straws) * size
    s_wid = np.maximum(1.0, rng.uniform(0.0014, 0.0028, n_straws) * size)

    steps = max(10, int(size * 0.032))
    t_line = np.linspace(-0.5, 0.5, steps, dtype=np.float32)
    for i in range(n_straws):
        ca = math.cos(float(s_ang[i]))
        sa = math.sin(float(s_ang[i]))
        curve = (t_line * t_line - 0.25) * float(s_len[i]) * 0.16
        px = sx[i] + t_line * s_len[i] * ca - curve * sa
        py = sy[i] + t_line * s_len[i] * sa + curve * ca
        w_rad = max(1, int(round(s_wid[i])))
        ix_base = np.floor(px).astype(np.int32)
        iy_base = np.floor(py).astype(np.int32)
        profile = 1.0 - 0.55 * (2.0 * t_line) ** 2
        for oy in range(-w_rad, w_rad + 1):
            for ox in range(-w_rad, w_rad + 1):
                d2 = float(ox * ox + oy * oy)
                r2 = float(w_rad * w_rad + 0.5)
                if d2 <= r2:
                    val = profile * (1.0 - d2 / (r2 + 0.5))
                    gx = (ix_base + ox) % size
                    gy = (iy_base + oy) % size
                    np.maximum.at(straw_mask, (gy, gx), val)
                elif d2 <= r2 * 2.4:
                    gx = (ix_base + ox) % size
                    gy = (iy_base + oy) % size
                    np.maximum.at(straw_indent, (gy, gx), 0.35)

    straw_mask = np.clip(straw_mask * (1.0 - wattle_open), 0.0, 1.0)

    # Vertical tropical rain runoff & drip channels
    rain_runs = periodic_fbm(u + (periodic_fbm(u, v, 8, 3, 2, rng) - 0.5) * 0.025, v, 18, 2, 4, rng)
    rain_drip = smoothstep(0.56, 0.86, rain_runs)

    mud_height = (
        0.64
        + (broad - 0.5) * 0.24
        + (smears - 0.5) * 0.20
        + (finger_grooves - 0.5) * 0.055 * finger_mask
        + (grit - 0.5) * 0.055
        + pebbles * 0.055
        + plaster_rim * 0.055
        + wattle_ghost * (wattle_h - 0.38) * 0.22
        - rain_drip * 0.042
        - cracks * 0.16
        - straw_indent * 0.04
        + straw_mask * 0.075
    )
    height = np.clip(lerp(mud_height, wattle_h, wattle_open * 0.85), 0.0, 1.0).astype(np.float32)

    # Warm tropical laterite earth clay palette + rain staining + mud-dusted twig wattle
    col_clay_laterite = np.array([0.23, 0.125, 0.068], dtype=np.float32)
    col_clay_ochre = np.array([0.31, 0.195, 0.105], dtype=np.float32)
    col_clay_damp = np.array([0.115, 0.072, 0.042], dtype=np.float32)
    col_crack = np.array([0.085, 0.054, 0.030], dtype=np.float32)
    col_straw = np.array([0.43, 0.32, 0.14], dtype=np.float32)
    col_wattle_wood = np.array([0.20, 0.135, 0.072], dtype=np.float32)
    col_wattle_void = np.array([0.075, 0.048, 0.028], dtype=np.float32)

    tone_var = periodic_fbm(u, v, 4, 4, 4, rng)
    mud_col = lerp(col_clay_laterite[None, None, :], col_clay_ochre[None, None, :], smoothstep(0.24, 0.78, tone_var)[..., None])
    damp_amt = np.clip(smoothstep(0.50, 0.88, 1.0 - broad) * 0.44 + rain_drip * 0.50, 0.0, 0.72)
    mud_col = lerp(mud_col, col_clay_damp[None, None, :], damp_amt[..., None])
    mud_col *= lerp(0.88, 1.12, grit)[..., None] * lerp(0.90, 1.09, smears)[..., None]
    mud_col = lerp(mud_col, col_straw[None, None, :], (straw_mask * 0.86)[..., None])
    mud_col = lerp(mud_col, col_crack[None, None, :], np.clip(cracks * 0.62, 0.0, 0.68)[..., None])

    twig_var = periodic_fbm(u, v, 16, 48, 2, rng)
    wattle_col = lerp(col_wattle_void[None, None, :], col_wattle_wood[None, None, :] * lerp(0.80, 1.20, twig_var)[..., None], wattle_solid[..., None])
    # Mud-dusted twigs blend naturally with surrounding earth plaster
    wattle_col = lerp(wattle_col, mud_col * 0.82, 0.28)

    base = lerp(mud_col, wattle_col, (wattle_open * 0.88)[..., None])

    normal = height_to_normal(height, strength=4.6, tile_size_m=2.0)
    ao = np.clip(
        height_to_ao(height, strength=2.2)
        * (1.0 - cracks * 0.30)
        * lerp(1.0, lerp(0.52, 0.88, wattle_solid), wattle_open),
        0.16,
        1.0,
    )
    roughness = np.clip(0.84 + (1.0 - smears) * 0.09 + cracks * 0.06 - straw_mask * 0.14 - rain_drip * 0.06, 0.64, 0.98).astype(np.float32)
    metallic = np.zeros_like(height, dtype=np.float32)

    tint_m = np.clip((1.0 - cracks * 0.65) * (1.0 - straw_mask * 0.85) * (1.0 - wattle_open * 0.85) * 0.90, 0.0, 1.0)
    grime_m = np.clip(cracks * 0.55 + rain_drip * 0.62 + (1.0 - broad) * 0.42 + wattle_open * 0.78, 0.0, 1.0)
    wear_m = np.clip(height_edge_wear(height, 4.2) + plaster_rim * 0.65 + pebbles * 0.3, 0.0, 1.0)
    wet_m = np.clip(0.52 + rain_drip * 0.20 - straw_mask * 0.30, 0.20, 0.85)
    mask = np.stack([tint_m, grime_m, wear_m, wet_m], axis=-1).astype(np.float32)

    return base, normal, ao, roughness, metallic, height, mask


# ---------------------------------------------------------------------------
# 5. TV_CarvedWood — Deep V-gouge & chisel-faceted hardwood trim sheet (2x2m)
# ---------------------------------------------------------------------------

def gen_carved_wood(size: int, seed: int) -> Tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
    rng = np.random.default_rng(seed ^ 0x55C47ED5)
    u, v = make_uv(size)

    # Hand-carved organic micro-wobble on U/V so reliefs feel hand-chiselled, not CAD-straight
    u_raw, v_raw = u, v
    u = np.mod(u_raw + (periodic_fbm(u_raw, v_raw, 10, 10, 2, rng) - 0.5) * 0.004, 1.0)
    v = np.clip(v_raw + (periodic_fbm(u_raw, v_raw, 10, 10, 2, rng) - 0.5) * 0.003, 0.0, 0.9999)

    # Deep longitudinal tropical hardwood grain + chisel chatter texture
    gw_v = (periodic_fbm(u, v, 6, 12, 3, rng) - 0.5) * 0.075
    gw_u = (periodic_fbm(u, v, 4, 8, 2, rng) - 0.5) * 0.03
    grain_ring = np.sin((v + gw_v) * 56.0 * math.pi + periodic_fbm(u + gw_u, v + gw_v, 8, 24, 3, rng) * 7.5)
    grain_fine = periodic_fbm(u, v, 16, 190, 3, rng)
    wood_pores = smoothstep(0.74, 0.95, periodic_fbm(u, v, 48, 220, 2, rng))
    chisel_chatter = (periodic_fbm(u, v, 72, 24, 2, rng) - 0.5) * 0.075
    wood_micro = (grain_ring * 0.5 + 0.5) * 0.46 + grain_fine * 0.54 - wood_pores * 0.16

    # Helper: V-gouge beveled ridge from distance field (crisp sloped chisel facets, worn peak)
    def bevel_ridge(dist: np.ndarray, half_w: float) -> np.ndarray:
        t = np.clip(1.0 - dist / max(half_w, 1e-4), 0.0, 1.0)
        return np.power(t, 0.82)

    bounds = [0.0, 0.16, 0.34, 0.54, 0.70, 0.86, 1.0]
    carve = np.full_like(u, 0.50, dtype=np.float32)
    pigment_ochre = np.zeros_like(u, dtype=np.float32)
    pigment_lime = np.zeros_like(u, dtype=np.float32)
    pigment_soot = np.zeros_like(u, dtype=np.float32)
    band_groove = np.zeros_like(u, dtype=np.float32)

    for b in bounds[1:-1]:
        band_groove = np.maximum(band_groove, np.exp(-((v - b) / 0.0042) ** 2))
    band_groove = np.maximum(band_groove, np.exp(-(np.minimum(v, 1.0 - v) / 0.0042) ** 2))

    # --- Band 0 [0.00, 0.16]: Deeply gouged braided cable & notched collar molding ---
    m0 = (v >= 0.0) & (v < 0.16)
    bt0 = np.clip((v - 0.0) / 0.16, 0.0, 1.0)
    bdr0 = np.maximum(bevel_ridge(np.abs(bt0 - 0.10), 0.09), bevel_ridge(np.abs(bt0 - 0.90), 0.09))
    strand0 = np.abs(np.sin((u * 14.0 + bt0 * 1.4) * math.pi))
    strand0_b = np.abs(np.sin((u * 14.0 - bt0 * 1.4) * math.pi))
    rope_prof = np.maximum(np.power(strand0, 0.7), np.power(strand0_b, 0.7) * 0.85) * smoothstep(0.14, 0.24, bt0) * smoothstep(0.14, 0.24, 1.0 - bt0)
    c0 = np.clip(np.maximum(bdr0 * 0.88, rope_prof * 0.95), 0.0, 1.0)
    carve = np.where(m0, c0, carve)
    pigment_soot = np.where(m0, np.clip(1.0 - c0 * 1.35, 0.0, 1.0) * 0.90, pigment_soot)

    # --- Band 1 [0.16, 0.34]: Deep V-gouge zigzag chevron & faceted diamond bosses ---
    m1 = (v >= 0.16) & (v < 0.34)
    bt1 = np.clip((v - 0.16) / 0.18, 0.0, 1.0)
    bdr1 = np.maximum(bevel_ridge(np.abs(bt1 - 0.08), 0.08), bevel_ridge(np.abs(bt1 - 0.92), 0.08))
    zig_u = np.mod(u * 10.0, 1.0)
    tri = 1.0 - np.abs(zig_u * 2.0 - 1.0)
    cy1 = (bt1 - 0.12) / 0.76
    d_z1 = np.abs(cy1 - (0.18 + tri * 0.64))
    d_z2 = np.abs(cy1 - (0.82 - tri * 0.64))
    chev = np.maximum(bevel_ridge(d_z1, 0.16), bevel_ridge(d_z2, 0.16))
    # Faceted 4-sided pyramid boss inside each diamond pocket
    d_boss = np.abs(zig_u - 0.5) * 1.5 + np.abs(cy1 - 0.5) * 1.5
    boss = bevel_ridge(d_boss, 0.42)
    c1 = np.clip(np.maximum.reduce([bdr1 * 0.90, chev * 0.95, boss * 0.92]), 0.0, 1.0)
    carve = np.where(m1, c1, carve)
    # Recess pigments: soot in deep gouges, red ochre in diamond hollows
    recess1 = np.clip(1.0 - smoothstep(0.15, 0.58, c1), 0.0, 1.0)
    in_diamond = smoothstep(0.55, 0.32, d_boss)
    pigment_ochre = np.where(m1, recess1 * in_diamond * 0.92, pigment_ochre)
    pigment_soot = np.where(m1, recess1 * (1.0 - in_diamond * 0.75) * 0.88, pigment_soot)

    # --- Band 2 [0.34, 0.54]: Deeply chiselled ancestor-eye & interlocking spiral wave ---
    m2 = (v >= 0.34) & (v < 0.54)
    bt2 = np.clip((v - 0.34) / 0.20, 0.0, 1.0)
    bdr2 = np.maximum(bevel_ridge(np.abs(bt2 - 0.08), 0.075), bevel_ridge(np.abs(bt2 - 0.92), 0.075))
    cell_u2 = np.mod(u * 7.0, 1.0) - 0.5
    cell_v2 = (bt2 - 0.5) * 1.12
    rad = np.sqrt(cell_u2 * cell_u2 + cell_v2 * cell_v2)
    ang = np.arctan2(cell_v2, cell_u2)
    eye_outer = bevel_ridge(np.abs(rad - 0.34), 0.085)
    eye_inner = bevel_ridge(np.abs(rad - 0.17), 0.075)
    eye_boss = bevel_ridge(rad, 0.11)
    # Sweeping gouged spiral arms linking eyes
    spiral_d = np.abs(np.sin(ang + rad * 11.0))
    spiral_r = np.power(np.clip(1.0 - spiral_d, 0.0, 1.0), 0.85) * smoothstep(0.47, 0.32, rad) * smoothstep(0.16, 0.24, rad)
    wave_r = bevel_ridge(np.abs(cell_v2 - 0.22 * np.sin(u * 7.0 * math.pi * 2.0)), 0.095)
    c2 = np.clip(np.maximum.reduce([bdr2 * 0.92, eye_outer * 0.96, eye_inner * 0.94, eye_boss * 0.92, spiral_r * 0.88, wave_r * 0.86]), 0.0, 1.0)
    carve = np.where(m2, c2, carve)
    recess2 = np.clip(1.0 - smoothstep(0.12, 0.54, c2), 0.0, 1.0) * smoothstep(0.08, 0.16, bt2) * smoothstep(0.08, 0.16, 1.0 - bt2)
    pigment_lime = np.where(m2, recess2 * smoothstep(0.24, 0.38, rad) * 0.82, pigment_lime)
    pigment_ochre = np.where(m2, recess2 * smoothstep(0.32, 0.14, rad) * 0.92, pigment_ochre)
    pigment_soot = np.where(m2, recess2 * 0.35, pigment_soot)

    # --- Band 3 [0.54, 0.70]: Deeply undercut sawtooth / dentil bargeboard ---
    m3 = (v >= 0.54) & (v < 0.70)
    bt3 = np.clip((v - 0.54) / 0.16, 0.0, 1.0)
    tooth_u = np.mod(u * 14.0, 1.0)
    tooth_tri = 1.0 - np.abs(tooth_u * 2.0 - 1.0)
    # Beveled triangular teeth protruding downward from upper fascia bar
    tooth_edge = bt3 - (0.44 - tooth_tri * 0.38)
    dentil = smoothstep(-0.04, 0.16, tooth_edge) * (0.72 + 0.28 * bevel_ridge(np.abs(tooth_u - 0.5), 0.50))
    cord_r = bevel_ridge(np.abs(bt3 - 0.78), 0.11) * (0.75 + 0.25 * np.sin((u * 28.0 + bt3 * 10.0) * math.pi * 2.0))
    c3 = np.clip(np.maximum(dentil * 0.92, cord_r * 0.98), 0.0, 1.0)
    carve = np.where(m3, c3, carve)
    recess3 = np.clip(1.0 - smoothstep(0.10, 0.48, c3), 0.0, 1.0)
    pigment_soot = np.where(m3, recess3 * 0.90, pigment_soot)
    pigment_ochre = np.where(m3, bevel_ridge(np.abs(bt3 - 0.58), 0.12) * recess3 * 0.60, pigment_ochre)

    # --- Band 4 [0.70, 0.86]: Ceremonial carved shield & cross-hatch lozenge panel ---
    m4 = (v >= 0.70) & (v < 0.86)
    bt4 = np.clip((v - 0.70) / 0.16, 0.0, 1.0)
    pu4 = np.mod(u * 6.0, 1.0)
    frame4 = np.maximum(
        np.maximum(bevel_ridge(np.abs(bt4 - 0.09), 0.09), bevel_ridge(np.abs(bt4 - 0.91), 0.09)),
        np.maximum(bevel_ridge(pu4, 0.075), bevel_ridge(1.0 - pu4, 0.075)),
    )
    d_loz = np.abs(pu4 - 0.5) * 1.45 + np.abs(bt4 - 0.5) * 1.35
    loz_rim = bevel_ridge(np.abs(d_loz - 0.34), 0.095)
    loz_core = bevel_ridge(d_loz, 0.18)
    # Incised diagonal cross-hatching in outer corners
    hatch = bevel_ridge(np.abs(np.mod((pu4 + bt4) * 5.0, 1.0) - 0.5), 0.28) * smoothstep(0.36, 0.48, d_loz)
    c4 = np.clip(np.maximum.reduce([frame4 * 0.94, loz_rim * 0.96, loz_core * 0.92, hatch * 0.62]), 0.0, 1.0)
    carve = np.where(m4, c4, carve)
    recess4 = np.clip(1.0 - smoothstep(0.14, 0.56, c4), 0.0, 1.0)
    in_loz = smoothstep(0.38, 0.24, d_loz)
    pigment_ochre = np.where(m4, recess4 * in_loz * 0.95, pigment_ochre)
    pigment_lime = np.where(m4, recess4 * (1.0 - in_loz) * 0.75, pigment_lime)
    pigment_soot = np.where(m4, recess4 * (1.0 - in_loz) * 0.45, pigment_soot)

    # --- Band 5 [0.86, 1.00]: Adze-gouged fluted pillar / door-frame molding ---
    m5 = v >= 0.86
    bt5 = np.clip((v - 0.86) / 0.14, 0.0, 1.0)
    bdr5 = np.maximum(bevel_ridge(np.abs(bt5 - 0.10), 0.09), bevel_ridge(np.abs(bt5 - 0.90), 0.09))
    flute_u = np.mod(u * 18.0, 1.0)
    flute_ridge = bevel_ridge(np.abs(flute_u - 0.5), 0.46) * smoothstep(0.10, 0.22, bt5) * smoothstep(0.10, 0.22, 1.0 - bt5)
    adze_f1, _, _ = periodic_voronoi(u, bt5, 16, 3, rng, jitter=0.65)
    c5 = np.clip(np.maximum(bdr5 * 0.90, flute_ridge * 0.85 + adze_f1 * 0.15), 0.0, 1.0)
    carve = np.where(m5, c5, carve)
    recess5 = np.clip(1.0 - smoothstep(0.14, 0.55, c5), 0.0, 1.0)
    pigment_soot = np.where(m5, recess5 * 0.82, pigment_soot)
    pigment_lime = np.where(m5, recess5 * 0.30, pigment_lime)

    # Combine deep carved relief with chisel chatter & continuous hardwood grain
    chatter_on_slopes = chisel_chatter * (1.0 - smoothstep(0.78, 0.96, carve))
    height = np.clip(0.10 + carve * 0.74 + chatter_on_slopes + (wood_micro - 0.45) * 0.12 - band_groove * 0.30, 0.0, 1.0).astype(np.float32)

    # Aged dark tropical ironwood / teak tones + weathered mineral pigments trapped in recesses
    col_wood_deep = np.array([0.052, 0.028, 0.015], dtype=np.float32)
    col_wood_mid = np.array([0.145, 0.080, 0.040], dtype=np.float32)
    col_wood_worn = np.array([0.24, 0.175, 0.115], dtype=np.float32)
    col_ochre = np.array([0.40, 0.100, 0.034], dtype=np.float32)
    col_lime = np.array([0.48, 0.44, 0.35], dtype=np.float32)
    col_soot = np.array([0.022, 0.019, 0.016], dtype=np.float32)

    weather = periodic_fbm(u, v, 9, 9, 4, rng)
    paint_flaking = smoothstep(0.22, 0.74, periodic_fbm(u, v, 18, 18, 3, rng))
    edge_w = height_edge_wear(height, 4.8)

    base = lerp(col_wood_deep[None, None, :], col_wood_mid[None, None, :], np.clip(wood_micro, 0.0, 1.0)[..., None])
    # Worn pale highlights on exposed proud ridges
    ridge_wear = np.clip(edge_w * 0.52 * smoothstep(0.45, 0.85, carve) + weather * 0.12, 0.0, 0.58)
    base = lerp(base, col_wood_worn[None, None, :], ridge_wear[..., None])

    # Mineral pigments cling in carved recesses, scrubbed off proud crests!
    in_recess_keep = (1.0 - smoothstep(0.48, 0.78, carve)) * (1.0 - smoothstep(0.58, 0.88, edge_w) * 0.85) * lerp(0.55, 1.0, paint_flaking)
    base = lerp(base, col_soot[None, None, :], np.clip(pigment_soot * in_recess_keep, 0.0, 0.92)[..., None])
    base = lerp(base, col_ochre[None, None, :], np.clip(pigment_ochre * in_recess_keep, 0.0, 0.92)[..., None])
    base = lerp(base, col_lime[None, None, :], np.clip(pigment_lime * in_recess_keep, 0.0, 0.88)[..., None])
    base *= lerp(1.0, 0.28, band_groove)[..., None]

    normal = height_to_normal(height, strength=6.2, tile_size_m=2.0)
    ao = np.clip(height_to_ao(height, strength=2.6) * (1.0 - band_groove * 0.58), 0.10, 1.0)
    pigment_any = np.clip((pigment_ochre + pigment_lime + pigment_soot) * in_recess_keep, 0.0, 1.0)
    roughness = np.clip(0.52 + (1.0 - wood_micro) * 0.18 + pigment_any * 0.30 - ridge_wear * 0.18, 0.34, 0.95).astype(np.float32)
    metallic = np.zeros_like(height, dtype=np.float32)

    tint_m = np.clip(0.38 + pigment_ochre * in_recess_keep * 0.62 + pigment_lime * in_recess_keep * 0.45, 0.0, 1.0) * (1.0 - band_groove)
    grime_m = np.clip((1.0 - ao) * 1.45 + band_groove * 0.8 + (1.0 - weather) * 0.25, 0.0, 1.0)
    wear_m = np.clip(edge_w, 0.0, 1.0)
    wet_m = np.clip(0.66 - pigment_any * 0.28, 0.25, 0.80)
    mask = np.stack([tint_m, grime_m, wear_m, wet_m], axis=-1).astype(np.float32)

    return base, normal, ao, roughness, metallic, height, mask


# ---------------------------------------------------------------------------
# 6. TV_Timber — Plain weathered split & adzed tropical hardwood (2.0 x 2.0 m)
# ---------------------------------------------------------------------------

def gen_timber(size: int, seed: int) -> Tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
    rng = np.random.default_rng(seed ^ 0x671BBE08)
    u, v = make_uv(size)

    # 7 hand-split / adzed vertical hardwood planks/log faces across 2.0 m (~28 cm each)
    planks = 7
    u_wobble = u + (periodic_fbm(u, v, 7, 3, 2, rng) - 0.5) * 0.008
    p_space = np.mod(u_wobble, 1.0) * planks
    p_idx = np.floor(p_space).astype(np.int32) % planks
    p_u = p_space - np.floor(p_space)

    p_tone = rng.random(planks).astype(np.float32)[p_idx]
    p_vshift = rng.random(planks).astype(np.float32)[p_idx]
    p_bleach = rng.random(planks).astype(np.float32)[p_idx]
    p_hoff = (rng.random(planks).astype(np.float32) - 0.5)[p_idx] * 0.09

    # Plank chamfer & softer weathered seam groove (reads cleanly on both planks and round posts/logs)
    dx_p = (p_u - 0.5) * 2.0
    plank_bevel = smoothstep(0.0, 0.065, 1.0 - np.abs(dx_p))
    plank_crown = 0.08 * np.sqrt(np.clip(1.0 - dx_p * dx_p * 0.72, 0.0, 1.0))

    # Longitudinal tropical ironwood / teak grain shifted per plank
    v_p = np.mod(v + p_vshift, 1.0)
    gw_u = (periodic_fbm(u, v_p, 8, 4, 3, rng) - 0.5) * 0.072
    gw_v = (periodic_fbm(u, v_p, 6, 4, 2, rng) - 0.5) * 0.045
    # Elongated vertical growth-ring cathedrals along V
    rings = np.sin((p_u * 4.5 + gw_u * 10.0) * math.pi + periodic_fbm(u + gw_u, v_p + gw_v, 14, 5, 3, rng) * 5.6) * 0.5 + 0.5
    fibres = periodic_fbm(u, v_p, 190, 14, 3, rng)
    pores = smoothstep(0.74, 0.95, periodic_fbm(u, v_p, 220, 38, 2, rng))

    # Hand-adze elongated shallow facets (tactile organic hewn faces)
    adze_f1, adze_edge, _ = periodic_voronoi(u, v, 14, 8, rng, jitter=0.78)
    adze_scoop = (adze_f1 * 0.65 + (1.0 - smoothstep(0.0, 0.22, adze_edge)) * 0.22) * 0.18

    # Natural sun-drying vertical wood checks / splits
    checks_n = periodic_fbm(u, v_p, 108, 6, 3, rng)
    checks = smoothstep(0.81, 0.93, checks_n) * smoothstep(0.32, 0.74, periodic_fbm(u, v, 8, 4, 2, rng))

    height = np.clip(
        (0.55 + p_hoff + plank_crown + adze_scoop + (rings - 0.5) * 0.085 + (fibres - 0.5) * 0.085 - pores * 0.05 - checks * 0.26)
        * lerp(0.52, 1.0, plank_bevel),
        0.0,
        1.0,
    ).astype(np.float32)

    # Tropical weathered hardwood palette:
    # Sun-bleached silver-grey highlights, warm aged teak/ironwood midtones, dark rain-soaked patina
    col_heartwood_a = np.array([0.165, 0.098, 0.052], dtype=np.float32)
    col_heartwood_b = np.array([0.110, 0.065, 0.034], dtype=np.float32)
    col_silver_grey = np.array([0.255, 0.242, 0.215], dtype=np.float32)
    col_rain_dark = np.array([0.048, 0.034, 0.020], dtype=np.float32)
    col_lichen_moss = np.array([0.052, 0.070, 0.030], dtype=np.float32)
    col_seam = np.array([0.036, 0.025, 0.015], dtype=np.float32)

    wood_var = periodic_fbm(u, v, 6, 3, 4, rng)
    rain_streak = periodic_fbm(u, v, 16, 2, 4, rng)
    # Natural plank-wise & grain-aligned weathering (zero horizontal tie-dye banding!)
    bleach_patch = smoothstep(0.36, 0.78, p_bleach * 0.45 + periodic_fbm(u, v_p, 8, 3, 4, rng) * 0.55)
    damp_patch = smoothstep(0.46, 0.84, rain_streak * 0.52 + (1.0 - wood_var) * 0.34 + (1.0 - p_bleach) * 0.14)

    base = lerp(col_heartwood_b[None, None, :], col_heartwood_a[None, None, :], np.clip(p_tone * 0.52 + rings * 0.48, 0.0, 1.0)[..., None])
    base *= lerp(0.76, 1.18, fibres)[..., None] * lerp(0.84, 1.12, wood_var)[..., None]
    # Sun-bleached silver-grey weathering along exposed grain fibres & sun-baked planks
    silver_amt = bleach_patch * (0.32 + 0.44 * fibres) * (1.0 - damp_patch * 0.65)
    base = lerp(base, col_silver_grey[None, None, :], np.clip(silver_amt, 0.0, 0.68)[..., None])
    # Darker rain-soaked streaks and water stains following vertical grain
    base = lerp(base, col_rain_dark[None, None, :], (damp_patch * 0.58)[..., None])
    # Subtle humid algae/moss hint inside damp grain crevices
    moss_hint = damp_patch * smoothstep(0.56, 0.84, periodic_fbm(u, v, 11, 11, 3, rng))
    base = lerp(base, col_lichen_moss[None, None, :], (moss_hint * 0.46)[..., None])
    # Weathered checks & subtle plank seams
    base = lerp(base, col_seam[None, None, :], np.clip(checks * 0.82 + (1.0 - plank_bevel) * 0.62, 0.0, 0.86)[..., None])

    normal = height_to_normal(height, strength=4.8, tile_size_m=2.0)
    ao = np.clip(height_to_ao(height, strength=2.2) * lerp(0.30, 1.0, plank_bevel) * (1.0 - checks * 0.55), 0.14, 1.0)
    roughness = np.clip(0.66 + (1.0 - fibres) * 0.14 + silver_amt * 0.12 - damp_patch * 0.14 + checks * 0.18, 0.44, 0.96).astype(np.float32)
    metallic = np.zeros_like(height, dtype=np.float32)

    tint_m = np.clip(plank_bevel * (1.0 - checks * 0.85) * 0.88, 0.0, 1.0)
    grime_m = np.clip((1.0 - plank_bevel) * 0.90 + damp_patch * 0.68 + checks * 0.80 + moss_hint * 0.60, 0.0, 1.0)
    wear_m = np.clip(height_edge_wear(height, 4.2) + silver_amt * 0.55, 0.0, 1.0)
    wet_m = np.clip(0.65 * plank_bevel * (1.0 - silver_amt * 0.25), 0.25, 0.85)
    mask = np.stack([tint_m, grime_m, wear_m, wet_m], axis=-1).astype(np.float32)

    return base, normal, ao, roughness, metallic, height, mask


# ---------------------------------------------------------------------------
# 7. TV_WovenMat — Fine pandanus 2/2 diamond-twill woven mat, subtle dye (1x1m)
# ---------------------------------------------------------------------------

def gen_woven_mat(size: int, seed: int) -> Tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
    rng = np.random.default_rng(seed ^ 0x6610E006)
    u, v = make_uv(size)

    strips = 36
    wu = u + (periodic_fbm(u, v, 4, 4, 2, rng) - 0.5) * 0.004
    wv = v + (periodic_fbm(u, v, 4, 4, 2, rng) - 0.5) * 0.004

    su = np.mod(wu, 1.0) * strips
    sv = np.mod(wv, 1.0) * strips
    iu = np.floor(su).astype(np.int32) % strips
    iv = np.floor(sv).astype(np.int32) % strips
    fu = su - np.floor(su)
    fv = sv - np.floor(sv)

    half = 9
    ru = np.minimum(iu % (2 * half), (2 * half - 1) - (iu % (2 * half)))
    rv = np.minimum(iv % (2 * half), (2 * half - 1) - (iv % (2 * half)))
    phase = (ru + rv) % 4
    warp_on_top = phase < 2

    warp_cross = np.sin(np.clip(fu, 0.0, 1.0) * math.pi)
    weft_cross = np.sin(np.clip(fv, 0.0, 1.0) * math.pi)
    warp_edge = smoothstep(0.0, 0.10, fu) * smoothstep(0.0, 0.10, 1.0 - fu)
    weft_edge = smoothstep(0.0, 0.10, fv) * smoothstep(0.0, 0.10, 1.0 - fv)

    t_span_u = np.where(phase == 0, fv * 0.5, np.where(phase == 1, 0.5 + fv * 0.5, np.where(phase == 2, fv * 0.5, 0.5 + fv * 0.5)))
    t_span_v = np.where(phase == 2, fu * 0.5, np.where(phase == 3, 0.5 + fu * 0.5, np.where(phase == 0, fu * 0.5, 0.5 + fu * 0.5)))
    arch_warp = 0.50 + 0.36 * np.sin(t_span_u * math.pi) * np.where(warp_on_top, 1.0, -0.65)
    arch_weft = 0.50 + 0.36 * np.sin(t_span_v * math.pi) * np.where(~warp_on_top, 1.0, -0.65)

    vein_warp = periodic_fbm(u, v, strips * 6, 8, 2, rng)
    vein_weft = periodic_fbm(u, v, 8, strips * 6, 2, rng)

    h_warp = (arch_warp + (warp_cross - 0.5) * 0.11 + (vein_warp - 0.5) * 0.05) * lerp(0.34, 1.0, warp_edge)
    h_weft = (arch_weft + (weft_cross - 0.5) * 0.11 + (vein_weft - 0.5) * 0.05) * lerp(0.34, 1.0, weft_edge)
    height = np.where(warp_on_top, h_warp, h_weft)
    corner_pin = np.maximum(warp_edge, weft_edge)
    height = np.clip(height * lerp(0.14, 1.0, corner_pin), 0.0, 1.0).astype(np.float32)

    warp_var = rng.random(strips).astype(np.float32)[iu]
    weft_var = rng.random(strips).astype(np.float32)[iv]
    # Subtler natural vegetable-dyed accent strands (delicate diamond pin-stripes, no heavy dark checker)
    dyed_warp = ((iu % 18 == 0) | (iu % 18 == 9)).astype(np.float32)
    dyed_weft = (iv % 18 == 0).astype(np.float32)

    col_pale = np.array([0.41, 0.325, 0.185], dtype=np.float32)
    col_warm = np.array([0.295, 0.215, 0.108], dtype=np.float32)
    col_dyed = np.array([0.205, 0.132, 0.068], dtype=np.float32)
    col_gap = np.array([0.026, 0.020, 0.011], dtype=np.float32)

    wear_var = periodic_fbm(u, v, 5, 5, 4, rng)
    c_warp = lerp(col_warm[None, None, :], col_pale[None, None, :], warp_var[..., None]) * lerp(0.87, 1.11, vein_warp)[..., None]
    c_warp = lerp(c_warp, col_dyed[None, None, :], (dyed_warp * 0.48)[..., None])
    c_weft = lerp(col_warm[None, None, :], col_pale[None, None, :], weft_var[..., None]) * lerp(0.87, 1.11, vein_weft)[..., None]
    c_weft = lerp(c_weft, col_dyed[None, None, :], (dyed_weft * 0.44)[..., None])

    base = np.where(warp_on_top[..., None], c_warp, c_weft)
    tuck_shadow = np.where(warp_on_top, smoothstep(0.0, 0.30, np.sin(t_span_u * math.pi)), smoothstep(0.0, 0.30, np.sin(t_span_v * math.pi)))
    base *= lerp(0.56, 1.0, tuck_shadow)[..., None] * lerp(0.84, 1.08, wear_var)[..., None]
    base = lerp(col_gap[None, None, :], base, corner_pin[..., None])

    normal = height_to_normal(height, strength=3.4, tile_size_m=1.0)
    ao = np.clip(height_to_ao(height, strength=2.1) * lerp(0.22, 1.0, corner_pin) * lerp(0.62, 1.0, tuck_shadow), 0.12, 1.0)
    roughness = np.clip(0.60 + (1.0 - wear_var) * 0.15 + (1.0 - tuck_shadow) * 0.18, 0.48, 0.92).astype(np.float32)
    metallic = np.zeros_like(height, dtype=np.float32)

    dyed_active = np.where(warp_on_top, dyed_warp, dyed_weft)
    tint_m = np.clip(lerp(0.58, 0.88, dyed_active) * corner_pin, 0.0, 1.0)
    grime_m = np.clip((1.0 - tuck_shadow) * 0.70 + (1.0 - corner_pin) * 0.92 + (1.0 - wear_var) * 0.32, 0.0, 1.0)
    wear_m = np.clip(height_edge_wear(height, 3.8), 0.0, 1.0)
    wet_m = np.clip(0.44 * corner_pin, 0.0, 1.0)
    mask = np.stack([tint_m, grime_m, wear_m, wet_m], axis=-1).astype(np.float32)

    return base, normal, ao, roughness, metallic, height, mask


# ---------------------------------------------------------------------------
# 8. TV_WovenMatOpen — Coarse split-rattan paired basketweave screen (1.0 x 1.0 m)
# ---------------------------------------------------------------------------

def gen_woven_mat_open(size: int, seed: int) -> Tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
    rng = np.random.default_rng(seed ^ 0x770BE007)
    u, v = make_uv(size)

    cells = 16
    wu = u + (periodic_fbm(u, v, 4, 4, 2, rng) - 0.5) * 0.006
    wv = v + (periodic_fbm(u, v, 4, 4, 2, rng) - 0.5) * 0.006

    su = np.mod(wu, 1.0) * cells
    sv = np.mod(wv, 1.0) * cells
    iu = np.floor(su).astype(np.int32) % cells
    iv = np.floor(sv).astype(np.int32) % cells
    fu = su - np.floor(su)
    fv = sv - np.floor(sv)

    warp_over = ((iu + iv) % 2) == 0

    def twin_cane_profile(f: np.ndarray) -> Tuple[np.ndarray, np.ndarray]:
        d1 = np.abs(f - 0.28) / 0.20
        d2 = np.abs(f - 0.72) / 0.20
        d = np.minimum(d1, d2)
        cyl = np.sqrt(np.clip(1.0 - d * d, 0.0, 1.0))
        mask = smoothstep(1.02, 0.85, d)
        return cyl, mask

    warp_cyl, warp_m = twin_cane_profile(fu)
    weft_cyl, weft_m = twin_cane_profile(fv)

    arch_w = np.sin(fv * math.pi)
    arch_f = np.sin(fu * math.pi)
    h_warp = (lerp(0.32, 0.62, warp_over.astype(np.float32)) + arch_w * np.where(warp_over, 0.28, -0.14) + warp_cyl * 0.20) * warp_m
    h_weft = (lerp(0.32, 0.62, (~warp_over).astype(np.float32)) + arch_f * np.where(~warp_over, 0.28, -0.14) + weft_cyl * 0.20) * weft_m

    use_warp = (h_warp >= h_weft) & (warp_m > 0.05)
    any_cane = np.maximum(warp_m, weft_m)
    height = np.maximum(h_warp, h_weft)
    fibre_w = periodic_fbm(u, v, 128, 12, 2, rng)
    fibre_f = periodic_fbm(u, v, 12, 128, 2, rng)
    height = np.clip(height + np.where(use_warp, fibre_w - 0.5, fibre_f - 0.5) * 0.03 * any_cane, 0.0, 1.0).astype(np.float32)

    w_var = rng.random(cells).astype(np.float32)[iu]
    f_var = rng.random(cells).astype(np.float32)[iv]
    smoked_w = (iu % 8 == 0).astype(np.float32)
    smoked_f = (iv % 8 == 0).astype(np.float32)

    col_rattan_hi = np.array([0.34, 0.23, 0.10], dtype=np.float32)
    col_rattan_lo = np.array([0.21, 0.135, 0.058], dtype=np.float32)
    col_smoked = np.array([0.125, 0.074, 0.036], dtype=np.float32)
    col_void = np.array([0.016, 0.012, 0.008], dtype=np.float32)

    grime_var = periodic_fbm(u, v, 5, 5, 4, rng)
    cw = lerp(col_rattan_lo[None, None, :], col_rattan_hi[None, None, :], w_var[..., None]) * lerp(0.84, 1.14, fibre_w)[..., None]
    cw = lerp(cw, col_smoked[None, None, :], (smoked_w * 0.58)[..., None])
    cf = lerp(col_rattan_lo[None, None, :], col_rattan_hi[None, None, :], f_var[..., None]) * lerp(0.84, 1.14, fibre_f)[..., None]
    cf = lerp(cf, col_smoked[None, None, :], (smoked_f * 0.58)[..., None])

    base = np.where(use_warp[..., None], cw, cf)
    depth_shade = smoothstep(0.10, 0.72, height)
    base *= lerp(0.40, 1.06, depth_shade)[..., None] * lerp(0.76, 1.12, grime_var)[..., None]
    base = lerp(col_void[None, None, :], base, any_cane[..., None])

    normal = height_to_normal(height, strength=4.0, tile_size_m=1.0)
    ao = np.clip(height_to_ao(height, strength=2.2) * lerp(0.14, 1.0, any_cane), 0.10, 1.0)
    crown = np.where(use_warp, warp_cyl, weft_cyl)
    roughness = np.clip(lerp(0.88, 0.42, crown * any_cane) + (1.0 - grime_var) * 0.14, 0.34, 0.96).astype(np.float32)
    metallic = np.zeros_like(height, dtype=np.float32)

    tint_m = np.clip(any_cane * 0.78, 0.0, 1.0)
    grime_m = np.clip((1.0 - any_cane) * 0.95 + (1.0 - depth_shade) * 0.65, 0.0, 1.0)
    wear_m = np.clip(crown * any_cane * depth_shade, 0.0, 1.0)
    wet_m = np.clip(0.58 * any_cane, 0.0, 1.0)
    mask = np.stack([tint_m, grime_m, wear_m, wet_m], axis=-1).astype(np.float32)

    return base, normal, ao, roughness, metallic, height, mask


GENERATORS = {
    "TV_Thatch": gen_thatch,
    "TV_Bamboo": gen_bamboo,
    "TV_BambooSlat": gen_bamboo_slat,
    "TV_Mud": gen_mud,
    "TV_CarvedWood": gen_carved_wood,
    "TV_Timber": gen_timber,
    "TV_WovenMat": gen_woven_mat,
    "TV_WovenMatOpen": gen_woven_mat_open,
}


def build_one(args_tuple: Tuple[str, str, int, int]) -> Tuple[str, float]:
    name, out_dir, size, seed = args_tuple
    t0 = time.perf_counter()
    bc, norm, ao, rough, metal, height, mask = GENERATORS[name](size, seed)
    save_material(out_dir, name, bc, norm, ao, rough, metal, height, mask)
    return name, time.perf_counter() - t0


def write_tile_sizes(out_dir: str) -> None:
    os.makedirs(out_dir, exist_ok=True)
    tile_map = {name: float(dims[0]) for name, dims in MATERIAL_TILE_METRES.items()}
    path = os.path.join(out_dir, "tile_sizes.json")
    with open(path, "w", encoding="utf-8") as f:
        json.dump(tile_map, f, indent=2)
        f.write("\n")


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate seamless tiling PBR textures for Rim3D Tropical Village.")
    parser.add_argument("--out", required=True, help="Output directory for PNG maps")
    parser.add_argument("--size", type=int, default=2048, help="Texture width & height in pixels (default: 2048)")
    parser.add_argument("--seed", type=int, default=42, help="Deterministic root seed (default: 42)")
    parser.add_argument(
        "--materials",
        nargs="+",
        default=["ALL"],
        help=f"Materials to generate (ALL or subset of: {', '.join(ALL_MATERIALS)})",
    )
    parser.add_argument("--workers", type=int, default=1, help="Parallel worker processes (default: 1; use 4 for 2048)")
    args = parser.parse_args()

    if args.size < 64 or (args.size & (args.size - 1)) != 0:
        raise SystemExit(f"--size must be a power of 2 >= 64 (got {args.size})")

    mats = ALL_MATERIALS if "ALL" in args.materials else args.materials
    for m in mats:
        if m not in GENERATORS:
            raise SystemExit(f"Unknown material '{m}'. Valid: {', '.join(ALL_MATERIALS)}")

    t_start = time.perf_counter()
    jobs = [(m, args.out, args.size, args.seed) for m in mats]

    workers = max(1, min(args.workers, len(jobs)))
    if workers == 1:
        for job in jobs:
            name, dt = build_one(job)
            tw, th = MATERIAL_TILE_METRES[name]
            print(f"  {name:16s} {args.size}x{args.size} ({tw:.1f}x{th:.1f} m, {args.size/tw:.0f} px/m)  {dt:.2f}s")
    else:
        with concurrent.futures.ProcessPoolExecutor(max_workers=workers) as ex:
            for name, dt in ex.map(build_one, jobs):
                tw, th = MATERIAL_TILE_METRES[name]
                print(f"  {name:16s} {args.size}x{args.size} ({tw:.1f}x{th:.1f} m, {args.size/tw:.0f} px/m)  {dt:.2f}s")

    write_tile_sizes(args.out)
    print(f"Done: {len(mats)} materials + tile_sizes.json written to {args.out} in {time.perf_counter() - t_start:.2f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
