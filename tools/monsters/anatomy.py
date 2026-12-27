"""Real anatomy under any two-legged monster (docs/design/monster-making.md "From real anatomy"): the bones and muscles of a person
(BodyParts3D, CC BY 4.0: Skeleton.npz, Muscles.npz, see tools/monsters/fetch_anatomy.py), each carried along to the monster's own joints and
thickness, then melted into sculpt.py's field. What sculpt puts on after that is fat, folds, a face, hands and feet.

  flesh({"Arm_L": (shoulder, elbow, front, thick), ...})      thick: how much thicker than the person's, one number or (sideways, deep)

Metres, face to -Y, left +X. A muscle's points go with the bones they touch, so it stays where it is fixed on both."""
import os

import numba
import numpy as np
from scipy import ndimage
from scipy.spatial import cKDTree

import sculpt
from sculpt import V, unit

DATA = os.environ.get("ANATOMY", "/home/user/w")
PARTS = {"Pelvis": "sacrum hip_", "Loin": "L1 L2 L3 L4 L5", "Chest": "T1 T2 T3 T4 T5 T6 T7 T8 T9 T10 T11 T12 rib_ cartilage_ body_of_sternum manubrium xiphoid", "Neck": "C2 C3 C4 C5 C6 C7 hyoid",
         "Head": "C1 occipital frontal parietal temporal sphenoid ethmoid maxilla mandible zygomatic nasal tooth_ vomer palatine",
         "Clav": "clavicle scapula", "Arm": "humerus", "Fore": "ulna radius", "Hand": "capitate metacarpal finger lunate scaphoid trapez hamate triquetral pisiform", "Thigh": "femur patella", "Shin": "tibia fibula", "Foot": "talus calcaneus cuboid navicular cuneiform metatarsal toe"}
SIDED = ("Clav", "Arm", "Fore", "Hand", "Thigh", "Shin", "Foot")


def person():
    """Its bones by part (left and right apart), and its joints."""
    g = np.load(os.path.join(DATA, "Skeleton.npz"))
    names = [str(n) for n in g["names"]]
    out = {}
    for part, words in PARTS.items():
        for n in names:
            if any((n == w if w[0] in "CTL" and w[1:].isdigit() else w in n) for w in words.split()):
                key = part + "_" + n[-1] if part in SIDED and n[-2] == "_" else part
                out.setdefault(key, []).append((g["P_" + n].astype(float), g["F_" + n]))
    P = lambda n: g["P_" + n].astype(float)
    j = {}
    for s in "LR":
        fem, hum, rad, uln, tib, ta = (P(f"{n}_{s}") for n in ("femur", "humerus", "radius", "ulna", "tibia", "talus"))
        ax = abs(fem[:, 0])
        j["hip_" + s] = fem[(ax < ax.min() + 0.040) & (fem[:, 2] > 0.85)].mean(0)
        j["knee_" + s] = (fem[fem[:, 2] < fem[:, 2].min() + 0.03].mean(0) + tib[tib[:, 2] > tib[:, 2].max() - 0.02].mean(0)) / 2
        j["ankle_" + s] = ta.mean(0)
        ax = abs(hum[:, 0])
        j["shoulder_" + s] = hum[(ax < ax.min() + 0.035) & (hum[:, 2] > hum[:, 2].max() - 0.05)].mean(0)
        j["elbow_" + s] = (hum[hum[:, 2] < hum[:, 2].min() + 0.025].mean(0) + uln[uln[:, 2] > uln[:, 2].max() - 0.025].mean(0)) / 2
        j["wrist_" + s] = (rad[rad[:, 2] < rad[:, 2].min() + 0.012].mean(0) + P(f"lunate_{s}").mean(0)) / 2
        j["knuckle_" + s] = P(f"finger3_proximal_{s}").mean(0)
        j["toe_" + s] = P(f"toe3_proximal_{s}").mean(0)
        j["clav_" + s] = P(f"clavicle_{s}")[abs(P(f"clavicle_{s}")[:, 0]) < 0.03].mean(0)
    mid = lambda n: P(n).mean(0) * (0, 1, 1)
    j.update(tail=mid("sacrum") - (0, 0, 0.05), loin=mid("L5"), waist=mid("T12"), nape=mid("C7"), skull=mid("C1"), crown=P("frontal").mean(0) * (0, 1, 1) + (0, 0.03, 0.05))
    return out, j


