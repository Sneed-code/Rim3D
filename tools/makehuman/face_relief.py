"""The fine relief of a real face - pores, lip creases, the lines round eyes and nose - moved onto our heads' texture layout
(docs/design/photoreal-people.md "Real pores"). Made once; the result is in Git (assets/people_skin/relief.png).

Source: "Infinite, 3D Head Scan" by Lee Perry-Smith (www.triplegangers.com), Creative Commons Attribution 3.0 Unported; only its
displacement map is used, and only the part of it finer than about 2 mm: nothing of the man's own shape or colour is left.

  relief.png  2048 x 2048, half of the face (the other half reads it mirrored).  RG: normal (Unreal's, green down). B: height
              of the skin, 0.5 in the middle, pores and creases darker. A: 1.

Usage: blender -b --python face_relief.py -- <folder with LeePerrySmith.glb and Infinite-Level_02_Disp_NoSmoothUV-4096.jpg> <out folder>
(both from github.com/mrdoob/three.js, examples/models/gltf/LeePerrySmith). Needs scipy and OpenCV in Blender's Python."""
import json
import os
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import skin_rules  # noqa: E402
from makeup_sheet import lip_creases  # noqa: E402
from relief_clean import clean  # noqa: E402

# u0, v0, u1, v1 of the drawn half; SkinRulesCommandlet.cpp has the same numbers.
AREA = (0.7000, 0.5166, 0.9600, 0.7766)
SIZE = 2048
# The scan's landmarks on its own texture (thousandths, v down): the right side of the picture, then the middle line.
SCAN_MARKS = {"inner": (547, 296), "outer": (607, 300), "corner": (555, 467), "wing": (534, 405), "ear": (715, 385),
              "tip": (498, 385), "lip_top": (500, 451), "lip_low": (500, 484), "chin": (500, 588), "bridge": (500, 296)}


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


def read_glb(path):
    data = open(path, "rb").read()
    size = struct.unpack("<I", data[12:16])[0]
    head = json.loads(data[20:20 + size])
    blob = data[20 + size + 8:]

    def take(i):
        a = head["accessors"][i]
        v = head["bufferViews"][a["bufferView"]]
        kind = {5123: np.uint16, 5125: np.uint32, 5126: np.float32}[a["componentType"]]
        width = {"SCALAR": 1, "VEC2": 2, "VEC3": 3}[a["type"]]
        start = v.get("byteOffset", 0) + a.get("byteOffset", 0)
        return np.frombuffer(blob, kind, a["count"] * width, start).reshape(-1, width)
    prim = head["meshes"][0]["primitives"][0]
    return (take(prim["attributes"]["POSITION"]).astype(float), take(prim["attributes"]["TEXCOORD_0"]).astype(float),
            take(prim["indices"]).reshape(-1, 3).astype(int))


def at_uv(p, uv, tri, q):
    """The scan's surface point at a texture place."""
    a, b, c = (uv[tri[:, i]] for i in range(3))
    d = (b[:, 0] - a[:, 0]) * (c[:, 1] - a[:, 1]) - (c[:, 0] - a[:, 0]) * (b[:, 1] - a[:, 1])
    d = np.where(np.abs(d) < 1e-12, 1e-12, d)
    w1 = ((q[0] - a[:, 0]) * (c[:, 1] - a[:, 1]) - (c[:, 0] - a[:, 0]) * (q[1] - a[:, 1])) / d
    w2 = ((b[:, 0] - a[:, 0]) * (q[1] - a[:, 1]) - (q[0] - a[:, 0]) * (b[:, 1] - a[:, 1])) / d
    best = np.argmax(np.minimum(np.minimum(w1, w2), 1 - w1 - w2))
    return p[tri[best]].T @ np.array([1 - w1[best] - w2[best], w1[best], w2[best]])


