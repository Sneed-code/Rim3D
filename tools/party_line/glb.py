"""Puts a creature made by rule in one glTF file for the game: mesh, two materials, skeleton and every movement.

Written straight from the numbers, so each movement arrives as it was checked, at its own 60 pictures a second.
Used by tools/party_line/pack.py (the Guess) and tools/monsters/pack.py."""
import io
import json
import os
import struct

import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt

FPS = 60
Image.MAX_IMAGE_PIXELS = None
AXES = np.array(((1, 0, 0), (0, 0, 1), (0, -1, 0)), float)       # ours (z up) to glTF's (y up), as Blender writes it


def picture(stem, what):
    im = Image.open(f"{stem}_{what}.png")
    if im.mode.startswith("I"):                                  # 16 bits a colour
        return Image.fromarray((np.asarray(im, np.float32) / 257).round().astype(np.uint8))
    return im.convert("L" if what in ("Rough", "Metal", "AO") else "RGB")


def bled(rgb, bare):
    """The gaps between the charts take the nearest paint, so nothing dark creeps in from afar."""
    if not bare.any():
        return rgb
    y, x = distance_transform_edt(bare, return_distances=False, return_indices=True)
    return rgb[y, x]


def sheets(stem, small=False):
    """Colour, then shade, roughness and metal in one, then bumps, then (only where there is one) light of its own. `small`: bumps as a JPEG too, a fifth of the size (the game packs them anyway)."""
    base = np.asarray(picture(stem, "BaseColor"))
    bare = base.max(2) == 0
    rough, ao = np.asarray(picture(stem, "Rough")), np.asarray(picture(stem, "AO"))
    if ao.shape != rough.shape:
        ao = np.asarray(picture(stem, "AO").resize(rough.shape[::-1], Image.BICUBIC))
    metal = np.asarray(picture(stem, "Metal")) if os.path.exists(f"{stem}_Metal.png") else np.zeros_like(rough)
    orm = np.dstack([ao, rough, metal])
    out = []
    for rgb, kind in ((base, "JPEG"), (orm, "JPEG"), (np.asarray(picture(stem, "Normal")), "JPEG" if small else "PNG")):
        b = io.BytesIO()
        Image.fromarray(bled(rgb, bare)).save(b, kind, **({"quality": (91 if rgb is not base and rgb is not orm else 88) if small else 95, "subsampling": 0} if kind == "JPEG" else {"compress_level": 6}))
        out.append((b.getvalue(), "image/" + kind.lower()))
    if os.path.exists(f"{stem}_Glow.png"):
        b = io.BytesIO()
        picture(stem, "Glow").save(b, "JPEG", quality=95, subsampling=0)
        out.append((b.getvalue(), "image/jpeg"))
    return out


class File:
    def __init__(self):
        self.blob, self.views, self.access = bytearray(), [], []

    def view(self, data, target=None):
        while len(self.blob) % 4:
            self.blob.append(0)
        self.views.append({"buffer": 0, "byteOffset": len(self.blob), "byteLength": len(data), **({"target": target} if target else {})})
        self.blob += data
        return len(self.views) - 1

    def add(self, a, kind, target=None, ends=False):
        a = np.ascontiguousarray(a)
        code = {"f": 5126, "I": 5125, "H": 5123}[a.dtype.char if a.dtype.char != "L" else "I"]
        self.access.append({"bufferView": self.view(a.tobytes(), target), "componentType": code, "count": len(a), "type": kind,
                            **({"min": np.atleast_1d(a.min(0)).tolist(), "max": np.atleast_1d(a.max(0)).tolist()} if ends else {})})
        return len(self.access) - 1


def quats(R):
    """Turns (n,3,3) as x y z w, each the near way round from the one before."""
    from scipy.spatial.transform import Rotation
    q = Rotation.from_matrix(R).as_quat()
    for i in range(1, len(q)):
        if q[i] @ q[i - 1] < 0:
            q[i] = -q[i]
    return q.astype(np.float32)


def normals(P, F):
    """Smooth, also over the cuts between its charts, where a point is there twice."""
    _, one = np.unique(P.round(5), axis=0, return_inverse=True)
    one = one.reshape(-1)
    n = np.cross(P[F[:, 1]] - P[F[:, 0]], P[F[:, 2]] - P[F[:, 0]])
    out = np.zeros_like(P)
    for k in range(3):
        np.add.at(out, one[F[:, k]], n)
    out = out[one]
    return out / np.maximum(np.linalg.norm(out, axis=1), 1e-12)[:, None]