ENDS = {"Pelvis": ("tail", "loin"), "Loin": ("loin", "waist"), "Chest": ("waist", "nape"), "Neck": ("nape", "skull"), "Head": ("skull", "crown"), "Clav": ("clav", "shoulder"), "Arm": ("shoulder", "elbow"),
        "Fore": ("elbow", "wrist"), "Hand": ("wrist", "knuckle"), "Thigh": ("hip", "knee"), "Shin": ("knee", "ankle"), "Foot": ("ankle", "toe")}


def basis(d, front):
    d = unit(d)
    f = unit(V(front, float) - d * (d @ V(front, float)))
    return np.stack([np.cross(d, f), f, d], 1)


def carriers(goal):
    """For every part: x -> to + M (x - from)."""
    bones, j = person()
    out = {}
    for key, (a, b, front, thick) in goal.items():
        part, s = (key[:-2], key[-2:]) if key[-2] == "_" else (key, "")
        ha, hb = (j[n + s] for n in ENDS[part])
        a, b = V(a, float), V(b, float)
        side, deep = np.broadcast_to(thick, 2)
        hf = (0, 0, 1) if part in ("Foot", "Clav") else (0, -1, 0)
        out[key] = (ha, a, basis(b - a, front) @ np.diag([side, deep, np.linalg.norm(b - a) / np.linalg.norm(hb - ha)]) @ basis(hb - ha, hf).T)
    return bones, out


@numba.njit(cache=True)
def fill(p, f, occ):
    """Marks every cell whose middle lies inside a closed shape: along each column, between the 1st and 2nd wall, 3rd and 4th ..."""
    nx, ny, nz = occ.shape
    lo, hi = np.empty(2, np.int64), np.empty(2, np.int64)
    for k in range(2):
        lo[k], hi[k] = max(0, int(np.floor(p[:, k].min()))), min((nx, ny)[k] - 1, int(np.ceil(p[:, k].max())))
    w, h = hi[0] - lo[0] + 1, hi[1] - lo[1] + 1
    if w <= 0 or h <= 0:
        return
    n = np.zeros((w, h), np.int32)
    z = np.empty((w, h, 48), np.float32)
    for t in range(len(f)):
        a, b, c = p[f[t, 0]], p[f[t, 1]], p[f[t, 2]]
        den = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
        if abs(den) < 1e-12:
            continue
        for x in range(max(lo[0], int(np.ceil(min(a[0], b[0], c[0])))), min(hi[0], int(np.floor(max(a[0], b[0], c[0])))) + 1):
            for y in range(max(lo[1], int(np.ceil(min(a[1], b[1], c[1])))), min(hi[1], int(np.floor(max(a[1], b[1], c[1])))) + 1):
                u = ((b[1] - c[1]) * (x - c[0]) + (c[0] - b[0]) * (y - c[1])) / den
                v = ((c[1] - a[1]) * (x - c[0]) + (a[0] - c[0]) * (y - c[1])) / den
                if u >= 0 and v >= 0 and u + v <= 1:
                    i, k = x - lo[0], y - lo[1]
                    if n[i, k] < 48:
                        z[i, k, n[i, k]] = u * a[2] + v * b[2] + (1 - u - v) * c[2]
                        n[i, k] += 1
    for i in range(w):
        for k in range(h):
            m = n[i, k]
            if m < 2:
                continue
            q = np.sort(z[i, k, :m])
            for e in range(0, m - 1, 2):
                for zz in range(max(0, int(np.ceil(q[e]))), min(nz - 1, int(np.floor(q[e + 1]))) + 1):
                    occ[i + lo[0], k + lo[1], zz] = True


