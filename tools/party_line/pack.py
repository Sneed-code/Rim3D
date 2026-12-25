"""Puts the Guess in one file for the game: mesh, two materials, skeleton and every movement (docs/design/party-line.md).

  python3 tools/party_line/pack.py <folder with Body.npz, Moves.npz and T_Guess_*.png> <out.glb> [--art]

Written as glTF straight from the numbers, so each movement arrives as it was checked, at its own 60 pictures a second.
--art also writes its entry in assets/animal_art.json."""
import io
import json
import os
import struct
import sys

import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from stride import LEGS, PARTS, RULES, Rig  # noqa: E402

FPS = 60
Image.MAX_IMAGE_PIXELS = None
FOLDER, OUT = sys.argv[1], sys.argv[2]
RIG = Rig(FOLDER)
AXES = np.array(((1, 0, 0), (0, 0, 1), (0, -1, 0)), float)       # ours (z up) to glTF's (y up), as Blender writes it


def picture(part, what):
    im = Image.open(f"{FOLDER}/T_Guess_{part}_{what}.png")
    if im.mode.startswith("I"):                                  # 16 bits a colour
        return Image.fromarray((np.asarray(im, np.float32) / 257).round().astype(np.uint8))
    return im.convert("L" if what in ("Rough", "Metal", "AO") else "RGB")


def bled(rgb, bare):
    """The gaps between the charts take the nearest paint, so nothing dark creeps in from afar."""
    if not bare.any():
        return rgb
    y, x = distance_transform_edt(bare, return_distances=False, return_indices=True)
    return rgb[y, x]


def sheets(part):
    base = np.asarray(picture(part, "BaseColor"))
    bare = base.max(2) == 0
    rough, ao = np.asarray(picture(part, "Rough")), np.asarray(picture(part, "AO"))
    if ao.shape != rough.shape:
        ao = np.asarray(picture(part, "AO").resize(rough.shape[::-1], Image.BICUBIC))
    metal = np.asarray(picture(part, "Metal")) if os.path.exists(f"{FOLDER}/T_Guess_{part}_Metal.png") else np.zeros_like(rough)
    orm = np.dstack([ao, rough, metal])
    out = []
    for rgb, kind in ((base, "JPEG"), (orm, "JPEG"), (np.asarray(picture(part, "Normal")), "PNG")):
        b = io.BytesIO()
        Image.fromarray(bled(rgb, bare)).save(b, kind, **({"quality": 95, "subsampling": 0} if kind == "JPEG" else {"compress_level": 6}))
        out.append((b.getvalue(), "image/" + kind.lower()))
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


def main():
    d, f = RIG.d, File()
    P, F, UV, slot = RIG.P, d["F"], d["UV"], d["slot"]
    N = normals(P, F)
    names, parent = RIG.names, RIG.parent
    prims = []
    for s in (0, 1):
        tri = F[slot == s]
        v, back = np.unique(tri, return_inverse=True)
        w = RIG.W[v] / RIG.W[v].sum(1, keepdims=True)
        prims.append({"attributes": {"POSITION": f.add((P[v] @ AXES.T).astype(np.float32), "VEC3", 34962, True), "NORMAL": f.add((N[v] @ AXES.T).astype(np.float32), "VEC3", 34962),
                                     "TEXCOORD_0": f.add(np.c_[UV[v][:, 0], 1 - UV[v][:, 1]].astype(np.float32), "VEC2", 34962),
                                     "JOINTS_0": f.add(np.where(w > 0, RIG.I[v], 0).astype(np.uint16), "VEC4", 34962), "WEIGHTS_0": f.add(w.astype(np.float32), "VEC4", 34962)},
                      "indices": f.add(back.reshape(-1).astype(np.uint32), "SCALAR", 34963), "material": s})
    head = RIG.head @ AXES.T
    nodes = [{"name": n, "translation": (head[i] - (head[parent[i]] if parent[i] >= 0 else 0)).tolist()} for i, n in enumerate(names)]
    for i, p in enumerate(parent):
        if p >= 0:
            nodes[p].setdefault("children", []).append(i)
    bind = np.tile(np.eye(4, dtype=np.float32), (len(names), 1, 1))
    bind[:, 3, :3] = -head                                       # by columns
    nodes.append({"name": "PartyGuess_Rig", "children": [0]})
    nodes.append({"name": "PartyGuess", "mesh": 0, "skin": 0})

    moves = np.load(FOLDER + "/Moves.npz")
    clips = []
    for name in (str(n) for n in moves["names"]):
        G, J = moves[name + "_G"].astype(float), moves[name + "_J"].astype(float)
        times = f.add(np.arange(len(G), dtype=np.float32) / FPS, "SCALAR", None, True)
        clip = {"name": name, "samplers": [], "channels": []}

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
            rest = RIG.head[i] - (RIG.head[p] if p >= 0 else 0)
            if p < 0 or np.abs(T - rest).max() > 1e-4:
                track(i, "translation", (T @ AXES.T).astype(np.float32), "VEC3")
        clips.append(clip)

    images, materials = [], []
    for part in ("Skin", "Hard"):
        n = len(images)
        for data, mime in sheets(part):
            images.append({"bufferView": f.view(data), "mimeType": mime, "name": f"T_Guess_{part}_{('BaseColor', 'ORM', 'Normal')[len(images) - n]}"})
        materials.append({"name": f"Guess_{part}", "pbrMetallicRoughness": {"baseColorTexture": {"index": n}, "metallicRoughnessTexture": {"index": n + 1}},
                          "normalTexture": {"index": n + 2}, "occlusionTexture": {"index": n + 1}})
    doc = {"asset": {"version": "2.0", "generator": "tools/party_line/pack.py"}, "scene": 0, "scenes": [{"nodes": [len(names), len(names) + 1]}], "nodes": nodes,
           "meshes": [{"name": "PartyGuess", "primitives": prims}], "skins": [{"joints": list(range(len(names))), "skeleton": 0, "inverseBindMatrices": f.add(bind, "MAT4")}],
           "animations": clips, "images": images, "textures": [{"source": i, "sampler": 0} for i in range(len(images))], "samplers": [{"magFilter": 9729, "minFilter": 9987}],
           "materials": materials, "accessors": f.access, "bufferViews": f.views, "buffers": [{"byteLength": len(f.blob)}]}
    text = json.dumps(doc, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    f.blob += b"\0" * (-len(f.blob) % 4)
    os.makedirs(os.path.dirname(os.path.abspath(OUT)), exist_ok=True)
    with open(OUT, "wb") as h:
        h.write(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(f.blob)) + struct.pack("<I4s", len(text), b"JSON") + text + struct.pack("<I4s", len(f.blob), b"BIN\0") + f.blob)
    print("PACKED", OUT, os.path.getsize(OUT) >> 20, "MB", sum(int((slot == s).sum()) for s in (0, 1)), "triangles", [c["name"] for c in clips])


