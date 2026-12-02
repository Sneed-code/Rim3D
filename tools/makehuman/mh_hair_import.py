# MetaHuman hair styles on the creator's heads (docs/design/hair-physics.md "MetaHuman styles"; sneed 2026-11-30: "we
# have 7 we need a total of 50 ... does meta human have ethnicity type hair styles?").
#
# The MetaHuman Creator plugin ships 38 strand grooms (assets/metahuman_hair.json), made on its own head. The ScanSkin
# commandlet (-Hair, art step metahuman-hair-export) writes that head (mesh_head.json) and each groom's strands
# (<Groom>.strands) to game/Saved/MetaHumanHair. grow_hair.py then moves each groom onto a creator base's head here and
# writes it like a grown style, so it gets everything the grown ones have: the body's collision barrier, guides chosen
# under the hair, the under-a-hat version, the fit to every head slider, colour and full detail near the camera.
#
#   1. The MetaHuman head is lined up with the base's: turned to face the same way, then a scale along each axis and a
#      move fitted to the cranium (skull sphere, then closest points, a few rounds), where the hair grows.
#   2. Each strand is moved by that, then shifted so its root sits on the base's scalp, and every point pushed out of the
#      skin to a small clearance (so no hair starts inside the head, the neck or the shoulders).
#   3. Thinned to the style's strand budget (the drawn width grows to keep it as full) and resampled evenly.
import json
import math
import os
import struct

import numpy as np

UNREAL_TO_BLENDER = np.array([0.01, -0.01, 0.01])  # centimetres, left-handed -> metres, Blender's axes


