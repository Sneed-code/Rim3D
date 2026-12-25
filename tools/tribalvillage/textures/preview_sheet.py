#!/usr/bin/env python3
"""Pillow + NumPy contact sheet & side-lit swatch generator for Tropical Village textures.

Reads generated <Mat>_{BaseColor,Normal,ORM,Height,Mask}.png maps from --in and writes:
  - contact_sheet.png : one row per material showing:
      [Lit 2x2 Tiled Swatch] | [BaseColor] | [Normal] | [ORM] | [Height] | [Mask RGB]
  - lit_<Mat>.png (optional with --singles)

Usage:
  python preview_sheet.py --in DIR --out DIR/contact_sheet.png [--thumb 256]
"""

from __future__ import annotations

import argparse
import math
import os
from typing import List, Tuple

import numpy as np
from PIL import Image, ImageDraw, ImageFont

DEFAULT_MATERIALS = [
    "TV_Thatch",
    "TV_Bamboo",
    "TV_BambooSlat",
    "TV_Mud",
    "TV_CarvedWood",
    "TV_Timber",
    "TV_WovenMat",
    "TV_WovenMatOpen",
]

TILE_LABELS = {
    "TV_Thatch": "2.0x2.0m",
    "TV_Bamboo": "0.4x0.4m (1 culm)",
    "TV_BambooSlat": "2.0x2.0m",
    "TV_Mud": "2.0x2.0m",
    "TV_CarvedWood": "2.0x2.0m (trim)",
    "TV_Timber": "2.0x2.0m",
    "TV_WovenMat": "1.0x1.0m",
    "TV_WovenMatOpen": "1.0x1.0m",
}


def srgb_to_linear(img: np.ndarray) -> np.ndarray:
    c = np.clip(img, 0.0, 1.0)
    return np.where(c <= 0.04045, c / 12.92, np.power((c + 0.055) / 1.055, 2.4))


def linear_to_srgb(lin: np.ndarray) -> np.ndarray:
    c = np.clip(lin, 0.0, 1.0)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1.0 / 2.4) - 0.055)


def render_lit_swatch(
    base_srgb: np.ndarray,
    normal_u8: np.ndarray,
    orm_u8: np.ndarray,
    height_u16: np.ndarray,
    tile_2x2: bool = True,
) -> Image.Image:
    """Compute a side-lit PBR swatch (GGX-like direct sun + raking shadow + sky fill)."""
    albedo = srgb_to_linear(base_srgb.astype(np.float32) / 255.0)
    norm = (normal_u8.astype(np.float32) / 255.0) * 2.0 - 1.0
    n_len = np.sqrt(np.sum(norm * norm, axis=-1, keepdims=True) + 1e-8)
    norm = norm / n_len

    ao = orm_u8[..., 0].astype(np.float32) / 255.0
    rough = np.clip(orm_u8[..., 1].astype(np.float32) / 255.0, 0.08, 0.99)
    metal = orm_u8[..., 2].astype(np.float32) / 255.0
    h = height_u16.astype(np.float32) / 65535.0

    if tile_2x2:
        # Downsample 2x and tile 2x2 so seamlessness is directly visible on the swatch
        albedo = np.tile(albedo[::2, ::2, :], (2, 2, 1))
        norm = np.tile(norm[::2, ::2, :], (2, 2, 1))
        ao = np.tile(ao[::2, ::2], (2, 2))
        rough = np.tile(rough[::2, ::2], (2, 2))
        metal = np.tile(metal[::2, ::2], (2, 2))
        h = np.tile(h[::2, ::2], (2, 2))

    # Warm tropical side-raking sunlight from upper-left (+X=-0.62, +Y=+0.52, +Z=0.58)
    lx, ly, lz = -0.62, 0.52, 0.58
    l_norm = math.sqrt(lx * lx + ly * ly + lz * lz)
    lx, ly, lz = lx / l_norm, ly / l_norm, lz / l_norm

    # View straight down (+Z)
    ndotl = np.clip(norm[..., 0] * lx + norm[..., 1] * ly + norm[..., 2] * lz, 0.0, 1.0)

    # Short periodic self-shadow march along light direction in heightfield
    size = h.shape[0]
    shadow = np.ones_like(h, dtype=np.float32)
    step_scale = max(1.0, size / 256.0)
    for k in range(1, 7):
        dx = int(round(-lx * k * 2.0 * step_scale))
        dy = int(round(ly * k * 2.0 * step_scale))  # +Y is -row
        h_sample = np.roll(np.roll(h, -dy, axis=0), dx, axis=1)
        horizon = h_sample - h - k * 0.045
        shadow = np.minimum(shadow, 1.0 - np.clip(horizon * 3.8, 0.0, 0.72))

    # Half-vector specular (Blinn-Phong mapped from roughness)
    hx, hy, hz = lx, ly, lz + 1.0
    h_len = math.sqrt(hx * hx + hy * hy + hz * hz)
    hx, hy, hz = hx / h_len, hy / h_len, hz / h_len
    ndoth = np.clip(norm[..., 0] * hx + norm[..., 1] * hy + norm[..., 2] * hz, 0.0, 1.0)
    shininess = np.clip(2.0 / (rough ** 4 + 1e-4) - 2.0, 2.0, 128.0)
    f0 = 0.04 * (1.0 - metal[..., None]) + albedo * metal[..., None]
    spec = f0 * np.power(ndoth, shininess)[..., None] * ((shininess + 2.0) / 14.0)[..., None] * ndotl[..., None]

    sun_col = np.array([2.25, 2.02, 1.72], dtype=np.float32)
    sky_col = np.array([0.34, 0.42, 0.54], dtype=np.float32)
    bounce_col = np.array([0.20, 0.15, 0.09], dtype=np.float32)

    diffuse = albedo * (1.0 - metal[..., None]) / math.pi
    direct = (diffuse * math.pi * 0.95 + spec) * sun_col[None, None, :] * (ndotl * shadow)[..., None]
    hemi = np.clip(norm[..., 2] * 0.5 + 0.5, 0.0, 1.0)[..., None]
    ambient = albedo * (sky_col[None, None, :] * hemi + bounce_col[None, None, :] * (1.0 - hemi)) * ao[..., None]

    lit = direct + ambient
    # Simple ACES-like filmic tone curve
    lit = (lit * (2.51 * lit + 0.03)) / (lit * (2.43 * lit + 0.59) + 0.14)
    out_u8 = np.round(linear_to_srgb(lit) * 255.0).astype(np.uint8)
    return Image.fromarray(out_u8, mode="RGB")