def flesh(goal, skin=0.012, close=0.03, soft=1.3, without=(), big=None, step=0.011):
    """Bones and muscles on the monster's joints, as one closed body in the field. `skin`: how thick it lies over them, `close`: gaps narrower than
    twice this fill up, `big`: {word in a muscle's name: how much fatter}, `step`: its own grid, coarser than the field: muscle under skin has no finer shape."""
    bones, go = carriers(goal)
    keys = [k for k in go if k in bones]
    trees = [cKDTree(np.concatenate([p for p, _ in bones[k]])[::3]) for k in keys]
    A = [go[k] for k in keys]
    st = max(step, sculpt.STEP)
    size = tuple(int(np.ceil((n - 1) * sculpt.STEP / st)) + 2 for n in sculpt.SIZE)
    occ = np.zeros(size, bool)

    def carry(p, only=None):
        if only is not None:
            w = np.zeros((len(p), len(keys)))
            w[:, only] = 1
        else:
            d = np.stack([t.query(p, workers=-1)[0] for t in trees], 1)
            w = 1 / (d + 0.006) ** 3
            w[w < w.max(1, keepdims=True) * 0.02] = 0
            w /= w.sum(1, keepdims=True)
        out = np.zeros_like(p)
        for i, (h, a, m) in enumerate(A):
            if w[:, i].any():
                out += w[:, i, None] * (a + (p - h) @ m.T)
        return out
    put = lambda p, f: fill(((p - sculpt.LO) / st).astype(np.float64), np.asarray(f, np.int64), occ)
    for i, k in enumerate(keys):
        for p, f in bones[k]:
            put(carry(p, i), f)
    g = np.load(os.path.join(DATA, "Muscles.npz"))
    used = 0
    for q, n in zip(g["ids"], g["names"]):
        p, l = g[f"P_{q}"].astype(float), str(n).lower()
        if any(w in l for w in without):
            continue
        far = min(t.query(p[::7])[0].min() for t in trees)
        if far > 0.05:
            continue
        s = next((v for w, v in (big or {}).items() if w in l), 1.0)
        c = carry(p)
        if s != 1.0:                                                                       # fatter round its own long axis, its ends stay put
            m = c.mean(0)
            _, _, ax = np.linalg.svd(c[:: max(1, len(c) // 400)] - m, full_matrices=False)
            t = (c - m) @ ax[0]
            u = (t - t.min()) / np.ptp(t)
            c = c + (c - m - t[:, None] * ax[0]) * ((s - 1) * np.sin(np.pi * u) ** 0.7)[:, None]
        put(c, g[f"F_{q}"])
        used += 1
    f = (ndimage.distance_transform_edt(~occ) - ndimage.distance_transform_edt(occ)).astype(np.float32) * st
    f = ndimage.gaussian_filter(f, 0.8)
    if close:                                                                              # out by `close`, back by as much: grooves stay, holes go
        o = f < close
        g2 = (ndimage.distance_transform_edt(~o) - ndimage.distance_transform_edt(o)).astype(np.float32) * st + close
        f = np.minimum(f, sculpt.smin(f, g2, 0.012))
    f = ndimage.gaussian_filter(f, soft) - skin
    for ax, n in enumerate(sculpt.SIZE):                                                   # onto the field's own grid
        x = np.arange(n) * sculpt.STEP / st
        i = np.minimum(x.astype(int), f.shape[ax] - 2)
        t = (x - i).astype(np.float32).reshape([-1 if k == ax else 1 for k in range(3)])
        f = np.take(f, i, ax) * (1 - t) + np.take(f, i + 1, ax) * t
    np.minimum(sculpt.F, f, out=sculpt.F)
    print("anatomy:", len(keys), "parts,", used, "muscles", flush=True)
    return go