def art():
    """Its entry in assets/animal_art.json: the same rules as in the films."""
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../assets/animal_art.json")
    moves = np.load(FOLDER + "/Moves.npz")
    pace = {str(n): float(p) for n, p in zip(moves["names"], moves["paces"])}
    legs = []
    for leg in LEGS:
        t = RIG.under[leg] - RIG.head[RIG.at[leg + "_Hand"]]
        legs.append({"bones": [f"{leg}_{p}" for p in PARTS], "tip": [round(float(-t[1]), 4), round(float(t[0]), 4), round(float(t[2]), 4)],
                     "fingers": [[RIG.names[a], RIG.names[b]] for a, b, _ in RIG.fingers[leg]]})
    entry = {"model": "PartyGuess", "file": "assets/raw/codex/PartyGuess/PartyGuess.glb", "credit": "ours (modelled, painted and moved by rule: tools/party_line)", "licence": "ours", "shareable": True,
             "clips": {"Idle": "Idle", "Walk": "Walk", "Gallop": "Run", "Death": "Death", "Attack": "Attack", "AttackL": "AttackL", "AttackBite": "AttackBite", "Hit": "Hit", "Charge": "Charge", "Roar": "Roar"},
             "strikeAt": {"Attack": 0.15, "AttackL": 0.15, "AttackBite": 0.13}, "strikes": ["Attack", "AttackL", "AttackBite"], "yaw": -90, "walkCm": round(pace["Walk"] * 100, 1), "gallopCm": round(pace["Run"] * 100, 1),
             "rig": {"legs": legs, "gait": RULES,
                     "carry": {"bow": {"Chest1": 0.30, "Chest2": 0.20, "Neck1": 0.08, "Neck2": 0.10, "Hind1": -0.45, "Hind2": -0.40}, "throw": {"Neck1": 15, "Neck2": 12, "Neck3": -16, "Ear": -8},
                               "neckFrom": "Neck1", "neckTo": "Ear", "neckRoom": 0.135, "fingerNear": 34, "fingerFar": 46, "blendSeconds": 0.07, "turnDeg": 900, "climbs": True, "flesh": [0.42, 0.25, 0.17]},
                     # What a killing blow takes off it (the sim's front legs count as arms).
                     "sever": {"head": ["Neck2"], "leftArm": ["FrontL_Mid"], "rightArm": ["FrontR_Mid"], "leftLeg": ["BackL_Mid"], "rightLeg": ["BackR_Mid"]}}}
    # A line of its own in each list, so the rest of the file stays as it is written.
    lines = [q for q in open(path).read().split("\n") if '"PartyGuess"' not in q]
    lines.insert(next(i for i, q in enumerate(lines) if q.strip().startswith('"imports": [')) + 1, "    " + json.dumps(entry) + ",")
    lines.insert(next(i for i, q in enumerate(lines) if q.strip().startswith('"defs": [')) + 1, '    {"def": "PartyGuess", "model": "PartyGuess", "scale": 1.0},')
    text = "\n".join(lines)
    json.loads(text)
    open(path, "w").write(text)


main()
if "--art" in sys.argv:
    art()