def our_marks(mesh, sheet):
    eye, mouth = mesh.joint["l-eye"], mesh.joint["mouth"]
    _, _, edge = eye_opening(mesh, sheet)
    n = len(edge)
    skin = mesh.p[mesh.n[:, 2] > 0.1]

    def front(x, y):
        near = skin[np.argsort(np.hypot(skin[:, 0] - x, skin[:, 1] - y))[:12]]
        return near[near[:, 2].argmax()] * [0, 0, 1] + [x, y, 0]
    lips = mesh.p[mesh.groups["lips"]]
    mid = lips[np.abs(lips[:, 0]) < 0.4]
    line = skin[(np.abs(skin[:, 0]) < 0.3) & (skin[:, 2] > mouth[2])]
    nose = line[(line[:, 1] > mid[:, 1].max()) & (line[:, 1] < eye[1])]
    tip = nose[nose[:, 2].argmax()]
    low = line[(line[:, 1] < mid[:, 1].min() - 1.0) & (line[:, 1] > mid[:, 1].min() - 4.0)]
    chin = low[low[:, 2].argmax()]
    wing = mesh.p[(mesh.p[:, 0] > 0) & (np.abs(mesh.p[:, 1] - tip[1] + 0.3) < 0.8) & (mesh.p[:, 2] > tip[2] - 2.2)]
    wing = wing[(wing[:, 0] < 2.6)]
    wing = wing[wing[:, 0].argmax()]
    ears = mesh.p[mesh.groups["ears"]]
    ears = ears[ears[:, 0] > 0]
    ear = ears[ears[:, 2].argmax()]
    corner = lips[lips[:, 0].argmax()]
    print("ours:", "tip", tip.round(2), "chin", chin.round(2), "wing", wing.round(2), "ear", ear.round(2), "corner", corner.round(2))
    return {"inner": front(eye[0] - edge[0], eye[1]), "outer": front(eye[0] + edge[n // 2], eye[1]), "corner": corner, "wing": wing, "ear": ear,
            "tip": tip * [0, 1, 1], "lip_top": front(0, mid[:, 1].max()), "lip_low": front(0, mid[:, 1].min()), "chin": chin * [0, 1, 1],
            "bridge": front(0, eye[1])}


def warp(src, dst):
    """The similarity and then the smooth spline that take src onto dst."""
    ms, md = src.mean(0), dst.mean(0)
    u, d, vt = np.linalg.svd((dst - md).T @ (src - ms))
    s = np.diag([1, 1, np.sign(np.linalg.det(u @ vt))])
    rot = u @ s @ vt
    k = np.trace(np.diag(d) @ s) / ((src - ms) ** 2).sum()
    first = lambda p: (p - ms) @ rot.T * k + md
    a = first(src)
    n = len(a)
    m = np.zeros((n + 4, n + 4))
    m[:n, :n] = np.linalg.norm(a[:, None] - a[None], axis=2) + 0.02 * np.eye(n)
    m[:n, n:] = np.c_[np.ones(n), a]
    m[n:, :n] = m[:n, n:].T
    x = np.linalg.solve(m, np.r_[dst - a, np.zeros((4, 3))])

    def go(p):
        q = first(p)
        return q + np.linalg.norm(q[:, None] - a[None], axis=2) @ x[:n] + np.c_[np.ones(len(q)), q] @ x[n:]
    return go, float(np.linalg.norm(a - dst, axis=1).mean())


def main():
    skin_rules.ensure_modules()
    import cv2
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    source, out = (os.path.abspath(a) for a in sys.argv[sys.argv.index("--") + 1:][:2])
    mesh = skin_rules.Mesh()
    small = SIZE // 4
    sheet = skin_rules.Sheet(mesh, AREA, small)
    mirror = -1 if np.median(sheet.pos[sheet.hit][:, 0]) < 0 else 1
    sheet.pos[..., 0] *= mirror
    sheet.nrm[..., 0] *= mirror
    p, uv, tri = read_glb(os.path.join(source, "LeePerrySmith.glb"))
    uv[:, 1] = 1.0 - uv[:, 1]               # the model counts v from the bottom of its pictures
    marks = our_marks(mesh, sheet)
    src, dst = [], []
    for name, (x, y) in SCAN_MARKS.items():
        for side in ((1,) if abs(x - 500) < 5 else (1, -1)):
            at = at_uv(p, uv, tri, (0.5 + side * (x - 500) / 1000, y / 1000))
            src.append(at)
            dst.append(marks[name] * [side, 1, 1])
    src, dst = np.array(src), np.array(dst)
    flip = src[0][0] < 0                    # the picture's right side may be the model's right or left
    if flip:
        dst[:, 0] *= -1
    go, miss = warp(src, dst)
    print(f"landmarks: {len(src)}, {miss:.2f} cm off before the spline")
    q = go(p)
    tree = BVHTree.FromPolygons([Vector(v) for v in q], [tuple(map(int, t)) for t in tri])
    places = np.zeros((small, small, 2), np.float32)
    far = np.zeros((small, small), np.float32)
    want = sheet.pos * ([-1, 1, 1] if flip else [1, 1, 1])
    last = (0.5, 0.5)
    for i in range(small):
        for j in range(small):
            hit, _, face, dist = tree.find_nearest(Vector(want[i, j].tolist()))
            if hit is None:
                places[i, j], far[i, j] = last, 9
                continue
            a, b, c = q[tri[face]]
            e1, e2, e3 = b - a, c - a, np.array(hit) - a
            d11, d12, d22, d31, d32 = e1 @ e1, e1 @ e2, e2 @ e2, e3 @ e1, e3 @ e2
            det = max(d11 * d22 - d12 * d12, 1e-12)
            w1, w2 = (d22 * d31 - d12 * d32) / det, (d11 * d32 - d12 * d31) / det
            last = places[i, j] = uv[tri[face]].T @ [1 - w1 - w2, w1, w2]
            far[i, j] = dist
    places = cv2.GaussianBlur(places, (0, 0), 1.2)
    big = cv2.resize(places, (SIZE, SIZE), interpolation=cv2.INTER_CUBIC)
    disp = cv2.imread(os.path.join(source, "Infinite-Level_02_Disp_NoSmoothUV-4096.jpg"), cv2.IMREAD_GRAYSCALE).astype(np.float32) / 255
    n = disp.shape[0]
    # Only what is finer than about 2 mm (the scan's head is some 25 cm across half of its texture: 0.1 mm a texel).
    fine = cv2.GaussianBlur(disp, (0, 0), 0.8) - cv2.GaussianBlur(disp, (0, 0), 8)
    got = cv2.remap(fine, big[..., 0] * n - 0.5, big[..., 1] * n - 0.5, cv2.INTER_CUBIC, borderMode=cv2.BORDER_REPLICATE)
    # Where the two surfaces are far apart, and inside the eye and the mouth, there is nothing to tell.
    full = skin_rules.Sheet(mesh, AREA, SIZE)
    keep = cv2.resize(skin_rules.step(1.2, 0.5, far).astype(np.float32), (SIZE, SIZE)) * skin_rules.step(-0.1, 0.25, full.nrm[..., 2])
    full.pos[..., 0] *= mirror
    eye = np.linalg.norm((full.pos - mesh.joint["l-eye"])[..., :2] / [1.55, 0.75], axis=-1)       # the scan's eyes are shut
    keep = keep * skin_rules.step(0.85, 1.15, eye)
    # Even out: the cheek's faint pores and the lips' deep creases both within the picture's range, the strong ones softly held.
    local = np.sqrt(cv2.GaussianBlur(got * got, (0, 0), 60) + 1e-9)
    got = got / np.maximum(local, np.percentile(local[full.hit], 45)) * keep
    got = np.where(got > 0, np.tanh(got / 1.2) * 1.2, np.tanh(got / 3.0) * 3.0)      # pores go in; spots that stand out are held down
    ramp = np.minimum(np.arange(SIZE)[::-1], np.arange(SIZE)) / 60.0
    ramp = np.clip(ramp, 0, 1)
    edge = np.minimum(np.clip(np.arange(SIZE)[::-1] / 60.0, 0, 1)[:, None], ramp[None])
    # The scan's lips are nearly smooth where ours are widest: creases of our own over its own, across the lips.
    lips, crease = lip_creases(mesh, skin_rules.Sheet(mesh, AREA, SIZE // 2))
    got = got + cv2.resize((crease * lips).astype(np.float32), (SIZE, SIZE), interpolation=cv2.INTER_CUBIC) * 2.6
    got *= edge
    fill = lambda a: a[full.near[0], full.near[1]]
    got = fill(got)
    slope = 0.10
    nx, ny = -np.gradient(got, axis=1) * slope * 2, -np.gradient(got, axis=0) * slope * 2
    length = np.sqrt(nx ** 2 + ny ** 2 + 1)
    os.makedirs(out, exist_ok=True)
    picture = np.dstack([nx / length * 0.5 + 0.5, ny / length * 0.5 + 0.5, got / 6.0 + 0.5, np.ones_like(got)])
    skin_rules.save(os.path.join(out, "relief.png"), *np.moveaxis(clean(picture)[0], 2, 0))       # the man's own nostrils, lids, ears and scars out


if __name__ == "__main__":
    main()
