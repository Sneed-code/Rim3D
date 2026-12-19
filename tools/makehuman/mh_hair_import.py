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


def crown(points, head_z):
    """The points of the head above the ears (as grow_hair.Body picks the skull's): the cranium hair grows on."""
    top = points[:, 2].max()
    cut = head_z + 0.55 * (top - head_z)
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
    m_crown0 = crown(mh_points, mh_head[2])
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
    trimmed, _ = trim_fringe(arr, segs, body, log, style, seg_len) if style.get("trim_fringe", True) else (0, "off")
    lifted = lift_front(arr, segs, body, find_far, float(style.get("front_clearance", 0.0035)))
    log(f"{style['metahuman']}: fringe ends cut above the brows on {trimmed} strands, {lifted} forehead points lifted clear")
    log(f"{style['metahuman']}: {total} strands, {len(counts)} kept (width x{width_scale:.2f}), longest {segs.max() * seg_len * 100:.0f} cm, "
        f"roots moved median {np.median(np.linalg.norm(shift, axis=1)) * 1000:.1f} mm, {pushed} points pushed out of the skin")
    return arr, segs, arr[:, 0].copy(), seg_len, width_scale


def face_zone(body):
    """What the fringe rules need of a head (grow_hair.Body with .eyes): (sign of y towards the face, middle x, the
    brow line's height, the chin's height), or None without the eyes."""
    if getattr(body, "eyes", None) is None:
        return None
    centre, top = body.eyes
    sign = face_side(body.verts, body.skull)
    return sign, float(centre[0]), float(top) + 0.008, float(body.heights["chin"])


FRINGE_REMOVE_SHARE = 0.015
FRINGE_STUB = 0.015


def fringe_strands(arr, segs, body):
    """Which strands come down in front of the face (between the outer corners of the eyes, above the chin, below the
    brow line), and the first point of each that does; (cut mask, first index), or None without the eyes."""
    zone = face_zone(body)
    if zone is None:
        return None
    sign, mid_x, brow_z, chin_z = zone
    front = (arr[:, :, 1] - body.skull[1]) * sign > 0.45 * body.skull_r
    inside = (np.abs(arr[:, :, 0] - mid_x) < 0.05) & (arr[:, :, 2] < brow_z) & (arr[:, :, 2] > chin_z)
    over = front & inside
    over[:, 0] = False   # the root never counts (a hairline that low is the style's own)
    k = arr.shape[1]
    idx = np.arange(k)[None, :]
    over &= idx <= segs[:, None]
    cut = over.any(axis=1)
    return cut, np.where(cut, over.argmax(axis=1), k)


def fringe_mode(style, share):
    """"remove" (the style's front hair over the face goes, back to a stub at its root) or "trim" (cut at the brows),
    for a style whose share of strands comes down over the eyes. A style's own "fringe" ("remove", "trim") wins; else a
    style with more than FRINGE_REMOVE_SHARE of its strands over the eyes is a bangs style and loses them (sneed
    2026-12-09: fringes cut at the brows still sagged into the forehead and the face), and one with a few stray wisps
    (the pixie) is only trimmed, as before."""
    mode = style.get("fringe")
    if mode in ("remove", "trim"):
        return mode
    return "remove" if share > FRINGE_REMOVE_SHARE else "trim"


def trim_fringe(arr, segs, body, log=print, style=None, seg_len=0.004):
    """First pass for the authored cut only. Hat compression and scalp fitting can move even
    short stubs, so grow_hair calls check_hair.finish after ALL passes, including undercoats.
    A fringe stays off the face (sneed 2026-12-03: the bangs of "Long with bangs" and "Bob with bangs" hung through
    the forehead and over the eyes; 2026-12-09: some styles still went into the forehead and face). The grooms were made
    on the MetaHuman's head, whose bangs stop at its brows; fitted to our heads by the cranium, the face under them sits
    differently and they came down over the eyes. Any strand that comes down in front of the face is cut: where it first
    goes below the brows in a style with only a few such strands (fringe_mode "trim"), or back to a short stub at its
    root in a bangs style ("remove": its front hair goes, the undercoat keeps the scalp covered). Works in place on
    (n, k + 1, 3) points and their last indices; returns (how many strands were cut, the mode)."""
    found = fringe_strands(arr, segs, body)
    if found is None:
        log("fringe: no eyes on this body, fringes left as they are")
        return 0, "none"
    cut, first = found
    share = float(cut.sum()) / max(1, len(segs))
    mode = fringe_mode(style or {}, share)
    stub = max(1, int(math.ceil(FRINGE_STUB / max(seg_len, 1e-4))))
    for i in np.nonzero(cut)[0]:
        last = max(1, int(first[i]) - 1)
        if mode == "remove":
            last = min(last, stub)
        segs[i] = last
        arr[i, last + 1:] = arr[i, last]
    log(f"fringe: {share * 100:.1f}% of strands over the eyes, {mode}")
    return int(cut.sum()), mode


def lift_front(arr, segs, body, find, clearance):
    """Fringe and front hair over the forehead stands at least `clearance` off the skin (the rest keeps the style's own
    1.2 mm): the physics lets hair settle a little onto the forehead's collision, and lying that close it went into the
    forehead at rest. Returns how many points moved."""
    zone = face_zone(body)
    if zone is None:
        return 0
    sign, mid_x, brow_z, _ = zone
    front = (arr[:, :, 1] - body.skull[1]) * sign > 0.3 * body.skull_r
    band = front & (np.abs(arr[:, :, 0] - mid_x) < 0.075) & (arr[:, :, 2] >= brow_z - 0.002) & (arr[:, :, 2] < body.skull[2] + 0.4 * body.skull_r)
    if not band.any():
        return 0
    pts = arr[band]
    moved = push_clear(pts, find, clearance)
    arr[band] = pts
    for i in range(len(segs)):
        arr[i, segs[i] + 1:] = arr[i, segs[i]]
    return moved


def undercoat(arr, segs, seg_len, body, find, rng, share=0.5, length=0.035, low=0.0007, high=0.0018):
    """The undercoat of an imported style (as grow_hair.undercoat_style makes for the grown ones; sneed 2026-12-03: the top
    of "Long clumped" showed the scalp between its clumps): a share of its strands' first `length` metres, pressed
    flat between `low` and `high` off the scalp, worn still under the style so wherever it parts the scalp reads as hair.
    Returns (points, last indices, roots)."""
    n = len(segs)
    pick = np.sort(rng.choice(n, size=min(n, max(200, int(n * share))), replace=False))
    k = max(2, int(math.ceil(length / seg_len)))
    sub = arr[pick, : k + 1].copy()
    usegs = np.minimum(segs[pick], k)
    for i in range(len(pick)):
        sub[i, usegs[i] + 1:] = sub[i, usegs[i]]
    flat = sub.reshape(-1, 3)
    loc, nrm = find(flat)
    d = np.einsum("ij,ij->i", flat - loc, nrm)
    flat[:] = loc + nrm * np.clip(d, low, high)[:, None]
    sub = flat.reshape(sub.shape)
    return sub, usegs, sub[:, 0].copy()