def write(out, model, stem, name, rig, moves, glow=1.0, small=False, marks=0):
    """`stem`: the sheets' path up to _Skin_ and _Hard_; `name`: what the materials and pictures are called; `glow`: how strong white is on a glow sheet; `marks`: which of its sheets takes them (0 the skin, 1 the hard one)."""
    d, f = rig.d, File()
    P, F, UV, slot = rig.P, d["F"], d["UV"], d["slot"]
    N = normals(P, F)
    names, parent = rig.names, rig.parent
    # (All but the one that takes marks lie one sheet to the left: the pictures repeat, so it looks the same, and M_BodyMarks, laid over the whole body, knows where it belongs.)
    prims, parts = [], ("Skin", "Hard", "Gear")[:int(slot.max()) + 1]      # (gear: what one of a kind wears, tools/monsters/wear_gear.py)
    for s in range(len(parts)):
        tri = F[slot == s]
        v, back = np.unique(tri, return_inverse=True)
        w = rig.W[v] / rig.W[v].sum(1, keepdims=True)
        prims.append({"attributes": {"POSITION": f.add((P[v] @ AXES.T).astype(np.float32), "VEC3", 34962, True), "NORMAL": f.add((N[v] @ AXES.T).astype(np.float32), "VEC3", 34962),
                                     "TEXCOORD_0": f.add(np.c_[UV[v][:, 0] - (s != marks), 1 - UV[v][:, 1]].astype(np.float32), "VEC2", 34962),
                                     "JOINTS_0": f.add(np.where(w > 0, rig.I[v], 0).astype(np.uint16), "VEC4", 34962), "WEIGHTS_0": f.add(w.astype(np.float32), "VEC4", 34962)},
                      "indices": f.add(back.reshape(-1).astype(np.uint32), "SCALAR", 34963), "material": s})
    head = rig.head @ AXES.T
    nodes = [{"name": n, "translation": (head[i] - (head[parent[i]] if parent[i] >= 0 else 0)).tolist()} for i, n in enumerate(names)]
    for i, p in enumerate(parent):
        if p >= 0:
            nodes[p].setdefault("children", []).append(i)
    bind = np.tile(np.eye(4, dtype=np.float32), (len(names), 1, 1))
    bind[:, 3, :3] = -head                                       # by columns
    nodes.append({"name": model + "_Rig", "children": [0]})
    nodes.append({"name": model, "mesh": 0, "skin": 0})

    clips = []
    for move in (str(n) for n in moves["names"]):
        G, J = moves[move + "_G"].astype(float), moves[move + "_J"].astype(float)
        times = f.add(np.arange(len(G), dtype=np.float32) / FPS, "SCALAR", None, True)
        clip = {"name": move, "samplers": [], "channels": []}

        def track(node, path, values, kind):
            clip["samplers"].append({"input": times, "output": f.add(values, kind), "interpolation": "LINEAR"})
            clip["channels"].append({"sampler": len(clip["samplers"]) - 1, "target": {"node": node, "path": path}})
        for i, p in enumerate(parent):
            if p < 0:
                R, T = G[:, i], J[:, i]
            else:
                inv = np.transpose(G[:, p], (0, 2, 1))
                R, T = inv @ G[:, i], np.einsum("nij,nj->ni", inv, J[:, i] - J[:, p])
            track(i, "rotation", quats(AXES @ R @ AXES.T), "VEC4")
            rest = rig.head[i] - (rig.head[p] if p >= 0 else 0)
            if p < 0 or np.abs(T - rest).max() > 1e-4:
                track(i, "translation", (T @ AXES.T).astype(np.float32), "VEC3")
        clips.append(clip)

    images, materials = [], []
    for part in parts:
        n = len(images)
        for data, mime in sheets(f"{stem}_{part}", small):
            images.append({"bufferView": f.view(data), "mimeType": mime, "name": f"T_{name}_{part}_{('BaseColor', 'ORM', 'Normal', 'Glow')[len(images) - n]}"})
        materials.append({"name": f"{name}_{part}", "pbrMetallicRoughness": {"baseColorTexture": {"index": n}, "metallicRoughnessTexture": {"index": n + 1}},
                          "normalTexture": {"index": n + 2}, "occlusionTexture": {"index": n + 1},
                          **({"emissiveTexture": {"index": n + 3}, "emissiveFactor": [1, 1, 1], "extensions": {"KHR_materials_emissive_strength": {"emissiveStrength": glow}}} if len(images) > n + 3 else {})})
    doc = {"asset": {"version": "2.0", "generator": "tools/party_line/glb.py"}, "scene": 0, "scenes": [{"nodes": [len(names), len(names) + 1]}], "nodes": nodes,
           "meshes": [{"name": model, "primitives": prims}], "skins": [{"joints": list(range(len(names))), "skeleton": 0, "inverseBindMatrices": f.add(bind, "MAT4")}],
           "animations": clips, "images": images, "textures": [{"source": i, "sampler": 0} for i in range(len(images))], "samplers": [{"magFilter": 9729, "minFilter": 9987}],
           "materials": materials, **({"extensionsUsed": ["KHR_materials_emissive_strength"]} if any("extensions" in q for q in materials) else {}), "accessors": f.access, "bufferViews": f.views, "buffers": [{"byteLength": len(f.blob)}]}
    text = json.dumps(doc, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    f.blob += b"\0" * (-len(f.blob) % 4)
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, "wb") as h:
        h.write(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(f.blob)) + struct.pack("<I4s", len(text), b"JSON") + text + struct.pack("<I4s", len(f.blob), b"BIN\0") + f.blob)
    print("PACKED", out, os.path.getsize(out) >> 20, "MB", sum(int((slot == s).sum()) for s in range(len(parts))), "triangles", [c["name"] for c in clips])
