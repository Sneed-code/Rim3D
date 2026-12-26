"""Where makeup goes on a face, one sheet for everybody (docs/design/photoreal-people.md "Lips and makeup").

Drawn on MakeHuman's own texture layout (the same for both bases, every slider and race), so the colours, the amounts and the wet
shine are numbers in the skin material: any person can wear any look.

  makeup.png  1024 x 1024, half of the face (the other half reads it mirrored).
              R: eye shadow, full at the lashes and gone under the brow. G: the lash line, a drawn liner with a small wing.
              B: the cheekbones, for blush. A: the lips.

Usage: python makeup_sheet.py [out folder]
"""
import os
import sys

import numpy as np

import skin_rules

# u0, v0, u1, v1 of the drawn half of the face (v down); the other half is at scalp_sheet.py's MIRROR - v. SkinRulesCommandlet.cpp has the
# same numbers.
AREA = (0.7800, 0.5166, 0.9300, 0.6666)
SIZE = 1024


def eye_opening(mesh, sheet):
    """Texels round the left eye as (angle, distance in cm from the edge of the open eye, along the lid; under 0 inside)."""
    eye = mesh.joint["l-eye"]
    d = sheet.pos - eye
    far = np.hypot(d[..., 0], d[..., 1])
    angle = np.arctan2(d[..., 1], d[..., 0])
    skin = sheet.hit & (sheet.nrm[..., 2] > 0.15) & (d[..., 2] > 0.2) & (far < 2.4)
    bins = 72
    which = ((angle + np.pi) / (2 * np.pi) * bins).astype(int) % bins
    edge = np.array([np.percentile(far[skin & (which == b)], 0.5) if (skin & (which == b)).any() else np.nan for b in range(bins)])
    good = ~np.isnan(edge)
    edge = np.interp(np.arange(bins), np.arange(bins)[good], edge[good], period=bins)
    kernel = np.array([0.25, 0.5, 0.25])
    edge = np.convolve(np.r_[edge[-1], edge, edge[0]], kernel, "valid")
    at = (angle + np.pi) / (2 * np.pi) * bins - 0.5
    return d, far - np.interp(at, np.arange(bins), edge, period=bins), edge


def draw_eyes(mesh, sheet):
    d, out, _ = eye_opening(mesh, sheet)
    s = skin_rules.step
    front = s(-0.6, 0.2, d[..., 2])
    noise = skin_rules.Noise(31).at(sheet.pos, 0.35, 2)
    upper = s(-0.15, 0.30, d[..., 1] - 0.10 * np.maximum(d[..., 0], 0))
    # Shadow: over the whole upper lid, darkest at the lashes and the outer corner, and a breath of it under the eye.
    high = 1.35 + 0.35 * np.clip(d[..., 0] / 1.5, -1, 1)
    shadow = upper * s(1.0, 0.0, np.maximum(out, 0) / high) ** 1.25
    under = (1 - upper) * s(0.45, 0.0, out) * 0.55 * s(-1.3, 0.3, d[..., 0])
    corner = np.exp(-(((d[..., 0] - 1.75) / 0.55) ** 2 + ((d[..., 1] - 0.28) / 0.42) ** 2)) * 0.8
    shadow = np.clip(np.maximum(np.maximum(shadow, under), corner) * (1 + 0.10 * noise), 0, 1) * front * (np.abs(d[..., 0]) < 3.0)
    # Liner: thin at the nose, thicker outwards, drawn out past the corner.
    wide = np.interp(d[..., 0], [-1.4, 0.0, 1.4], [0.05, 0.10, 0.17])
    line = upper * s(1.25, 0.75, out / wide)
    line = np.maximum(line, (1 - upper) * s(1.4, 0.6, out / 0.06) * s(-0.4, 1.0, d[..., 0]) * 0.6)
    wing_x = d[..., 0] - 1.45
    wing = s(0.075, 0.02, np.abs(d[..., 1] - 0.10 - 0.42 * wing_x) / (1.0 - 0.55 * np.clip(wing_x / 0.75, 0, 1))) * s(-0.15, 0.05, wing_x) * s(0.75, 0.45, wing_x)
    line = np.maximum(line, wing * (out > 0)) * front
    return shadow, np.clip(line, 0, 1) * (np.abs(d[..., 1]) < 1.6)


def draw_blush(mesh, sheet):
    eye, mouth = mesh.joint["l-eye"], mesh.joint["mouth"]
    p = sheet.pos
    middle = np.array([eye[0] + 1.7, eye[1] - 2.9])
    way = np.array([0.80, 0.60])          # up along the cheekbone towards the ear
    q = p[..., :2] - middle
    along, across = q @ way, q @ np.array([-way[1], way[0]])
    edge = np.minimum(np.arange(sheet.size)[::-1] / sheet.size, 0.12) / 0.12          # nothing at the sheet's far edges
    fade = np.minimum(np.minimum(edge[None], edge[::-1][None]), edge[:, None])
    return np.exp(-((along / 2.6) ** 2 + (across / 1.35) ** 2)) * skin_rules.step(mouth[2] + 1.0, mouth[2] + 4.0, p[..., 2]) * fade


def draw_lips(mesh, sheet):
    """The lips' red, with a soft edge as smooth as the mesh itself: the share of lip each texel's corners have."""
    import copy

    import cv2
    share = copy.copy(mesh)
    share.p = np.zeros_like(mesh.p)
    share.p[mesh.groups["lips"], 0] = 1.0
    lip = skin_rules.Sheet(share, AREA, sheet.size).pos[..., 0]
    # A little uneven, as nobody's lips end on a ruled line.
    lip = cv2.GaussianBlur(lip, (0, 0), sheet.size / 340) + 0.05 * skin_rules.Noise(5).at(sheet.pos, 0.3, 2)
    return skin_rules.step(0.42, 0.72, lip)


def main():
    skin_rules.ensure_modules()
    out = sys.argv[1] if len(sys.argv) > 1 else skin_rules.OUT
    os.makedirs(out, exist_ok=True)
    mesh = skin_rules.Mesh()
    sheet = skin_rules.Sheet(mesh, AREA, SIZE)
    if np.median(sheet.pos[sheet.hit][:, 0]) < 0:       # the drawn half is the right one: worked out as if it were the left
        sheet.pos[..., 0] *= -1
        sheet.nrm[..., 0] *= -1
    fill = lambda a: np.asarray(a)[sheet.near[0], sheet.near[1]]
    shadow, line = draw_eyes(mesh, sheet)
    skin_rules.save(os.path.join(out, "makeup.png"), fill(shadow), fill(line), fill(draw_blush(mesh, sheet)), fill(draw_lips(mesh, sheet)))


if __name__ == "__main__":
    main()