def load_strands(path):
    """A groom's strands (ScanSkin -Hair): (points per strand, all points in metres, Blender's axes)."""
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] != b"RHS1":
        raise ValueError(f"{path}: not a strands file")
    curves, points = struct.unpack_from("<ii", data, 4)
    counts = np.frombuffer(data, dtype="<i4", count=curves, offset=12).astype(np.int64)
    pts = np.frombuffer(data, dtype="<f4", count=points * 3, offset=12 + 4 * curves).reshape(-1, 3).astype(np.float64)
    if counts.sum() != points:
        raise ValueError(f"{path}: {counts.sum()} points by the counts, {points} in the file")
    starts = np.concatenate([[0], np.cumsum(counts)[:-1]])
    roots = np.unique(np.round(pts[starts] * 10.0).astype(np.int64), axis=0)  # millimetres
    if len(roots) < max(2, curves // 20):
        raise ValueError(f"{path}: {curves} strands but only {len(roots)} different roots (a broken export)")
    return counts, pts * UNREAL_TO_BLENDER


def load_head(path):
    """The head the grooms were made on (ScanSkin's mesh JSON): (points in metres, triangles, head joint or None)."""
    data = json.load(open(path, encoding="utf-8"))
    p = np.array(data["positions"], dtype=np.float64).reshape(-1, 3) * UNREAL_TO_BLENDER
    tris = np.array(data["triangles"], dtype=np.int64).reshape(-1, 3)
    head = None
    bones = data.get("bones", [])
    if "head" in bones:
        bp = np.array(data["bonePositions"], dtype=np.float64).reshape(-1, 3)
        head = bp[bones.index("head")] * UNREAL_TO_BLENDER
    return p, tris, head


def fit_sphere(points):
    A = np.c_[2 * points, np.ones(len(points))]
    b = (points ** 2).sum(1)
    sol = np.linalg.lstsq(A, b, rcond=None)[0]
    return sol[:3], math.sqrt(max(sol[3] + (sol[:3] ** 2).sum(), 1e-12))


def crown(points, head_z, depth=None):
    """The points of the head above the ears (as grow_hair.Body picks the skull's): the cranium hair grows on. With
    `depth`, the cap that far down from the top of the head instead of the share of the way up from the head joint (the
    MetaHuman groom head's exported head joint sits only 5 cm under its crown, which left a 2 cm cap and a fit 1.5 times
    too tall)."""
    top = points[:, 2].max()
    cut = top - depth if depth is not None else head_z + 0.55 * (top - head_z)
    centre_x = np.median(points[points[:, 2] > cut, 0]) if (points[:, 2] > cut).any() else 0.0
    return points[(points[:, 2] > cut) & (np.abs(points[:, 0] - centre_x) < 0.12)]


def face_side(points, skull):
    """Which way along y the face is (-1 or 1): the jaw and face below the skull centre lie in front of it."""
    low = points[(points[:, 2] < skull[2] - 0.04) & (points[:, 2] > skull[2] - 0.14)]
    if len(low) == 0:
        return -1.0
    return -1.0 if np.median(low[:, 1]) < skull[1] else 1.0


def axis_fit(src, dst, centre):
    """The best scale per axis about `centre` and move taking src onto dst (least squares, each axis on its own)."""
    s = np.ones(3)
    t = np.zeros(3)
    for a in range(3):
        A = np.c_[src[:, a] - centre[a], np.ones(len(src))]
        s[a], t[a] = np.linalg.lstsq(A, dst[:, a], rcond=None)[0]
    return s, t


class HeadFit:
    """The MetaHuman head lined up with a creator base's: p -> (flip(p) - centre) * scale + move."""

    def __init__(self, flip, centre, scale, move):
        self.flip, self.centre, self.scale, self.move = flip, centre, scale, move

    def apply(self, p):
        q = p * self.flip
        return (q - self.centre) * self.scale + self.move

    def describe(self):
        return f"scale {np.round(self.scale, 3).tolist()}, flip {self.flip.tolist()}"


def fit_head(mh_points, mh_head, body_points, body_head, nearest, rounds=6, log=print):
    """Lines the MetaHuman head (its points, head joint) up with the base's (its skin points, head joint). `nearest(p)`
    gives the base's closest skin point to each of p (n, 3). Turns it to face the same way (-y in Blender for both, but
    checked by the jaw), then fits a scale per axis and a move to the cranium: skull spheres first, then the closest
    points, a few rounds."""
    mh_head = mh_head if mh_head is not None else np.array([0.0, 0.0, np.percentile(mh_points[:, 2], 70)])
    body_crown = crown(body_points, body_head[2])
    b_centre, b_r = fit_sphere(body_crown)
    # The same cap on the MetaHuman head, as a share of the skull's size (its head joint can't be trusted, see crown).
    depth = (body_points[:, 2].max() - body_crown[:, 2].min()) / b_r
    m_crown0 = crown(mh_points, mh_head[2], depth * fit_sphere(crown(mh_points, 0.0, 0.06))[1])
    m_centre0, _ = fit_sphere(m_crown0)
    flip = np.ones(3)
    if face_side(mh_points, m_centre0) != face_side(body_points, b_centre):
        flip = np.array([-1.0, -1.0, 1.0])   # a half turn about the vertical
    m_points = mh_points * flip
    m_crown = m_crown0 * flip
    m_centre, m_r = fit_sphere(m_crown)
    # Start: the skull spheres on each other, scaled per axis by the cranium's spread.
    spread_m = np.percentile(m_crown, 97, axis=0) - np.percentile(m_crown, 3, axis=0)
    spread_b = np.percentile(body_crown, 97, axis=0) - np.percentile(body_crown, 3, axis=0)
    scale = np.clip(spread_b / np.maximum(spread_m, 1e-6), 0.6, 1.6)
    scale[2] = b_r / max(m_r, 1e-6)
    move = b_centre.copy()
    for k in range(rounds):
        moved = (m_crown - m_centre) * scale + move
        target = nearest(moved)
        miss = np.linalg.norm(target - moved, axis=1)
        keep = miss < max(np.percentile(miss, 90), 0.002)
        scale, move = axis_fit(m_crown[keep], target[keep], m_centre)
        log(f"head fit round {k + 1}: cranium off the base's skin median {np.median(miss) * 1000:.1f} mm, scale {np.round(scale, 3).tolist()}")
    return HeadFit(flip, m_centre, scale, move)


def resample(counts, pts, seg_len, max_segments):
    """Every strand resampled to points `seg_len` apart along it (its last piece shorter), at most max_segments: an
    (n, k + 1, 3) array and each strand's last point index."""
    n = len(counts)
    starts = np.concatenate([[0], np.cumsum(counts)[:-1]])
    lengths = np.zeros(n)
    seglen_all = np.linalg.norm(np.diff(pts, axis=0), axis=1)
    for i in range(n):
        s, c = starts[i], counts[i]
        lengths[i] = seglen_all[s:s + c - 1].sum()
    segs = np.clip(np.ceil(lengths / seg_len).astype(np.int64), 1, max_segments)
    k = int(segs.max())
    out = np.zeros((n, k + 1, 3))
    for i in range(n):
        s, c = starts[i], counts[i]
        p = pts[s:s + c]
        arc = np.concatenate([[0.0], np.cumsum(seglen_all[s:s + c - 1])])
        at = np.linspace(0.0, arc[-1], segs[i] + 1)
        for a in range(3):
            out[i, : segs[i] + 1, a] = np.interp(at, arc, p[:, a])
        out[i, segs[i] + 1:] = out[i, segs[i]]
    return out, segs


def push_clear(points, find, clearance):
    """Points pushed out of the skin to `clearance` along the nearest skin point's normal. find(p) -> (closest skin point,
    its normal) for each of p (m, 3). Works in place on (m, 3)."""
    loc, nrm = find(points)
    d = np.einsum("ij,ij->i", points - loc, nrm)
    inside = d < clearance
    points[inside] += nrm[inside] * (clearance - d[inside])[:, None]
    return int(inside.sum())


def import_style(body, style, strands_dir, fit, rng, find, find_far, log=print):
    """A MetaHuman groom (style["metahuman"]) moved onto `body` (grow_hair.Body): (pts, end_idx, roots, seg_len,
    width scale) in grow_hair's form. find(p): the closest skin point and normal for points near the head; find_far:
    the same for any point (looked for further)."""
    counts, pts = load_strands(os.path.join(strands_dir, style["metahuman"] + ".strands"))
    total = len(counts)
    budget = int(style.get("count", 60000))
    starts = np.concatenate([[0], np.cumsum(counts)[:-1]])
    if total > budget:
        pick = np.sort(rng.choice(total, size=budget, replace=False))
        idx = np.concatenate([np.arange(starts[i], starts[i] + counts[i]) for i in pick])
        pts = pts[idx]
        counts = counts[pick]
    width_scale = float(min(1.6, math.sqrt(total / max(1, len(counts)))))
    pts = fit.apply(pts)
    starts = np.concatenate([[0], np.cumsum(counts)[:-1]])
    # Roots onto the base's scalp: each strand shifted so its root sits just off the skin.
    roots = pts[starts]
    loc, nrm = find_far(roots)
    lift = style.get("root_clearance", 0.0012)
    shift = loc + nrm * lift - roots
    pts += np.repeat(shift, counts, axis=0)
    seg_len = float(style.get("seg_len", 0.004))
    arr, segs = resample(counts, pts, seg_len, int(style.get("max_segments", 220)))
    # Out of the skin, every point (twice: a push can move a point onto a neighbouring slope).
    clearance = float(style.get("clearance", 0.0012))
    flat = arr.reshape(-1, 3)
    pushed = 0
    for _ in range(2):
        pushed = push_clear(flat, find_far, clearance)
    arr = flat.reshape(arr.shape)
    log(f"{style['metahuman']}: {total} strands, {len(counts)} kept (width x{width_scale:.2f}), longest {segs.max() * seg_len * 100:.0f} cm, "
        f"roots moved median {np.median(np.linalg.norm(shift, axis=1)) * 1000:.1f} mm, {pushed} points pushed out of the skin")
    return arr, segs, arr[:, 0].copy(), seg_len, width_scale