def discover_materials(in_dir: str) -> List[str]:
    found = []
    for m in DEFAULT_MATERIALS:
        if os.path.isfile(os.path.join(in_dir, f"{m}_BaseColor.png")):
            found.append(m)
    if found:
        return found
    for fn in sorted(os.listdir(in_dir)):
        if fn.endswith("_BaseColor.png"):
            found.append(fn[: -len("_BaseColor.png")])
    return found


def make_contact_sheet(in_dir: str, out_path: str, thumb: int = 256, singles: bool = False) -> None:
    mats = discover_materials(in_dir)
    if not mats:
        raise SystemExit(f"No *_BaseColor.png textures found in {in_dir}")

    cols = ["Lit (2x2 Tiled)", "BaseColor", "Normal (+Y)", "ORM (AO/R/M)", "Height (16b)", "Mask (Tint/Grime/Wear)"]
    pad = 10
    label_w = 180
    header_h = 34
    row_h = thumb + pad
    sheet_w = label_w + len(cols) * (thumb + pad) + pad
    sheet_h = header_h + len(mats) * row_h + pad

    sheet = Image.new("RGB", (sheet_w, sheet_h), (24, 26, 30))
    draw = ImageDraw.Draw(sheet)
    font = ImageFont.load_default()

    # Column headers
    for ci, cname in enumerate(cols):
        x = label_w + ci * (thumb + pad) + 4
        draw.text((x, 10), cname, fill=(225, 225, 230), font=font)

    for ri, mat in enumerate(mats):
        y = header_h + ri * row_h
        bc_img = Image.open(os.path.join(in_dir, f"{mat}_BaseColor.png")).convert("RGB")
        n_img = Image.open(os.path.join(in_dir, f"{mat}_Normal.png")).convert("RGB")
        orm_img = Image.open(os.path.join(in_dir, f"{mat}_ORM.png")).convert("RGB")
        h_img = Image.open(os.path.join(in_dir, f"{mat}_Height.png"))
        m_img = Image.open(os.path.join(in_dir, f"{mat}_Mask.png")).convert("RGBA")

        bc_np = np.asarray(bc_img)
        n_np = np.asarray(n_img)
        orm_np = np.asarray(orm_img)
        h_np = np.asarray(h_img)

        lit_img = render_lit_swatch(bc_np, n_np, orm_np, h_np, tile_2x2=True)
        if singles:
            lit_img.save(os.path.join(in_dir, f"{mat}_LitPreview.png"))

        # Visualize 16-bit height stretched to 8-bit RGB for display
        h8 = np.round((h_np.astype(np.float32) / 65535.0) * 255.0).astype(np.uint8)
        h_disp = Image.fromarray(np.stack([h8, h8, h8], axis=-1), mode="RGB")
        m_disp = m_img.convert("RGB")

        tiles = [lit_img, bc_img, n_img, orm_img, h_disp, m_disp]

        # Row label
        draw.text((12, y + thumb // 2 - 14), mat, fill=(240, 235, 220), font=font)
        tile_info = TILE_LABELS.get(mat, "")
        if tile_info:
            draw.text((12, y + thumb // 2 + 4), tile_info, fill=(165, 175, 185), font=font)
        draw.text((12, y + thumb // 2 + 20), f"{bc_img.width}x{bc_img.height}", fill=(130, 140, 150), font=font)

        for ci, img in enumerate(tiles):
            x = label_w + ci * (thumb + pad)
            resized = img.resize((thumb, thumb), Image.Resampling.LANCZOS)
            sheet.paste(resized, (x, y))

    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    sheet.save(out_path)
    print(f"Wrote contact sheet ({sheet_w}x{sheet_h}) -> {out_path}")


def main() -> int:
    parser = argparse.ArgumentParser(description="Build PBR contact sheet with numpy side-lit swatches.")
    parser.add_argument("--in", dest="in_dir", required=True, help="Directory containing generated textures")
    parser.add_argument("--out", required=True, help="Output contact sheet PNG path")
    parser.add_argument("--thumb", type=int, default=256, help="Thumbnail size in pixels (default: 256)")
    parser.add_argument("--singles", action="store_true", help="Also save individual <Mat>_LitPreview.png files")
    args = parser.parse_args()
    make_contact_sheet(args.in_dir, args.out, thumb=args.thumb, singles=args.singles)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
